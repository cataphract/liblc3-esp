/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* TNS analysis on the kernels of xt_enc_tns.S and xt_enc_dot.S. */
#include "xt_enc_tns.h"
#include "xt_enc_dot.h"
#include "common.h"

#if LC3_ENCODER

#define BLOCK 64    /* samples that the lattice filter takes through its first 4 stages, then through the others */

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

uint32_t lc3_xt_tns_autocorr(const int32_t *x, int n, int32_t c[9])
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

void lc3_xt_tns_forward_filtering(int32_t *x, int n, const int32_t rc[8], int m, int32_t s[8], int sh)
{
    int32_t b[1 + BLOCK];
    int shr = sh > 0 ? sh : 0, shl = sh < 0 ? -sh : 0;
    int32_t lim = INT32_MAX >> shr;
    const int32_t c[4] = { shl ? 1 << (shl - 1) : 0, lim, -lim, -INT32_MAX };

    /* the shifts work on the aligned blocks that hold x: the values around it are put back */
    int i0 = ((uintptr_t)x & 15) >> 2, i1 = -(i0 + n) & 3, n4 = (i0 + n + i1) >> 2;
    int32_t *xa = x - i0, *xe = x + n, head[3], tail[3];

    if (sh) {
        for (int i = 0; i < i0; i++)
            head[i] = xa[i];
        for (int i = 0; i < i1; i++)
            tail[i] = xe[i];
        lc3_xt_shift_s32(xa, n4, shr, shl);
    }

    for (int i = 0; i < n; i += BLOCK) {
        int nb = LC3_MIN(n - i, BLOCK);
        lc3_xt_lattice_4(x + i, x + i, b + 1, nb, rc, s);
        if (m > 4)
            lc3_xt_lattice_4(x + i, b + 1, b, nb, rc + 4, s + 4);
    }

    if (sh) {
        lc3_xt_unshift_s32(xa, n4, shr, shl, c);
        for (int i = 0; i < i0; i++)
            xa[i] = head[i];
        for (int i = 0; i < i1; i++)
            xe[i] = tail[i];
    }
}

#endif /* LC3_ENCODER */
