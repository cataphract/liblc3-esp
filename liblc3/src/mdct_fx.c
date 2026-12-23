/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/******************************************************************************
 *  Integer forward and inverse MDCT of the fast encoder and decoder, for chips without an FPU.
 *
 *  Same algorithm and data flow as lc3_mdct_forward() in mdct.c, in int32 arithmetic: Q14 window, Q31 rotation and
 *  FFT twiddles built once from the float tables of tables.c. Every product is one mulh (the high 32 bits of a
 *  signed 32 x 32 product, one instruction on RV32IM). The data carry FX_G = 5 more fractional bits from the
 *  pre-rotation to the post-rotation, so the truncation of each mulh stays far below the LSB of the result.
 *  Range: the window output is below 2^16, 2^22 with its FX_G + 1 fractional bits, the pre-rotation output below 2^22,
 *  and an FFT of 240 points grows it by at most 240, so every FFT value stays below 2^30.
 *  Block floating point: the window output of each frame is shifted left until it fills these 22 bits, and the spectrum
 *  shifted back and rounded. The truncations would otherwise add a noise that the encoder codes, and that is heard,
 *  between the attacks and in the pauses.
 ******************************************************************************/

#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "mdct_fx.h"
#include "tables.h"
#if LC3_S3_VECTOR
#include "mdct_s3.h"
#endif

typedef int32_t __attribute__((may_alias)) i32a;
typedef struct { i32a re, im; } cx_t;
#if LC3_S3_VECTOR
typedef int16_t __attribute__((may_alias)) i16a;
#endif

#define FX_G 5   /* extra fractional bits of the data between the pre- and the post-rotation */

/* high 32 bits of a signed 32 x 32 product (one mulh on RV32IM) */
static inline int32_t mulh(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 32); }

/* (a * wa + b * wb) / 2^31 for Q31 wa, wb */
static inline int32_t mac2_q31(int32_t a, int32_t wa, int32_t b, int32_t wb)
{
    return (int32_t)((uint32_t)(mulh(a, wa) + mulh(b, wb)) << 1);
}

/* unshifted sum of two mulh, in unsigned arithmetic: sums of several of these are shifted left by 1 once, which equals
 * the sum of the individually shifted terms modulo 2^32 */
static inline uint32_t mh2(int32_t a, int32_t wa, int32_t b, int32_t wb)
{
    return (uint32_t)mulh(a, wa) + (uint32_t)mulh(b, wb);
}

struct fx_tab {
    int ns, nd, n4;
    int8_t nb3, nb2;
    int8_t bf4_step[3];           /* the entries of bf4 a stage uses: one every so many */
    int16_t *win;                 /* ns + nd, Q14: window of the forward transform (lc3_mdct_fx_forward_ready()) */
    int32_t *rot;                 /* n4 complex, Q31 (re, im interleaved) */
    int32_t *bf3[2];              /* [n3 * 2 complex] Q31: the twiddles of x1 and x2 */
    int n3[2];
    int32_t *bf2[5];              /* [n2 complex] Q31 */
    int n2[5];
    int32_t *bf4[3];              /* radix-4 pairs of bf2 stages (a > 1): [a * 3 complex] t, t^2, t^3 Q31; all stages
                                   * share the table of the last one */
    int32_t *iwin;                /* ns + nd, Q30: window of the inverse transform (built by lc3_mdct_fx_ready()) */
#if LC3_S3_VECTOR
    uint16_t *loc;                /* data order of the FFT of s3/mdct_s3.S; NULL: the C code runs, and `win` has its order */
#endif
};

static struct fx_tab *tabs[LC3_NUM_DT][LC3_NUM_SRATE];

static int32_t q31(double v)
{
    double r = nearbyint(v * 2147483648.0);
    return (int32_t)(r > 2147483647.0 ? 2147483647.0 : r < -2147483647.0 ? -2147483647.0 : r);
}

#if LC3_S3_VECTOR
/* ---- ESP32-S3: tables of s3/mdct_s3.S ---- */

static void *malloc16(size_t size)   /* aligned to 16 bytes, never freed */
{
    void *p = malloc(size + 15);
    return p ? (void *)(((uintptr_t)p + 15) & ~(uintptr_t)15) : NULL;
}

/* The offsets of the first input of the butterflies of the last stage: input i of a stage, of radix r, is n / r apart,
 * n the count of points that the stages before it left. False when out of memory */
static bool s3_loc(struct fx_tab *t)
{
    int n4 = t->n4, a = 1, n = n4, r = 5;

    if (n4 / 5 % 4)
        return true;   /* 30 and 90 points: the first stages have no blocks of 4 butterflies */

    int nl = t->nb2 & 1 ? n4 / 2 : n4 / 4;
    uint16_t *loc = malloc(nl * sizeof(*loc));
    if (!loc)
        return false;

    loc[0] = 0;
    for (int i3 = 0; a < nl; a *= r, r = i3++ < t->nb3 ? 3 : 4) {
        n /= r;
        for (int j = a; j < a * r; j++)
            loc[j] = loc[j % a] + j / a * n;
    }
    for (int j = 0; j < nl; j++)   /* blocks of 4 complex numbers */
        loc[j] = (loc[j] / 4) * 32 + (loc[j] % 4) * 4;
    t->loc = loc;
    return true;
}

/* The window in the order in which mdct_window_s3() reads it, Q14, padded with zeros to blocks of 8 */
static bool s3_win(struct fx_tab *t, const int16_t *win)
{
    int ns = t->ns, n = t->n4, e = t->nd - n, n8 = (n + 7) & ~7, e8 = (e + 7) & ~7;
    int16_t *w = malloc16((3 * n8 + e8) * sizeof(*w));
    if (!w)
        return false;
    t->win = w;

    #define BLOCK(n, v) for (int i = 0; i < 8; i++, w++) { int p = k + i; *w = p < (n) ? (v) : 0; }
    for (int k = 0; k < n8; k += 8) {
        BLOCK(n, win[n - 1 - p])
        BLOCK(n, win[n + p])
    }
    for (int k = 0; k < n8; k += 8) {
        BLOCK(n, win[ns + n - 1 - p])
        if (k < e8)
            BLOCK(e, -win[ns + n + p])
    }
    #undef BLOCK
    return true;
}
#endif

static struct fx_tab *get_tab(enum lc3_dt dt, enum lc3_srate sr)
{
    struct fx_tab *t = tabs[dt][sr];
    if (t)
        return t;

    t = calloc(1, sizeof(*t));
    if (!t)
        return NULL;

    const struct lc3_mdct_rot_def *rot = lc3_mdct_rot[dt][sr];
    t->ns = lc3_ns(dt, sr);
    t->nd = lc3_nd(dt, sr);
    t->n4 = rot->n4;

    t->rot = malloc(t->n4 * 2 * sizeof(int32_t));
    if (!t->rot)
        goto fail;
    for (int i = 0; i < t->n4; i++) {
        t->rot[2*i  ] = q31(rot->w[i].re);
        t->rot[2*i+1] = q31(rot->w[i].im);
    }

    /* FFT of ns/2 points = 5 * 3^n3 * 2^n2, as in fft() of mdct.c */
    int n = t->ns / 2 / 5, i3, i2;
    for (i3 = 0; n & (n-1); i3++) {
        const struct lc3_fft_bf3_twiddles *tw = lc3_fft_twiddles_bf3[i3];
        int n3 = tw->n3;
        t->n3[i3] = n3;
        t->bf3[i3] = malloc(n3 * 2 * 2 * sizeof(int32_t));
        if (!t->bf3[i3])
            goto fail;
        const struct lc3_complex *c = (const struct lc3_complex *)tw->t;
        for (int k = 0; k < n3 * 2; k++) {
            t->bf3[i3][2*k  ] = q31(c[k].re);
            t->bf3[i3][2*k+1] = q31(c[k].im);
        }
        n /= 3;
    }
    t->nb3 = i3;
    for (i2 = 0; n > 1; i2++, n >>= 1)
        t->n2[i2] = lc3_fft_twiddles_bf2[i2][i3]->n2;
    t->nb2 = i2;

    /* the stages in pairs (n2 = a, 2a) run as radix-4, as in fft(); only the others need a radix-2 table */
    int np = 0;
    while (2*np + 1 < i2 && t->n2[2*np + 1] == 2 * t->n2[2*np])
        np++;
    for (int s2 = 2*np; s2 < i2; s2++) {
        const struct lc3_fft_bf2_twiddles *tw = lc3_fft_twiddles_bf2[s2][i3];
        t->bf2[s2] = malloc(tw->n2 * 2 * sizeof(int32_t));
        if (!t->bf2[s2])
            goto fail;
        for (int k = 0; k < tw->n2; k++) {
            t->bf2[s2][2*k  ] = q31(tw->t[k].re);
            t->bf2[s2][2*k+1] = q31(tw->t[k].im);
        }
    }

    /* two consecutive radix-2 stages (n2 = a, 2a) merge into one radix-4 stage with twiddles t, t^2, t^3 where
     * t = exp(-2 pi i j / 4a) is the twiddle of the second stage; the first stage's twiddle is t^2. The next pair has
     * 4 a: its entry 4 j is entry j of this one, so only the last pair needs a table */
    for (int p = np - 1; p >= 0; p--) {
        int s2 = 2*p, a = t->n2[s2];
        if (a == 1)
            continue;   /* a = 1: the twiddles are 1 and -i, handled without multiplications */
        t->bf4_step[p] = 1;
        if (p < np - 1) {
            t->bf4[p] = t->bf4[p + 1];
            t->bf4_step[p] = 4 * t->bf4_step[p + 1];
            continue;
        }
        const struct lc3_fft_bf2_twiddles *w1 = lc3_fft_twiddles_bf2[s2][i3];
        const struct lc3_fft_bf2_twiddles *w2 = lc3_fft_twiddles_bf2[s2 + 1][i3];
        t->bf4[s2 / 2] = malloc(a * 6 * sizeof(int32_t));
        if (!t->bf4[s2 / 2])
            goto fail;
        for (int j = 0; j < a; j++) {
            double tr = w2->t[j].re, ti = w2->t[j].im;
            double sr = w1->t[j].re, si = w1->t[j].im;            /* t^2 */
            double cr = tr * sr - ti * si, ci = tr * si + ti * sr; /* t^3 */
            int32_t *o = t->bf4[s2 / 2] + 6 * j;
            o[0] = q31(tr); o[1] = q31(ti);
            o[2] = q31(sr); o[3] = q31(si);
            o[4] = q31(cr); o[5] = q31(ci);
        }
    }

#if LC3_S3_VECTOR
    if (!s3_loc(t))
        goto fail;
#endif

    tabs[dt][sr] = t;
    return t;

fail:
    /* leaks on allocation failure are acceptable: the setup of the encoder or decoder fails */
    return NULL;
}

/* ---- FFT ---- */

static inline void fft_5(const cx_t *x, cx_t *y, int n)
{
    enum { COS1 = 663608942, COS2 = -1737350766, SIN1 = -2042378317, SIN2 = -1262259218 }; /* Q31 */

    for (int i = 0; i < n; i++, x++, y += 5) {
        int32_t s14r = x[1*n].re + x[4*n].re, s14i = x[1*n].im + x[4*n].im;
        int32_t d14r = x[1*n].re - x[4*n].re, d14i = x[1*n].im - x[4*n].im;
        int32_t s23r = x[2*n].re + x[3*n].re, s23i = x[2*n].im + x[3*n].im;
        int32_t d23r = x[2*n].re - x[3*n].re, d23i = x[2*n].im - x[3*n].im;

        uint32_t a1r = mh2(s14r, COS1, s23r, COS2), a1i = mh2(s14i, COS1, s23i, COS2);
        uint32_t a2r = mh2(s14r, COS2, s23r, COS1), a2i = mh2(s14i, COS2, s23i, COS1);
        uint32_t b1r = mh2(d14i, SIN1, d23i, SIN2), b1i = mh2(d14r, SIN1, d23r, SIN2);
        uint32_t b2r = mh2(d14i, SIN2, -d23i, SIN1), b2i = mh2(d14r, SIN2, -d23r, SIN1);

        y[0].re = x[0].re + s14r + s23r;
        y[0].im = x[0].im + s14i + s23i;

        y[1].re = x[0].re + (int32_t)((a1r - b1r) << 1);
        y[1].im = x[0].im + (int32_t)((a1i + b1i) << 1);

        y[2].re = x[0].re + (int32_t)((a2r - b2r) << 1);
        y[2].im = x[0].im + (int32_t)((a2i + b2i) << 1);

        y[3].re = x[0].re + (int32_t)((a2r + b2r) << 1);
        y[3].im = x[0].im + (int32_t)((a2i - b2i) << 1);

        y[4].re = x[0].re + (int32_t)((a1r + b1r) << 1);
        y[4].im = x[0].im + (int32_t)((a1i - b1i) << 1);
    }
}

/* radix 3: t1 = x1 * T1, t2 = x2 * T2 (twiddles of the stage), then the 3-point DFT of (x0, t1, t2) with
 * W = exp(-2 pi i / 3): y0 = x0 + s, y1,2 = x0 - s / 2 -+ i sin60 (t1 - t2) for s = t1 + t2 */
static inline void fft_bf3(int n3, const int32_t *tw, const cx_t *x, cx_t *y, int n)
{
    enum { SIN60 = 1859775393 };   /* Q31 */
    const cx_t *x0 = x, *x1 = x0 + n*n3, *x2 = x1 + n*n3;
    cx_t *y0 = y, *y1 = y0 + n3, *y2 = y1 + n3;

    for (int i = 0; i < n; i++, y0 += 3*n3, y1 += 3*n3, y2 += 3*n3)
        for (int j = 0; j < n3; j++, x0++, x1++, x2++) {
            const int32_t *a = tw + 4*j;
            int32_t x1r = x1->re, x1i = x1->im, x2r = x2->re, x2i = x2->im;

            int32_t t1r = (int32_t)(((uint32_t)mulh(x1r, a[0]) - (uint32_t)mulh(x1i, a[1])) << 1);
            int32_t t1i = (int32_t)(((uint32_t)mulh(x1i, a[0]) + (uint32_t)mulh(x1r, a[1])) << 1);
            int32_t t2r = (int32_t)(((uint32_t)mulh(x2r, a[2]) - (uint32_t)mulh(x2i, a[3])) << 1);
            int32_t t2i = (int32_t)(((uint32_t)mulh(x2i, a[2]) + (uint32_t)mulh(x2r, a[3])) << 1);

            int32_t sr = t1r + t2r, si = t1i + t2i;
            int32_t mr = x0->re - ((sr + 1) >> 1), mi = x0->im - ((si + 1) >> 1);
            int32_t dr = (int32_t)((uint32_t)mulh(t1r - t2r, SIN60) << 1), di = (int32_t)((uint32_t)mulh(t1i - t2i, SIN60) << 1);

            y0[j].re = x0->re + sr;  y0[j].im = x0->im + si;
            y1[j].re = mr + di;      y1[j].im = mi - dr;
            y2[j].re = mr - di;      y2[j].im = mi + dr;
        }
}

static inline void fft_bf2(int n2, const int32_t *tw, const cx_t *x, cx_t *y, int n)
{
    const cx_t *x0 = x, *x1 = x0 + n*n2;
    cx_t *y0 = y, *y1 = y0 + n2;

    for (int i = 0; i < n; i++, y0 += 2*n2, y1 += 2*n2)
        for (int j = 0; j < n2; j++, x0++, x1++) {
            int32_t wr = tw[2*j], wi = tw[2*j+1], xr = x1->re, xi = x1->im;
            int32_t tr = mac2_q31(xr, wr, -xi, wi);
            int32_t ti = mac2_q31(xi, wr, xr, wi);

            y0[j].re = x0->re + tr;  y0[j].im = x0->im + ti;
            y1[j].re = x0->re - tr;  y1[j].im = x0->im - ti;
        }
}

/* Two radix-2 stages (n2 = a, 2a) as one radix-4 stage. n = the count of the first stage. With
 * C' = t*C, B' = t^2*B, D' = t^3*D:  z0 = A+C'+B'+D', z2 = A-C'+B'-D', z1 = A-B'-i(C'-D'), z3 = A-B'+i(C'-D').
 * Inputs A, C, B, D are q = n*a/2 apart, outputs z0..z3 are a apart; the twiddles are every step-th entry of tw. */
static inline void fft_bf4(int a, const int32_t *tw, int step, const cx_t *x, cx_t *y, int n)
{
    int q = n * a / 2;
    const cx_t *xa = x, *xc = x + q, *xb = x + 2*q, *xd = x + 3*q;

    for (int i = 0; i < n / 2; i++, y += 4*a) {
        const int32_t *w = tw;
        for (int j = 0; j < a; j++, xa++, xb++, xc++, xd++, w += 6*step) {
            int32_t cr = xc->re, ci = xc->im, br = xb->re, bi = xb->im, dr = xd->re, di = xd->im;

            int32_t c_r = mac2_q31(cr, w[0], -ci, w[1]), c_i = mac2_q31(ci, w[0], cr, w[1]);
            int32_t b_r = mac2_q31(br, w[2], -bi, w[3]), b_i = mac2_q31(bi, w[2], br, w[3]);
            int32_t d_r = mac2_q31(dr, w[4], -di, w[5]), d_i = mac2_q31(di, w[4], dr, w[5]);

            int32_t sr = xa->re + b_r + c_r + d_r, si = xa->im + b_i + c_i + d_i;     /* z0 */
            int32_t tr = xa->re + b_r - c_r - d_r, ti = xa->im + b_i - c_i - d_i;     /* z2 */
            int32_t ur = xa->re - b_r, ui = xa->im - b_i;
            int32_t er = c_r - d_r, ei = c_i - d_i;

            y[j].re       = sr;       y[j].im       = si;
            y[j + 2*a].re = tr;       y[j + 2*a].im = ti;
            y[j + a].re   = ur + ei;  y[j + a].im   = ui - er;      /* A-B' - i(C'-D') */
            y[j + 3*a].re = ur - ei;  y[j + 3*a].im = ui + er;      /* A-B' + i(C'-D') */
        }
    }
}

/* The same with a = 1 (t = 1): no multiplications, exact */
static inline void fft_bf4_a1(const cx_t *x, cx_t *y, int n)
{
    int q = n / 2;
    const cx_t *xa = x, *xc = x + q, *xb = x + 2*q, *xd = x + 3*q;

    for (int i = 0; i < n / 2; i++, y += 4, xa++, xb++, xc++, xd++) {
        int32_t sr = xa->re + xb->re + xc->re + xd->re, si = xa->im + xb->im + xc->im + xd->im;
        int32_t tr = xa->re + xb->re - xc->re - xd->re, ti = xa->im + xb->im - xc->im - xd->im;
        int32_t ur = xa->re - xb->re, ui = xa->im - xb->im;
        int32_t er = xc->re - xd->re, ei = xc->im - xd->im;

        y[0].re = sr;       y[0].im = si;
        y[2].re = tr;       y[2].im = ti;
        y[1].re = ur + ei;  y[1].im = ui - er;
        y[3].re = ur - ei;  y[3].im = ui + er;
    }
}

static cx_t *fft(const struct fx_tab *t, const cx_t *x, int n, cx_t *y0, cx_t *y1)
{
    cx_t *y[2] = { y1, y0 };
    int i3, i2, is = 0;

    fft_5(x, y[is], n /= 5);

    for (i3 = 0; i3 < t->nb3; i3++, is ^= 1)
        fft_bf3(t->n3[i3], t->bf3[i3], y[is], y[is ^ 1], n /= 3);

    for (i2 = 0; i2 + 1 < t->nb2 && t->n2[i2 + 1] == 2 * t->n2[i2]; i2 += 2, is ^= 1) {
        int a = t->n2[i2];
        n >>= 1;
        if (a == 1)
            fft_bf4_a1(y[is], y[is ^ 1], n);
        else
            fft_bf4(a, t->bf4[i2 / 2], t->bf4_step[i2 / 2], y[is], y[is ^ 1], n);
        n >>= 1;
    }

    for ( ; i2 < t->nb2; i2++, is ^= 1)
        fft_bf2(t->n2[i2], t->bf2[i2], y[is], y[is ^ 1], n >>= 1);

    return y[is];
}

#if LC3_S3_VECTOR
/* fft() on the blocks x (overwritten), y in natural order */
static inline __attribute__((always_inline)) void fft_s3(const struct fx_tab *t, int32_t *x, int32_t *y)
{
    int n = t->n4 / 5, i2;

    lc3_s3_fft5(x, n);

    for (int i3 = 0; i3 < t->nb3; i3++)
        lc3_s3_fft_bf3(x, t->loc, t->bf3[i3], t->n3[i3], n /= 3);

    for (i2 = 0; i2 + 1 < t->nb2; i2 += 2) {
        const int32_t *tw = t->bf4[i2 / 2];
        int a = t->n2[i2], step = 24 * t->bf4_step[i2 / 2];
        n >>= 2;
        if (n == 1)
            lc3_s3_fft_bf4_last(x, t->loc, tw, a, y);
        else if (n == 2)
            lc3_s3_fft_bf4_2(x, t->loc, tw, step, a);
        else
            for (int i = 0; i < n; i += 4)
                lc3_s3_fft_bf4(x + 2*i, t->loc, tw, step, a, n);
    }

    if (i2 < t->nb2)
        lc3_s3_fft_bf2_last(x, t->loc, t->bf2[i2], t->n2[i2], y);
}
#endif

/* ---- windowing and rotations ---- */

/* the output carries FX_G + 1 more fractional bits than the Q14 window product (below 2^16, so below 2^22) */
#define WIN_SH (14 - FX_G - 1)

/* return: the headroom of the output, the left shift that keeps it below 2^22 */
static int mdct_window(const struct fx_tab *t, const int16_t *x, int stride, int16_t *d, int32_t *y)
{
    const int16_t *win = t->win;
    int ns = t->ns, nd = t->nd;

    const int16_t *w0 = win, *w1 = w0 + ns;
    const int16_t *w2 = w1, *w3 = w2 + nd;

    const int16_t *x0 = x + (ns-nd) * stride, *x1 = x0;
    int32_t *y0 = y + ns/2, *y1 = y0;
    int16_t *d0 = d, *d1 = d + nd;

    uint32_t m = 1;   /* the OR of the magnitudes (ones' complement) */
    int32_t v;

    while (x1 > x) {
        x1 -= stride;
        *(--y0) = v = (*d0 * *(w0++) - *x1 * *(--w1)) >> WIN_SH;
        m |= (uint32_t)(v ^ (v >> 31));
        *(y1++) = v = (*(d0++) = *x0) * *(w2++) >> WIN_SH;
        m |= (uint32_t)(v ^ (v >> 31));
        x0 += stride;

        x1 -= stride;
        *(--y0) = v = (*d0 * *(w0++) - *x1 * *(--w1)) >> WIN_SH;
        m |= (uint32_t)(v ^ (v >> 31));
        *(y1++) = v = (*(d0++) = *x0) * *(w2++) >> WIN_SH;
        m |= (uint32_t)(v ^ (v >> 31));
        x0 += stride;
    }

    for (x1 += ns * stride; x0 < x1; ) {
        *(--y0) = v = (*d0 * *(w0++) - *(--d1) * *(--w1)) >> WIN_SH;
        m |= (uint32_t)(v ^ (v >> 31));
        x1 -= stride;
        *(y1++) = v = ((*(d0++) = *x0) * *(w2++) + (*d1 = *x1) * *(--w3)) >> WIN_SH;
        m |= (uint32_t)(v ^ (v >> 31));
        x0 += stride;

        *(--y0) = v = (*d0 * *(w0++) - *(--d1) * *(--w1)) >> WIN_SH;
        m |= (uint32_t)(v ^ (v >> 31));
        x1 -= stride;
        *(y1++) = v = ((*(d0++) = *x0) * *(w2++) + (*d1 = *x1) * *(--w3)) >> WIN_SH;
        m |= (uint32_t)(v ^ (v >> 31));
        x0 += stride;
    }

    int sh = __builtin_clz(m) - 10;
    return sh > 0 ? sh : 0;
}

static inline int32_t shl(int32_t v, int sh) { return (int32_t)((uint32_t)v << sh); }

/* x carries FX_G + 1 more fractional bits (from mdct_window): shifted left by sh, times a Q31 factor, high word */
static void mdct_pre_fft(const struct fx_tab *t, const int32_t *x, int sh, cx_t *y)
{
    int n4 = t->n4;

    const int32_t *x0 = x, *x1 = x0 + 2*n4;
    const int32_t *w0 = t->rot, *w1 = w0 + 2*n4;
    cx_t *y0 = y, *y1 = y0 + n4;

    while (x0 < x1) {
        int32_t uwr = w0[0], uwi = w0[1]; w0 += 2;
        int32_t xa = shl(*(--x1), sh), xb = shl(*x0, sh);
        int32_t ur = mulh(-xa, uwr) + mulh(xb, uwi);
        xb = shl(*(x0++), sh); xa = shl(*x1, sh);
        int32_t ui = mulh(xb, uwr) + mulh(xa, uwi);

        w1 -= 2;
        int32_t vwr = w1[0], vwi = w1[1];
        xa = shl(*(--x1), sh); xb = shl(*x0, sh);
        int32_t vr = mulh(-xa, vwi) + mulh(xb, vwr);
        xb = shl(*(x0++), sh); xa = shl(*x1, sh);
        int32_t vi = -mulh(xb, vwi) - mulh(xa, vwr);

        y0->re = ur; y0->im = ui; y0++;
        --y1; y1->re = vr; y1->im = vi;
    }
}

#if LC3_S3_VECTOR
/* mdct_window() for the kernels. The first n samples of the delay line are in reverse order; y is that of
 * mdct_window(), but for the reverse order of the words in each 16 bytes of its second half. y is aligned to 16 */
static inline __attribute__((always_inline)) int mdct_window_s3(
    const struct fx_tab *t, const int16_t *x, int stride, int16_t *d, int32_t *y)
{
    int n = t->n4, e = t->nd - n, n8 = (n + 7) & ~7, e8 = (e + 7) & ~7;
    const int16_t *w = t->win;
    int32_t mm[8] __attribute__((aligned(16))) = { 0, 0, 0, 0, -1, -1, -1, -1 };
    typedef struct { int32_t v[4]; } __attribute__((may_alias)) block_t;

    /* the samples before those of the delay line, in the second half of y */
    i16a *s = (i16a *)(y + 2*n - n8 / 2);
    int i = e;
    memcpy(s, d + n, e * sizeof(*s));
    if (stride == 2 && !(e & 3)) {
        lc3_s3_copy2(x, (int16_t *)s + e, (n - e) / 8);
        i += (n - e) & ~7;
    }
    for ( ; i < n; i++)
        s[i] = x[(i - e) * stride];
    x += (n - e) * stride;
    lc3_s3_mdct_win2(d, (const int16_t *)s, w, y, 16, n8 / 8, mm);
    w += 2 * n8;

    i = 0;
    if (stride <= 2) {
        for ( ; (uintptr_t)(d + i) & 15; i++)
            d[i] = x[(n - 1 - i) * stride];
        int nb = (n - i) / 8;
        lc3_s3_reverse(x + (n - i - 8*nb) * stride, stride, d + i, nb);
        i += 8*nb;
    }
    for ( ; i < n; i++)
        d[i] = x[(n - 1 - i) * stride];
    x += n * stride;

    s = (i16a *)(y + n);
    for (i = 0; i < e; i++, x += stride)
        s[i] = d[n + i] = *x;

    /* a last block of 4 values: the kernel writes 4 more, below the second half */
    block_t keep = *(block_t *)(y + n - 4);
    lc3_s3_mdct_win2(d, (const int16_t *)s, w, y + 2*n - 4, -16, e8 / 8, mm);
    lc3_s3_mdct_win1(d + e8, w + 2 * e8, y + 2*n - 4 - e8, -16, (n8 - e8) / 8, mm);
    *(block_t *)(y + n - 4) = keep;

    uint32_t m = 1;
    for (i = 0; i < 4; i++)
        m |= (uint32_t)mm[i] | (uint32_t)~mm[4 + i];

    int sh = __builtin_clz(m) - 10;
    return sh > 0 ? sh : 0;
}

/* mdct_pre_fft() in place, from the order of mdct_window_s3() to the blocks of the FFT */
static inline __attribute__((always_inline)) void mdct_pre_fft_s3(const struct fx_tab *t, int32_t *x, int sh)
{
    int n = t->n4;

    if (n & 4) {   /* the kernel takes 8 points at a time from the ends: the 4 in the middle */
        int32_t *b = x + n - 4;
        int32_t o[8];
        for (int i = 0; i < 2; i++) {
            const int32_t *w = t->rot + n - 4 + 2*i, *v = t->rot + n + 2 - 2*i;
            int32_t xb = shl(b[2*i], sh), xa = shl(b[4 + 2*i], sh);
            o[i] = mulh(-xa, w[0]) + mulh(xb, w[1]);
            o[4 + i] = mulh(xb, w[0]) + mulh(xa, w[1]);
            xb = shl(b[2*i + 1], sh); xa = shl(b[4 + 2*i + 1], sh);
            o[3 - i] = mulh(-xa, v[1]) + mulh(xb, v[0]);
            o[7 - i] = -mulh(xb, v[1]) - mulh(xa, v[0]);
        }
        memcpy(b, o, sizeof(o));
    }
    lc3_s3_mdct_pre_fft(x, t->rot, n, sh);
}
#endif

typedef int32_t __attribute__((may_alias)) i32a_t;

/* x carries FX_G = 5 fractional bits, so mulh(x, Q31 w) = x w 2^(FX_G - 1) = x w 16: the output is in Q4 (value x 16),
 * after a right shift by sh, rounded */
static void mdct_post_fft_q4(const struct fx_tab *t, const cx_t *x, int sh, i32a_t *y)
{
    int32_t rnd = sh ? 1 << (sh - 1) : 0;
    int n4 = t->n4, n8 = n4 >> 1;

    const int32_t *w0 = t->rot + 2*n8, *w1 = w0 - 2;
    const cx_t *x0 = x + n8, *x1 = x0 - 1;

    i32a_t *y0 = y + n4, *y1 = y0;

    for ( ; y1 > y; x0++, x1--, w0 += 2, w1 -= 2) {
        int32_t w0r = w0[0], w0i = w0[1], w1r = w1[0], w1i = w1[1];
        int32_t x0r = x0->re, x0i = x0->im, x1r = x1->re, x1i = x1->im;

        *(y0++) = (mulh(x0i, w0i) + mulh(x0r, w0r) + rnd) >> sh;
        *(y0++) = (mulh(x1r, w1i) - mulh(x1i, w1r) + rnd) >> sh;
        *(--y1) = (mulh(x0r, w0i) - mulh(x0i, w0r) + rnd) >> sh;
        *(--y1) = (mulh(x1i, w1i) + mulh(x1r, w1r) + rnd) >> sh;
    }
}

int lc3_mdct_forward_fx_q4(enum lc3_dt dt, enum lc3_srate sr,
    const int16_t *x, int stride, int16_t *d, int32_t *y)
{
    const struct fx_tab *t = tabs[dt][sr];
    if (!t || !t->win) {
        if (lc3_mdct_fx_forward_ready(dt, sr) != 0)
            return -1;
        t = tabs[dt][sr];
    }

#if LC3_S3_VECTOR
    cx_t buffer[LC3_MAX_NS / 2] __attribute__((aligned(16)));
#else
    cx_t buffer[LC3_MAX_NS / 2];
#endif
    cx_t *z = (cx_t *)y;
    int ns = t->ns;

#if LC3_S3_VECTOR
    if (t->loc) {
        int32_t *b = (int32_t *)buffer;
        int sh = mdct_window_s3(t, x, stride, d, b);
        mdct_pre_fft_s3(t, b, sh);
        fft_s3(t, b, y);
        lc3_s3_mdct_post_fft(y, t->rot, t->n4, sh);
        return 0;
    }
#endif
    int sh = mdct_window(t, x, stride, d, (int32_t *)buffer);
    mdct_pre_fft(t, (int32_t *)buffer, sh, buffer);
    cx_t *r = fft(t, buffer, ns/2, buffer, z);
    mdct_post_fft_q4(t, r, sh, (i32a_t *)y);
    return 0;
}

int lc3_mdct_fx_forward_ready(enum lc3_dt dt, enum lc3_srate sr)
{
    struct fx_tab *t = get_tab(dt, sr);
    if (!t)
        return -1;
    if (t->win)
        return 0;

    const float *win = lc3_mdct_win[dt][sr];
    int16_t *iwin = malloc((t->ns + t->nd) * sizeof(int16_t));
    if (!iwin)
        return -1;
    for (int i = 0; i < t->ns + t->nd; i++) {
        long r = lrintf(win[i] * 16384.0f);
        iwin[i] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
#if LC3_S3_VECTOR
    if (t->loc) {
        bool ok = s3_win(t, iwin);
        free(iwin);
        return ok ? 0 : -1;
    }
#endif
    t->win = iwin;
    return 0;
}

/* ---- inverse MDCT (fast decoder) ----
 *
 * Same data flow as lc3_mdct_inverse() in mdct.c, with the tables of the forward transform: the rotations and the
 * FFT keep the scale of the float transform (each product is a mulh with a Q31 twiddle, times 2). Range: with inputs
 * below 2^22, the pre-rotation output is below 2^22 * sqrt(2) * 0.43 (largest twiddle) and an FFT of n4 points grows
 * it by at most n4 (240): every FFT value stays below 2^29. The window (Q14) and the frame exponent bring the samples
 * to Q10, the format of the delay line and of the output. */

static void imdct_pre_fft(const struct fx_tab *t, const int32_t *x, cx_t *y)
{
    int n4 = t->n4;

    const int32_t *x0 = x, *x1 = x0 + 2*n4;
    const int32_t *w0 = t->rot, *w1 = w0 + 2*n4;
    cx_t *y0 = y, *y1 = y0 + n4;

    while (x0 < x1) {
        int32_t u0 = *(x0++), u1 = *(--x1);
        int32_t v0 = *(x0++), v1 = *(--x1);
        int32_t uwr = w0[0], uwi = w0[1];
        w0 += 2; w1 -= 2;
        int32_t vwr = w1[0], vwi = w1[1];

        y0->re = -mac2_q31(u0, uwr, u1, uwi);
        y0->im = mac2_q31(u0, uwi, -u1, uwr);
        y0++;

        --y1;
        y1->re = -mac2_q31(v1, vwr, v0, vwi);
        y1->im = mac2_q31(v1, vwi, -v0, vwr);
    }
}

static void imdct_post_fft(const struct fx_tab *t, const cx_t *x, int32_t *y)
{
    int n4 = t->n4;

    const int32_t *w0 = t->rot, *w1 = w0 + 2*n4;
    const cx_t *x0 = x, *x1 = x0 + n4;

    int32_t *y0 = y, *y1 = y0 + 2*n4;

    while (x0 < x1) {
        cx_t uz = *(x0++), vz = *(--x1);
        int32_t uwr = w0[0], uwi = w0[1];
        w0 += 2; w1 -= 2;
        int32_t vwr = w1[0], vwi = w1[1];

        *(y0++) = mac2_q31(uz.re, uwi, -uz.im, uwr);
        *(--y1) = mac2_q31(uz.re, uwr, uz.im, uwi);

        *(--y1) = mac2_q31(vz.re, vwi, -vz.im, vwr);
        *(y0++) = mac2_q31(vz.re, vwr, vz.im, vwi);
    }
}

/* x times the Q30 window w, to Q10 with the left shift k (k < 0: rounded right shift) */
static inline int32_t imdct_mulw(int32_t x, int32_t w, int k)
{
    int32_t p = mulh(x, w);
    return k >= 0 ? (int32_t)((uint32_t)p << k) : (p + (1 << (-k - 1))) >> -k;
}

static void imdct_window(const struct fx_tab *t, const int32_t *x, int k, int32_t *d, int32_t *y)
{
    const int32_t *win = t->iwin;
    int n4 = t->ns >> 1, nd = t->nd;
    const int32_t *w2 = win, *w0 = w2 + 3*n4, *w1 = w0;

    const int32_t *x0 = d + nd-n4, *x1 = x0;
    int32_t *y0 = y + nd-n4, *y1 = y0, *y2 = d + nd, *y3 = d;

    while (y0 > y) {
        *(--y0) = *(--x0) - imdct_mulw(*(x  ), *(w1++), k);
        *(y1++) = *(x1++) + imdct_mulw(*(x++), *(--w0), k);

        *(--y0) = *(--x0) - imdct_mulw(*(x  ), *(w1++), k);
        *(y1++) = *(x1++) + imdct_mulw(*(x++), *(--w0), k);
    }

    while (y1 < y + nd) {
        *(y1++) = *(x1++) + imdct_mulw(*(x++), *(--w0), k);
        *(y1++) = *(x1++) + imdct_mulw(*(x++), *(--w0), k);
    }

    while (y1 < y + 2*n4) {
        *(y1++) = imdct_mulw(*(x  ), *(--w0), k);
        *(--y2) = imdct_mulw(*(x++), *(w2++), k);

        *(y1++) = imdct_mulw(*(x  ), *(--w0), k);
        *(--y2) = imdct_mulw(*(x++), *(w2++), k);
    }

    while (y2 > y3) {
        *(y3++) = imdct_mulw(*(x  ), *(--w0), k);
        *(--y2) = imdct_mulw(*(x++), *(w2++), k);

        *(y3++) = imdct_mulw(*(x  ), *(--w0), k);
        *(--y2) = imdct_mulw(*(x++), *(w2++), k);
    }
}

int lc3_mdct_fx_ready(enum lc3_dt dt, enum lc3_srate sr)
{
    struct fx_tab *t = get_tab(dt, sr);
    if (!t)
        return -1;
    if (t->iwin)
        return 0;

    const float *win = lc3_mdct_win[dt][sr];
    int32_t *iwin = malloc((t->ns + t->nd) * sizeof(int32_t));
    if (!iwin)
        return -1;
    for (int i = 0; i < t->ns + t->nd; i++)
        iwin[i] = (int32_t)lrint(win[i] * 1073741824.0);
    t->iwin = iwin;
    return 0;
}

void lc3_mdct_inverse_fx(enum lc3_dt dt, enum lc3_srate sr,
    const int32_t *x, int e, int32_t *d, int32_t *y)
{
    const struct fx_tab *t = tabs[dt][sr];

#if LC3_S3_VECTOR
    cx_t buffer[LC3_MAX_NS / 2] __attribute__((aligned(16)));
#else
    cx_t buffer[LC3_MAX_NS / 2];
#endif
    cx_t *z = (cx_t *)y;
    int ns = t->ns;

#if LC3_S3_VECTOR
    int s = -(e + 12);
    if (t->loc && s > 0) {
        int32_t *b = (int32_t *)buffer;
        lc3_s3_imdct_pre_fft(x, t->rot, t->n4, b);
        fft_s3(t, b, y);
        lc3_s3_imdct_post_fft(y, t->rot, t->n4, b);
        lc3_s3_imdct_window(b, t->iwin, s > 31 ? 31 : s, d, y, t->n4, t->nd);
        return;
    }
#endif

    imdct_pre_fft(t, x, z);
    z = fft(t, z, ns/2, z, buffer);
    imdct_post_fft(t, z, (int32_t *)buffer);

    int k = e + 12;
    imdct_window(t, (int32_t *)buffer, k < -31 ? -31 : k > 31 ? 31 : k, d, y);
}
