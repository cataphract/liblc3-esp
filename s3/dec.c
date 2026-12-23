/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Fast decoder on the ESP32-S3, see dec.h. The loops in assembly are in dec_*.S */

#include <string.h>
#include "dec.h"
#include "tables.h"
#include "tables_fx.h"

#if LC3_DECODER

typedef int32_t __attribute__((may_alias)) i32a;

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

/* state of the decoding loop, known to dec_spec.S */
struct s3_spec {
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

int lc3_s3_spec_pairs(struct s3_spec *r);
unsigned lc3_s3_spec_noise(int32_t *x, int n, int w, int s, unsigned seed, int *z);

int lc3_s3_get_quantized(lc3_bits_t *bits, bool high_rate, int nq, int ne,
    bool lsb_mode, int32_t *x, uint16_t *nf_seed)
{
    int an = bits->accu.n;

    if (an < 1)
        return 1;
    if (bits->ac.error)     /* the frame is refused in any case */
        return -1;

    struct s3_spec r = {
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
        int ret = lc3_s3_spec_pairs(&r);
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

void lc3_s3_fill_noise(int32_t *x, int i, int nq, int end, int w, int32_t s, unsigned seed)
{
    const unsigned mul = 31821, add = 13849;
    int z = 2*w;            /* zeros to skip before the next one is filled */

    if (i < nq)
        seed = lc3_s3_spec_noise(x + i, nq - i, w, s, seed, &z);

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
struct s3_band {            /* known to dec_shape.S */
    uint32_t l;             /* the sum of magnitudes is below l 2^t, about; */
    int t;                  /* t and np of an empty band are far below the others */
    int np;                 /* n plus the bit length of the peak, less 32 */
    int n, nx;              /* exponent of the gain, count of coefficients */
};

uint32_t lc3_s3_shape_peaks(struct s3_band *b, int nb, const int *lim, const int32_t *x, const int8_t *n,
    const int32_t *m, int kt, int *tmax);
void lc3_s3_shape_scale(const struct s3_band *b, int nb, const int32_t *x, const int32_t *m, int32_t *y,
    int ks, int kr);

int lc3_s3_shape(int nb, const int *lim,
    const int32_t *x, int s0, const int8_t *n, const int32_t *m, int32_t *y)
{
    struct s3_band bands[LC3_MAX_BANDS], *b = bands, *be = bands + nb;
    int tmax = INT32_MIN;

    /* --- Peak and bound of the sum of magnitudes, per band --- */

    uint32_t v = lc3_s3_shape_peaks(bands, nb, lim, x, n, m, 9 - s0, &tmax);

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
        lc3_s3_shape_scale(bands, nb, x, m, y, ks - 1, ks - 2 - 32 + 1);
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

void lc3_s3_sns_gains(const int32_t *scf, int nb, int32_t g_log2,
    const uint32_t *exp2_q30, int8_t *n, int32_t *m)
{
    int32_t t, v, d, f;

    /* k = (t >> 13) & 63, v = exp2[k] + ((exp2[k+1] - exp2[k]) f >> 13) with the 13 low bits f of t */
    __asm__ volatile (
        "loop       %4, 1f\n"
        "l32i       %0, %5, 0\n"
        "addi       %5, %5, 4\n"
        "add        %0, %0, %8\n"
        "extui      %3, %0, 13, 6\n"
        "addx4      %3, %3, %9\n"
        "l32i       %1, %3, 0\n"
        "l32i       %2, %3, 4\n"
        "slli       %3, %0, 19\n"
        "sub        %2, %2, %1\n"
        "srli       %3, %3, 6\n"
        "slli       %2, %2, 6\n"
        "srai       %0, %0, 19\n"
        "muluh      %2, %2, %3\n"
        "clamps     %0, %0, 7\n"
        "addi       %1, %1, 1\n"
        "add        %1, %1, %2\n"
        "srli       %1, %1, 1\n"
        "s8i        %0, %6, 0\n"
        "addi       %6, %6, 1\n"
        "s32i       %1, %7, 0\n"
        "addi       %7, %7, 4\n"
        "1:\n"
        : "=&a"(t), "=&a"(v), "=&a"(d), "=&a"(f), "+&a"(nb), "+&a"(scf), "+&a"(n), "+&a"(m)
        : "a"(g_log2), "a"(exp2_q30)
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
    int32_t largest[4] __attribute__((aligned(16))), a, b, c, d, n8 = n >> 3;

    __asm__ volatile (
        "ee.vldbc.32.ip     q5, %6, 4\n"
        "ee.vldbc.32.ip     q6, %6, 4\n"
        "ee.vldbc.32.ip     q7, %6, 4\n"
        "ssai               10\n"
        "ee.ld.128.usar.ip  q0, %4, 16\n"
        "ee.orq             q4, q7, q7\n"
        "loop               %8, 1f\n"
        "ee.vld.128.ip      q1, %4, 16\n"
        "ee.src.q.qup       q2, q0, q1\n"
        "ee.vld.128.ip      q1, %4, 16\n"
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
        "ee.movi.32.a       q2, %0, 0\n"
        "ee.movi.32.a       q2, %1, 1\n"
        "ee.movi.32.a       q2, %2, 2\n"
        "ee.movi.32.a       q2, %3, 3\n"
        "s16i               %0, %5, 0\n"
        "srli               %0, %0, 16\n"
        "s16i               %1, %5, 8\n"
        "srli               %1, %1, 16\n"
        "s16i               %2, %5, 16\n"
        "srli               %2, %2, 16\n"
        "s16i               %3, %5, 24\n"
        "srli               %3, %3, 16\n"
        "s16i               %0, %5, 4\n"
        "s16i               %1, %5, 12\n"
        "s16i               %2, %5, 20\n"
        "s16i               %3, %5, 28\n"
        "addi               %5, %5, 32\n"
        "1:\n"
        "ee.vst.128.ip      q4, %7, 0\n"
        : "=&a"(a), "=&a"(b), "=&a"(c), "=&a"(d), "+&a"(x), "+&a"(pcm), "+&a"(lp)
        : "a"(largest), "a"(n8)
        : "memory");

    a = LC3_MAX(largest[0], largest[1]);
    b = LC3_MAX(largest[2], largest[3]);
    return LC3_MAX(a, b);
}

void lc3_s3_store_s16(const int32_t *x, int n, int16_t *pcm, int stride)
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
        "loopnez    %4, 1f\n"
        "l32i       %0, %5, 0\n"
        "l32i       %1, %5, 4\n"
        "l32i       %2, %5, 8\n"
        "l32i       %3, %5, 12\n"
        "add        %0, %0, %8\n"
        "add        %1, %1, %8\n"
        "add        %2, %2, %8\n"
        "add        %3, %3, %8\n"
        "srai       %0, %0, 10\n"
        "srai       %1, %1, 10\n"
        "srai       %2, %2, 10\n"
        "srai       %3, %3, 10\n"
        "clamps     %0, %0, 15\n"
        "clamps     %1, %1, 15\n"
        "clamps     %2, %2, 15\n"
        "clamps     %3, %3, 15\n"
        "s16i       %0, %6, 0\n"
        "add        %6, %6, %7\n"
        "s16i       %1, %6, 0\n"
        "add        %6, %6, %7\n"
        "s16i       %2, %6, 0\n"
        "add        %6, %6, %7\n"
        "s16i       %3, %6, 0\n"
        "add        %6, %6, %7\n"
        "addi       %5, %5, 16\n"
        "1:\n"
        : "=&a"(a), "=&a"(b), "=&a"(c), "=&a"(d), "+&a"(n4), "+&a"(x), "+&a"(pcm)
        : "a"(stride * 2), "a"(rnd)
        : "memory");
}


/* ----------------------------------------------------------------------------
 *  LTPF
 * -------------------------------------------------------------------------- */

#define LTPF_BLOCK 16   /* less than the smallest lag, less half a filter: the lagged samples of a block are final */
#define LTPF_HIST  12   /* samples kept before a block, 11 used */

void lc3_s3_ltpf_kernel(const int32_t *y, const int32_t *x, const int32_t *c, int32_t *out, int n4, int loops);
void lc3_s3_ltpf_kernel_6(const int32_t *y, const int32_t *x, const int32_t *c, int32_t *out, int n4, int loops);

/* y = x << 1 for 4 n4 samples, y aligned to 16 bytes */
static inline void copy_x2(const int32_t *x, int32_t *y, int n4)
{
    __asm__ volatile (
        "ssai               1\n"
        "ee.ld.128.usar.ip  q0, %0, 16\n"
        "loop               %2, 1f\n"
        "ee.vld.128.ip      q1, %0, 16\n"
        "ee.src.q.qup       q2, q0, q1\n"
        "ee.vsl.32          q2, q2\n"
        "ee.vst.128.ip      q2, %1, 16\n"
        "1:\n"
        : "+&a"(x), "+&a"(y), "+&a"(n4) : : "memory");
}

/* the last LTPF_HIST samples of a block become the history of the next one */
static inline void keep_history(int32_t *b)
{
    const int32_t *s = b + LTPF_BLOCK;
    __asm__ volatile (
        "ee.vld.128.ip  q0, %0, 16\n"
        "ee.vld.128.ip  q1, %0, 16\n"
        "ee.vld.128.ip  q2, %0, 16\n"
        "ee.vst.128.ip  q0, %1, 16\n"
        "ee.vst.128.ip  q1, %1, 16\n"
        "ee.vst.128.ip  q2, %1, 16\n"
        : "+&a"(s), "+&a"(b) : : "memory");
}

void lc3_s3_ltpf_synthesize(const int32_t *xh, int nh, int lag,
    const int32_t *x0, int32_t *x, int n, const int32_t *c, int w, int fade)
{
    int32_t yb[LTPF_HIST + LTPF_BLOCK] __attribute__((aligned(16)));
    int32_t xb[LTPF_HIST + LTPF_BLOCK] __attribute__((aligned(16)));
    int32_t ub[LTPF_BLOCK] __attribute__((aligned(16)));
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

        (w == 6 ? lc3_s3_ltpf_kernel_6 : lc3_s3_ltpf_kernel)(yh, xhist + 1, c, out, n4, (w >> 2) - 1);

        if (fade)
            for (int j = 0; j < nb; j++, g += g_incr)
                x[j] -= mulsh(-ub[j] << 2, g);

        x += nb;
        keep_history(yb);
        keep_history(xb);
    }
}

#endif /* LC3_DECODER */


/* ----------------------------------------------------------------------------
 *  SNS, also for the encoder
 * -------------------------------------------------------------------------- */

void lc3_s3_idct16(const int32_t *x, int32_t *y, const int32_t *t)
{
    int32_t a[16], w[8];

    a[0] = (x[0] + x[8]) << 4;
    a[1] = (x[0] - x[8]) << 4;
    t += 84;

    for (int n = 2, step = 8; n <= 8; n <<= 1, step >>= 1) {
        t -= n*n;

        /* the odd frequencies of the level */
        const int32_t *xp = x + (step >> 1);
        for (int j = 0; j < n; j++, xp += step)
            w[j] = *xp << 6;

        for (int i = 0; i < n; i++) {
            const int32_t *wp = w, *tp = t + i;
            int32_t acc = 0, u, v, cnt = n;

            __asm__ volatile (
                "loop   %3, 1f\n"
                "l32i   %1, %4, 0\n"
                "l32i   %2, %5, 0\n"
                "addi   %4, %4, 4\n"
                "mulsh  %1, %1, %2\n"
                "add    %5, %5, %6\n"
                "add    %0, %0, %1\n"
                "1:\n"
                : "+&a"(acc), "=&a"(u), "=&a"(v), "+&a"(cnt), "+&a"(wp), "+&a"(tp)
                : "a"(n * 4) : "memory");

            int32_t p = a[i];
            a[i] = p + acc;
            a[2*n-1-i] = p - acc;
        }
    }

    for (int i = 0; i < 16; i++)
        y[i] = (a[i] + (1 << 5)) >> 6;
}
