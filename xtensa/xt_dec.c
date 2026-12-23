/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Fast decoder on Xtensa vector instructions, see xt_dec.h. The loops in assembly are in xt_dec_*.S */

#include <stddef.h>
#include <string.h>
#include "xt_dec.h"
#include "xt_dec_asm.h"
#include "tables.h"
#include "tables_fx.h"

#if LC3_DECODER

/* the assembly knows the offset */
#define AT(s, m, o) _Static_assert(offsetof(s, m) == (o), "offset of " #m)

static inline int32_t mulsh(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b) >> 32);
}

/* 32 - bit length of v */
static inline int nsau(uint32_t v)
{
    int n;
    __asm__("nsau %0, %1" : "=a"(n) : "a"(v));
    return n;
}


/* ----------------------------------------------------------------------------
 *  Spectrum
 * -------------------------------------------------------------------------- */

/* state of the decoding loop, known to xt_dec_spec.S */
struct xt_spec {
    unsigned low, range;        /* arithmetic decoder */
    const uint8_t *p_fw;
    unsigned av;                /* plain bits left, below a marker bit */
    uint8_t *p_bw;
    int32_t *x;
    int i;                      /* index of x */
    unsigned state, seed;
    int n;                      /* pairs to decode */
    const uint8_t *index;
    const uint8_t *end, *start;
    int skip;                   /* 0: the first escape has no plain bits (LSB mode), -1: all have */
};

AT(struct xt_spec, low, R_LOW);
AT(struct xt_spec, range, R_RANGE);
AT(struct xt_spec, p_fw, R_PFW);
AT(struct xt_spec, av, R_AV);
AT(struct xt_spec, p_bw, R_PBW);
AT(struct xt_spec, x, R_X);
AT(struct xt_spec, i, R_I);
AT(struct xt_spec, state, R_STATE);
AT(struct xt_spec, seed, R_SEED);
AT(struct xt_spec, n, R_N);
AT(struct xt_spec, index, R_INDEX);
AT(struct xt_spec, end, R_END);
AT(struct xt_spec, start, R_START);
AT(struct xt_spec, skip, R_SKIP);

int lc3_xt_spec_pairs(struct xt_spec *r);
unsigned lc3_xt_spec_noise(int32_t *x, int n, int w, int s, unsigned seed, int *z);

int lc3_xt_get_quantized(lc3_bits_t *bits, bool high_rate, int nq, int ne,
    bool lsb_mode, int32_t *x, uint16_t *nf_seed)
{
    int an = bits->accu.n;

    if (an < 1)
        return 1;
    if (bits->ac.error)     /* the frame is refused in any case */
        return -1;

    struct xt_spec r = {
        .low = bits->ac.low, .range = bits->ac.range,
        .p_fw = bits->buffer.p_fw,
        .av = an < 32 ? bits->accu.v >> an | 1u << (32 - an) : 1,
        .p_bw = bits->buffer.p_bw,
        .x = x, .end = bits->buffer.end, .start = bits->buffer.start,
        .skip = lsb_mode ? 0 : -1,
    };

    for (int h = 0; h < 2; h++) {
        r.n = (LC3_MIN(nq, (ne + 2) >> (1 - h)) - r.i + 1) >> 1;
        if (r.n <= 0)
            continue;

        r.index = lc3_spectrum_index_fx[high_rate][h];
        int ret = lc3_xt_spec_pairs(&r);
        if (ret)
            return ret;
    }

    an = nsau(r.av) + 1;
    bits->ac.low = r.low;
    bits->ac.range = r.range;
    bits->buffer.p_fw = (uint8_t *)r.p_fw;
    bits->buffer.p_bw = r.p_bw;
    bits->accu.v = an < 32 ? r.av << an : 0;
    bits->accu.n = an;

    *nf_seed = r.seed >> 4;
    return 0;
}

void lc3_xt_fill_noise(int32_t *x, int i, int nq, int end, int w, int32_t s, unsigned seed)
{
    const unsigned mul = 31821, add = 13849;
    int z = 2*w;            /* zeros to skip before the next one is filled */

    if (i < nq)
        seed = lc3_xt_spec_noise(x + i, nq - i, w, s, seed, &z);

    /* beyond nq all values are zero */

    if (i < nq)
        i = nq;
    i += LC3_MAX(z, 0);
    for (int32_t *p = x + i - w, *pe = x + end; p < pe; p++) {
        seed = seed * mul + add;
        *p = seed & 0x8000 ? -s : s;
    }
}


/* ----------------------------------------------------------------------------
 *  Shaping
 * -------------------------------------------------------------------------- */

/**
 * Where shape_fx() computes, with a left shift by a, a product by m and a rounded right shift by r > 0,
 *   (mulh(x << a, m) + 2^(r-1)) >> r = floor(x m / 2^s + 1/2), s = 32 - a + r
 * the shift s comes from the exponents of the band only, and is made once on the 64-bit product.
 */
struct xt_band {            /* known to xt_dec_shape.S */
    uint32_t l;             /* the sum of magnitudes is below l 2^t, about; */
    int t;                  /* t and np of an empty band are far below the others */
    int np;                 /* n plus the bit length of the peak, less 32 */
    int n, nx;              /* exponent of the gain, count of coefficients */
};

AT(struct xt_band, l, B_L);
AT(struct xt_band, t, B_T);
AT(struct xt_band, np, B_NP);
AT(struct xt_band, n, B_N);
AT(struct xt_band, nx, B_NX);
_Static_assert(sizeof(struct xt_band) == B_SIZE, "size of struct xt_band");

uint32_t lc3_xt_shape_peaks(struct xt_band *b, int nb, const int *lim, const int32_t *x, const int8_t *n,
    const int32_t *m, int kt, int *tmax);
void lc3_xt_shape_scale(const struct xt_band *b, int nb, const int32_t *x, const int32_t *m, int32_t *y,
    int ks, int kr);

int lc3_xt_shape(int nb, const int *lim,
    const int32_t *x, int s0, const int8_t *n, const int32_t *m, int32_t *y)
{
    struct xt_band bands[LC3_MAX_BANDS], *b = bands, *be = bands + nb;
    int tmax = INT32_MIN;

    /* --- Peak and bound of the sum of magnitudes, per band --- */

    uint32_t v = lc3_xt_shape_peaks(bands, nb, lim, x, n, m, 9 - s0, &tmax);

    if (!v) {
        memset(y, 0, lim[nb] * sizeof(int32_t));
        return 0;
    }

    uint32_t acc = 64;
    do {
        int d = tmax - b->t;
        if (d < 26)
            acc += (b->l >> 6 >> d) + 1;
    } while (++b < be);

    int e = 32 - nsau(acc) + tmax + 6 - 30;

    /* --- Shaping: s = ks - n, r = s - 2 - (bit length of the peak) --- */

    int ks = 29 + e + s0;

    if (!(v >> 30)) {
        lc3_xt_shape_scale(bands, nb, x, m, y, ks - 1, ks - 2 - 32 + 1);
        return e;
    }

    /* a peak of 31 bits or more (after the TNS filter) */

    for (b = bands; b < be; b++, m++) {
        int s = ks - b->n, r = ks - 34 - b->np, a = r + 32 - s;

        for (int i = 0; i < b->nx; i++) {
            int32_t u = r >= 31 ? 0 : mulsh(a < 0 ? *x >> -a : *x << a, *m);
            x++;
            *y++ = r > 0 ? r >= 31 ? 0 : (u + (1 << (r - 1))) >> r : u << -r;
        }
    }

    return e;
}

void lc3_xt_sns_gains(const int32_t *scf, int nb, int32_t g_log2,
    const uint32_t *exp2_q30, int8_t *n, int32_t *m)
{
    int32_t t, v, d, f;

    /* k = (t >> 13) & 63, v = exp2[k] + ((exp2[k+1] - exp2[k]) f >> 13) with the 13 low bits f of t */
    __asm__ volatile (
        "loop       %[nb], 1f\n"
        "l32i       %[t], %[scf], 0\n"
        "addi       %[scf], %[scf], 4\n"
        "add        %[t], %[t], %[g_log2]\n"
        "extui      %[f], %[t], 13, 6\n"
        "addx4      %[f], %[f], %[exp2_q30]\n"
        "l32i       %[v], %[f], 0\n"
        "l32i       %[d], %[f], 4\n"
        "slli       %[f], %[t], 19\n"
        "sub        %[d], %[d], %[v]\n"
        "srli       %[f], %[f], 6\n"
        "slli       %[d], %[d], 6\n"
        "srai       %[t], %[t], 19\n"
        "muluh      %[d], %[d], %[f]\n"
        "clamps     %[t], %[t], 7\n"
        "addi       %[v], %[v], 1\n"
        "add        %[v], %[v], %[d]\n"
        "srli       %[v], %[v], 1\n"
        "s8i        %[t], %[n], 0\n"
        "addi       %[n], %[n], 1\n"
        "s32i       %[v], %[m], 0\n"
        "addi       %[m], %[m], 4\n"
        "1:\n"
        : [t] "=&a"(t), [v] "=&a"(v), [d] "=&a"(d), [f] "=&a"(f), [nb] "+&a"(nb), [scf] "+&a"(scf), [n] "+&a"(n), [m] "+&a"(m)
        : [g_log2] "a"(g_log2), [exp2_q30] "a"(exp2_q30)
        : "memory");
}


/* ----------------------------------------------------------------------------
 *  PCM
 * -------------------------------------------------------------------------- */

/* n a multiple of 8, two channels. Returns the largest sample */
static int32_t store_s16_2(const int32_t *x, int n, int16_t *pcm)
{
    static const int32_t limits[] = { 1 << 9, INT16_MAX, INT16_MIN };
    const int32_t *lp = limits;
    int32_t largest[4] LC3_SIMD_ALIGNED, a, b, c, d, n8 = n >> 3;

    __asm__ volatile (
        "ee.vldbc.32.ip     q5, %[lp], 4\n"
        "ee.vldbc.32.ip     q6, %[lp], 4\n"
        "ee.vldbc.32.ip     q7, %[lp], 4\n"
        "ssai               10\n"
        "ee.ld.128.usar.ip  q0, %[x], 16\n"
        "ee.orq             q4, q7, q7\n"
        "loop               %[n8], 1f\n"
        "ee.vld.128.ip      q1, %[x], 16\n"
        "ee.src.q.qup       q2, q0, q1\n"
        "ee.vld.128.ip      q1, %[x], 16\n"
        "ee.src.q.qup       q3, q0, q1\n"
        "ee.vmax.s32        q4, q4, q2\n"
        "ee.vadds.s32       q2, q2, q5\n"
        "ee.vmax.s32        q4, q4, q3\n"
        "ee.vadds.s32       q3, q3, q5\n"
        "ee.vsr.32          q2, q2\n"
        "ee.vsr.32          q3, q3\n"
        "ee.vmin.s32        q2, q2, q6\n"
        "ee.vmin.s32        q3, q3, q6\n"
        "ee.vmax.s32        q2, q2, q7\n"
        "ee.vmax.s32        q3, q3, q7\n"
        "ee.vunzip.16       q2, q3\n"
        "ee.movi.32.a       q2, %[a], 0\n"
        "ee.movi.32.a       q2, %[b], 1\n"
        "ee.movi.32.a       q2, %[c], 2\n"
        "ee.movi.32.a       q2, %[d], 3\n"
        "s16i               %[a], %[pcm], 0\n"
        "srli               %[a], %[a], 16\n"
        "s16i               %[b], %[pcm], 8\n"
        "srli               %[b], %[b], 16\n"
        "s16i               %[c], %[pcm], 16\n"
        "srli               %[c], %[c], 16\n"
        "s16i               %[d], %[pcm], 24\n"
        "srli               %[d], %[d], 16\n"
        "s16i               %[a], %[pcm], 4\n"
        "s16i               %[b], %[pcm], 12\n"
        "s16i               %[c], %[pcm], 20\n"
        "s16i               %[d], %[pcm], 28\n"
        "addi               %[pcm], %[pcm], 32\n"
        "1:\n"
        "ee.vst.128.ip      q4, %[largest], 0\n"
        : [a] "=&a"(a), [b] "=&a"(b), [c] "=&a"(c), [d] "=&a"(d), [x] "+&a"(x), [pcm] "+&a"(pcm), [lp] "+&a"(lp)
        : [largest] "a"(largest), [n8] "a"(n8)
        : "memory");

    a = LC3_MAX(largest[0], largest[1]);
    b = LC3_MAX(largest[2], largest[3]);
    return LC3_MAX(a, b);
}

void lc3_xt_store_s16(const int32_t *x, int n, int16_t *pcm, int stride)
{
    /* the vector addition of the rounding saturates; where the C one overflows, all is done again below */
    if (stride == 2 && store_s16_2(x, n & ~7, pcm) <= INT32_MAX - (1 << 9)) {
        x += n & ~7;
        pcm += 2 * (n & ~7);
        n &= 7;
    }

    int32_t a, b, c, d, rnd = 1 << 9;
    int n4 = n >> 2;

    __asm__ volatile (
        "loopnez    %[n4], 1f\n"
        "l32i       %[a], %[x], 0\n"
        "l32i       %[b], %[x], 4\n"
        "l32i       %[c], %[x], 8\n"
        "l32i       %[d], %[x], 12\n"
        "add        %[a], %[a], %[rnd]\n"
        "add        %[b], %[b], %[rnd]\n"
        "add        %[c], %[c], %[rnd]\n"
        "add        %[d], %[d], %[rnd]\n"
        "srai       %[a], %[a], 10\n"
        "srai       %[b], %[b], 10\n"
        "srai       %[c], %[c], 10\n"
        "srai       %[d], %[d], 10\n"
        "clamps     %[a], %[a], 15\n"
        "clamps     %[b], %[b], 15\n"
        "clamps     %[c], %[c], 15\n"
        "clamps     %[d], %[d], 15\n"
        "s16i       %[a], %[pcm], 0\n"
        "add        %[pcm], %[pcm], %[stride]\n"
        "s16i       %[b], %[pcm], 0\n"
        "add        %[pcm], %[pcm], %[stride]\n"
        "s16i       %[c], %[pcm], 0\n"
        "add        %[pcm], %[pcm], %[stride]\n"
        "s16i       %[d], %[pcm], 0\n"
        "add        %[pcm], %[pcm], %[stride]\n"
        "addi       %[x], %[x], 16\n"
        "1:\n"
        : [a] "=&a"(a), [b] "=&a"(b), [c] "=&a"(c), [d] "=&a"(d), [n4] "+&a"(n4), [x] "+&a"(x), [pcm] "+&a"(pcm)
        : [stride] "a"(stride * 2), [rnd] "a"(rnd)
        : "memory");
}


/* ----------------------------------------------------------------------------
 *  LTPF
 * -------------------------------------------------------------------------- */

#define LTPF_BLOCK 16   /* less than the smallest lag, less half a filter: the lagged samples of a block are final */
#define LTPF_HIST  12   /* samples kept before a block, 11 used */

void lc3_xt_ltpf_kernel(const int32_t *y, const int32_t *x, const int32_t *c, int32_t *out, int n4, int loops);
void lc3_xt_ltpf_kernel_6(const int32_t *y, const int32_t *x, const int32_t *c, int32_t *out, int n4, int loops);

/* y = x << 1 for 4 n4 samples, y aligned to 16 bytes */
static inline void copy_x2(const int32_t *x, int32_t *y, int n4)
{
    __asm__ volatile (
        "ssai               1\n"
        "ee.ld.128.usar.ip  q0, %[x], 16\n"
        "loop               %[n4], 1f\n"
        "ee.vld.128.ip      q1, %[x], 16\n"
        "ee.src.q.qup       q2, q0, q1\n"
        "ee.vsl.32          q2, q2\n"
        "ee.vst.128.ip      q2, %[y], 16\n"
        "1:\n"
        : [x] "+&a"(x), [y] "+&a"(y), [n4] "+&a"(n4) : : "memory");
}

/* the last LTPF_HIST samples of a block become the history of the next one */
static inline void keep_history(int32_t *b)
{
    const int32_t *s = b + LTPF_BLOCK;
    __asm__ volatile (
        "ee.vld.128.ip  q0, %[s], 16\n"
        "ee.vld.128.ip  q1, %[s], 16\n"
        "ee.vld.128.ip  q2, %[s], 16\n"
        "ee.vst.128.ip  q0, %[b], 16\n"
        "ee.vst.128.ip  q1, %[b], 16\n"
        "ee.vst.128.ip  q2, %[b], 16\n"
        : [s] "+&a"(s), [b] "+&a"(b) : : "memory");
}

void lc3_xt_ltpf_synthesize(const int32_t *xh, int nh, int lag,
    const int32_t *x0, int32_t *x, int n, const int32_t *c, int w, int fade)
{
    int32_t yb[LTPF_HIST + LTPF_BLOCK] LC3_SIMD_ALIGNED;
    int32_t xb[LTPF_HIST + LTPF_BLOCK] LC3_SIMD_ALIGNED;
    int32_t ub[LTPF_BLOCK] LC3_SIMD_ALIGNED;
    int32_t g = fade <= 0 ? 1 << 30 : 0;
    int32_t g_incr = fade ? ((fade > 0 ? 1 : -1) * ((1 << 30) + n/2) / n) : 0;

    lag += (w >> 1);

    const int32_t *y = x - xh < lag ? x + (nh - lag) : x - lag;
    const int32_t *y_end = xh + nh;

    int32_t *yh = yb + LTPF_HIST - (w-1), *xhist = xb + LTPF_HIST - (w-1);
    for (int j = 0; j < w-1; j++) {
        yh[j] = *y << 1;
        xhist[j] = x0[j] << 1;
        y = ++y < y_end ? y : xh;
    }

    for ( ; n > 0; n -= LTPF_BLOCK) {
        int nb = LC3_MIN(n, LTPF_BLOCK), n4 = nb >> 2;

        if (y_end - y >= nb) {
            copy_x2(y, yb + LTPF_HIST, n4);
            y = y + nb < y_end ? y + nb : xh;
        } else for (int j = 0; j < nb; j++) {
            yb[LTPF_HIST + j] = *y << 1;
            y = ++y < y_end ? y : xh;
        }

        copy_x2(x, xb + LTPF_HIST, n4);

        int32_t *out = x;
        if (fade) {
            memset(ub, 0, sizeof(ub));
            out = ub;
        }

        (w == 6 ? lc3_xt_ltpf_kernel_6 : lc3_xt_ltpf_kernel)(yh, xhist + 1, c, out, n4, (w >> 2) - 1);

        if (fade)
            for (int j = 0; j < nb; j++, g += g_incr)
                x[j] -= mulsh(-ub[j] << 2, g);

        x += nb;
        keep_history(yb);
        keep_history(xb);
    }
}

#endif /* LC3_DECODER */
