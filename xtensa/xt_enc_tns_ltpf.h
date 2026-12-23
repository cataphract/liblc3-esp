/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/*
 * TNS and LTPF analysis and attack detector of the fast encoder on the Xtensa vector instructions: the kernels
 * of xt_enc_tns_ltpf.S and the functions that replace C code of tns.c, ltpf.c and attdet.c. The results are those of the C code.
 *
 * Where a kernel says that it reads past the end, the data is not used, but it must be memory of the codec.
 */

#ifndef LC3_XT_ENC_TNS_LTPF_H
#define LC3_XT_ENC_TNS_LTPF_H

#include <stdint.h>
#include <string.h>
#include "common.h"

/**
 * y[k] = sum( a[i] * b[i + k * step/2] ), i = [0..32*n32-1], k = [0..nc-1], modulo 2^32. a is aligned on 16 bytes.
 * step is in bytes. Reads up to 32 bytes past the end of a, 48 of b
 */
void lc3_xt_correlate(const int16_t *a, const int16_t *b, int n32, int32_t *y, int nc, int step);

/* Sum of the squares of the 8*n8 values of x, modulo 2^32. Reads up to 16 bytes past the end */
int32_t lc3_xt_energy(const int16_t *x, int n8);

/**
 * Polyphase filter: y[k] = sum( h[ph][j] * x[(k*step >> log2p) + j] ), ph = k*step & (2^log2p - 1), modulo 2^32.
 * h: phases of 32*n32 coefficients, aligned on 16 bytes. Reads up to 32 bytes past the end of h, 48 of x
 */
void lc3_xt_resample(const int16_t *h, const int16_t *x, int n32, int32_t *y, int n, const int step_log2p[2]);

/* filter_hp50() on n values, rounded to 16 bits. c: b2, b1, a1, a2 */
void lc3_xt_hp50(int64_t s[2], const int32_t *x, int16_t *y, int n, const int32_t c[4]);

/**
 * y[k] = (c[0] (x[2k] + x[2k+4]) + c[1] (x[2k+1] + x[2k+3]) + c[2] x[2k+2]) >> 16, saturated, k = [0..8*n8-1].
 * y is aligned on 16 bytes, c on 8. Reads up to 48 bytes past x[16*n8]
 */
void lc3_xt_resample_6k4(const int16_t *x, int16_t *y, int n8, const int16_t c[4]);

/**
 * y[k] = (h[3] x[k] + h[2] x[k+1] + h[1] x[k+2] + h[0] x[k+3]) >> 15, saturated, k = [0..8*n8-1].
 * y is aligned on 16 bytes, h on 8. Reads up to 32 bytes past x[8*n8]
 */
void lc3_xt_interpolate(const int16_t *x, int16_t *y, int n8, const int16_t h[4]);

/* x[i] = (x[i] + rnd_one[0]) >> sh for the 8*n8 values of x, aligned on 16 bytes. rnd_one[1] is 1 */
void lc3_xt_shift_down_s16(int16_t *x, int n8, int sh, const int16_t rnd_one[2]);

/**
 * A value with the highest bit set in the n values x[i] ^ (x[i] >> 31), 0 when they are all null. n >= 8 for 16 bits,
 * 4 for 32 bits. Reads up to 32 bytes past the end
 */
uint32_t lc3_xt_magnitude_s16(const int16_t *x, int n);
uint32_t lc3_xt_magnitude_s32(const int32_t *x, int n);

/**
 * y[i] = (x[i] + *rnd) >> sh, i = [0..8*n8-1], for sums that hold in 32 bits and results that hold in 16. y is aligned on
 * 16 bytes. Reads up to 32 bytes past the end of x
 */
void lc3_xt_round_s32_s16(const int32_t *x, int16_t *y, int n8, int sh, const int32_t *rnd);

/* x[i] >>= shr when shl is null, else x[i] <<= shl, for the 4*n4 values of x, aligned on 16 bytes. Reads 16 bytes past */
void lc3_xt_shift_s32(int32_t *x, int n4, int shr, int shl);

/**
 * The inverse: x[i] = (x[i] + c[0]) >> shl when shl is not null, else x[i] <<= shr, saturated to +-INT32_MAX outside of
 * c[1] = INT32_MAX >> shr and c[2] = -c[1]. c[3] = -INT32_MAX. Reads 16 bytes past
 */
void lc3_xt_unshift_s32(int32_t *x, int n4, int shr, int shl, const int32_t c[4]);

/**
 * 4 stages of the forward lattice filter (Q31 coefficients r, state s) on n values (n > 0): f forward, in place, b and
 * b_out backward. b_out[i] is written before b[i] is read; b may be f
 */
void lc3_xt_lattice_4(int32_t *f, const int32_t *b, int32_t *b_out, int n, const int32_t r[4], int32_t s[4]);

/* reflection_fx() of tns.c */
int32_t lc3_xt_reflection(int32_t r[9], int32_t rc[8]);

/**
 * Sum of (y*y) >> 5, y = (3 x[i] - 4 x[i-1] + x[i-2]) >> 3, i = [0..8*n8-1], for |x| <= 24576. x and c are aligned on
 * 16 bytes, c is { 1, -4, 3, -1, 31 }
 */
int32_t lc3_xt_attdet_energy(const int16_t *x, int n8, const int16_t c[8]);



/* ----------------------------------------------------------------------------
 *  TNS
 * -------------------------------------------------------------------------- */

/**
 * The n <= 76 values of x (at least 4), rounded to 12 bits and the sign, and their autocorrelation at the lags 0 to 8
 * return          A value with the highest bit of the largest magnitude
 */
static inline uint32_t xt_tns_autocorr(const int32_t *x, int n, int32_t c[9])
{
    /* zeros follow up to a multiple of 32, and for 8 lags; the correlation reads up to 24 values more */
    int16_t y[96 + 8 + 24] LC3_SIMD_ALIGNED;

    uint32_t t = lc3_xt_magnitude_s32(x, n);
    int sh = t >> 12 ? 20 - __builtin_clz(t) : 0;
    int32_t rnd = sh ? 1 << (sh - 1) : 0;

    if (sh < 19)
        lc3_xt_round_s32_s16(x, y, (n + 7) >> 3, sh, &rnd);
    else    /* the sum may wrap */
        for (int i = 0; i < n; i++)
            y[i] = (int32_t)((uint32_t)x[i] + rnd) >> sh;

    int n32 = (n + 31) >> 5, i = n;
    for ( ; i & 7; i++)
        y[i] = 0;
    for (int32_t *z = (int32_t *)(y + i), *ze = (int32_t *)(y + 32*n32 + 8); z < ze; z += 4)
        z[0] = z[1] = z[2] = z[3] = 0;

    lc3_xt_correlate(y, y, n32, c, 9, 2);
    return t;
}

/**
 * forward_filtering_fx() of tns.c, on the first m coefficients rc in Q31, the others being null
 */
static inline void xt_tns_forward_filtering(int32_t *x, int n, const int32_t rc[8], int m, int32_t s[8], int sh)
{
    int32_t b[1 + 64];
    int shr = sh > 0 ? sh : 0, shl = sh < 0 ? -sh : 0;
    int32_t lim = INT32_MAX >> shr;
    const int32_t c[4] = { shl ? 1 << (shl - 1) : 0, lim, -lim, -INT32_MAX };

    /* the shifts work on the aligned blocks that hold x: the values around it are put back */
    int i0 = ((uintptr_t)x & 15) >> 2, i1 = -(i0 + n) & 3, n4 = (i0 + n + i1) >> 2;
    int32_t *xa = x - i0, *xe = x + n, v[6];

    if (sh) {
        for (int i = 0; i < i0; i++)
            v[i] = xa[i];
        for (int i = 0; i < i1; i++)
            v[3+i] = xe[i];
        lc3_xt_shift_s32(xa, n4, shr, shl);
    }

    for (int i = 0; i < n; i += 64) {
        int nb = n - i < 64 ? n - i : 64;
        lc3_xt_lattice_4(x + i, x + i, b + 1, nb, rc, s);
        if (m > 4)
            lc3_xt_lattice_4(x + i, b + 1, b, nb, rc + 4, s + 4);
    }

    if (sh) {
        lc3_xt_unshift_s32(xa, n4, shr, shl, c);
        for (int i = 0; i < i0; i++)
            xa[i] = v[i];
        for (int i = 0; i < i1; i++)
            xe[i] = v[3+i];
    }
}


/* ----------------------------------------------------------------------------
 *  LTPF
 * -------------------------------------------------------------------------- */

/**
 * Resampling to 12.8 KHz of resample_12k8_fx() in ltpf.c
 * h, w            Phases of w coefficients (up to 60, w * 2^log2_p <= 240)
 * x               First sample under the filter
 * tmp             512 values, aligned on 16 bytes
 */
static inline void xt_ltpf_resample_12k8(const int16_t *h, int w, int log2_p, int step,
    int64_t s[2], const int16_t *x, int16_t *y, int n, int16_t *tmp)
{
    static const int32_t c[4] = { 1055267782, -2110535566, -2110217691, 1037111617 };   /* filter_hp50() */

    const int step_log2p[2] = { step, log2_p };
    int n32 = (w + 31) >> 5;
    int32_t *u = (int32_t *)(tmp + 256);

    int16_t *p = tmp;
    for (int k = 0; k < 1 << log2_p; k++, h += w, p += 32*n32) {
        memcpy(p, h, w * sizeof(*p));
        memset(p + w, 0, (32*n32 - w) * sizeof(*p));
    }

    lc3_xt_resample(tmp, x, n32, u, n, step_log2p);
    lc3_xt_hp50(s, u, y, n, c);
}

/**
 * shift_down_fx() of ltpf.c, on the aligned blocks that hold the n values of x: up to 7 values are shifted on each side
 * t               A value with the highest bit of the largest magnitude
 */
static inline void xt_ltpf_shift_down(int16_t *x, int n, uint32_t t, int nbits)
{
    int sh = t >> nbits ? 32 - nbits - __builtin_clz(t) : 0;
    if (!sh)
        return;

    const int16_t rnd_one[2] = { 1 << (sh - 1), 1 };
    int i0 = ((uintptr_t)x & 15) >> 1;
    lc3_xt_shift_down_s16(x - i0, (i0 + n + 7) >> 3, sh, rnd_one);
}

/**
 * A copy of the n values of x, a multiple of 8, in y (aligned on 16 bytes), followed by zeros up to a multiple of 32
 * return          Count of blocks of 32 values
 */
static inline int xt_ltpf_align(const int16_t *x, int16_t *y, int n)
{
    memcpy(y, x, n * sizeof(*x));
    memset(y + n, 0, (-n & 31) * sizeof(*x));
    return (n + 31) >> 5;
}

/* interpolate() of ltpf.c for |x| <= 2^11 and y aligned on 16 bytes */
static inline void xt_ltpf_interpolate(const int16_t *x, int n, int d, int16_t *y)
{
    static const int16_t h4_q15[][4] __attribute__((aligned(8))) = {
        { 6877, 19121,  6877,     0 }, { 3506, 18025, 11000,   220 },
        { 1300, 15048, 15048,  1300 }, {  220, 11000, 18025,  3506 } };

    lc3_xt_interpolate(x - 2, y, n >> 3, h4_q15[d]);
}


/* ----------------------------------------------------------------------------
 *  Attack detector
 * -------------------------------------------------------------------------- */

/* block_energy_fx() of attdet.c. xn: 40 averages, aligned on 16 bytes, with the 2 before them */
static inline int32_t xt_attdet_block_energy(const int16_t *xn)
{
    static const int16_t c[8] LC3_SIMD_ALIGNED = { 1, -4, 3, -1, 31 };
    return lc3_xt_attdet_energy(xn, 5, c);
}

#endif /* LC3_XT_ENC_TNS_LTPF_H */
