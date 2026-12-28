/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* The integer MDCT on the kernels of xt_mdct.S: their tables, and the counterparts of the static functions fft(),
 * mdct_window() and mdct_pre_fft() of liblc3/src/mdct_fx.c. Part of that file, which includes it once. */
#ifndef LC3_XT_MDCT_FX_H
#define LC3_XT_MDCT_FX_H

#include "xt_mdct.h"

typedef int16_t __attribute__((may_alias)) i16a;

/* ---- tables ---- */

static void *malloc16(size_t size)   /* aligned to 16 bytes, never freed */
{
    void *p = malloc(size + 15);
    return p ? LC3_SIMD_ALIGN(p) : NULL;
}

/* Sets t->loc (NULL for the sizes that run in C): the offsets of the first input of the butterflies of the last stage, whose first entries
 * serve the stages before it: input i of a stage, of radix r, is n / r apart,
 * n the count of points that the stages before it left. False when out of memory */
static bool xt_loc(struct fx_tab *t)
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

/* The window in the order in which xt_mdct_window() reads it, Q14, padded with zeros to blocks of 8 */
static bool xt_win(struct fx_tab *t, const int16_t *win)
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


/* ---- FFT ---- */

/* fft() on the blocks x (overwritten), y in natural order */
static inline __attribute__((always_inline)) void xt_fft(const struct fx_tab *t, int32_t *x, int32_t *y)
{
    int n = t->n4 / 5, i2;

    lc3_xt_fft5(x, n);

    for (int i3 = 0; i3 < t->nb3; i3++)
        lc3_xt_fft_bf3(x, t->loc, t->bf3[i3], t->n3[i3], n /= 3);

    for (i2 = 0; i2 + 1 < t->nb2; i2 += 2) {
        const int32_t *tw = t->bf4[i2 / 2];
        int a = t->n2[i2], step = 3 * 2 * sizeof(int32_t) * t->bf4_step[i2 / 2];   /* three complex twiddles */
        n >>= 2;
        if (n == 1)
            lc3_xt_fft_bf4_last(x, t->loc, tw, a, y);
        else if (n == 2)
            lc3_xt_fft_bf4_2(x, t->loc, tw, step, a);
        else
            for (int i = 0; i < n; i += 4)
                lc3_xt_fft_bf4(x + 2*i, t->loc, tw, step, a, n);
    }

    if (i2 < t->nb2)
        lc3_xt_fft_bf2_last(x, t->loc, t->bf2[i2], t->n2[i2], y);
}


/* ---- window and rotation of the forward transform ---- */

/* mdct_window() for the kernels. The first n samples of the delay line are in reverse order; y is that of
 * mdct_window(), but for the reverse order of the words in each 16 bytes of its second half. y is aligned to 16 */
static inline __attribute__((always_inline)) int xt_mdct_window(
    const struct fx_tab *t, const int16_t *x, int stride, int16_t *d, int32_t *y)
{
    int n = t->n4, e = t->nd - n, n8 = (n + 7) & ~7, e8 = (e + 7) & ~7;
    const int16_t *w = t->win;
    int32_t mm[8] LC3_SIMD_ALIGNED = { 0, 0, 0, 0, -1, -1, -1, -1 };
    typedef struct { int32_t v[4]; } __attribute__((may_alias)) block_t;

    /* the samples before those of the delay line, in the second half of y */
    i16a *s = (i16a *)(y + 2*n - n8 / 2);
    int i = e;
    memcpy(s, d + n, e * sizeof(*s));
    if (stride == 2 && !(e & 3)) {
        lc3_xt_copy2(x, (int16_t *)s + e, (n - e) / 8);
        i += (n - e) & ~7;
    }
    for ( ; i < n; i++)
        s[i] = x[(i - e) * stride];
    x += (n - e) * stride;
    lc3_xt_mdct_win2(d, (const int16_t *)s, w, y, 16, n8 / 8, mm);
    w += 2 * n8;

    i = 0;
    if (stride <= 2) {
        for ( ; (uintptr_t)(d + i) & 15; i++)
            d[i] = x[(n - 1 - i) * stride];
        int nb = (n - i) / 8;
        lc3_xt_reverse(x + (n - i - 8*nb) * stride, stride, d + i, nb);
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
    lc3_xt_mdct_win2(d, (const int16_t *)s, w, y + 2*n - 4, -16, e8 / 8, mm);
    lc3_xt_mdct_win1(d + e8, w + 2 * e8, y + 2*n - 4 - e8, -16, (n8 - e8) / 8, mm);
    *(block_t *)(y + n - 4) = keep;

    uint32_t m = 1;
    for (i = 0; i < 4; i++)
        m |= (uint32_t)mm[i] | (uint32_t)~mm[4 + i];

    int sh = __builtin_clz(m) - 10;
    return sh > 0 ? sh : 0;
}

/* mdct_pre_fft() in place, from the order of xt_mdct_window() to the blocks of the FFT */
static inline __attribute__((always_inline)) void xt_mdct_pre_fft(const struct fx_tab *t, int32_t *x, int sh)
{
    int n = t->n4;

    if (n & 4) {   /* the kernel takes 8 points at a time from the ends: the 4 in the middle */
        int32_t *b = x + n - 4;
        int32_t o[8];
        for (int i = 0; i < 2; i++) {
            const int32_t *w = t->rot + n - 4 + 2*i, *v = t->rot + n + 2 - 2*i;
            int32_t xb = shl(b[2*i], sh), xa = shl(b[4 + 2*i], sh);
            o[i] = lc3_mulh(-xa, w[0]) + lc3_mulh(xb, w[1]);
            o[4 + i] = lc3_mulh(xb, w[0]) + lc3_mulh(xa, w[1]);
            xb = shl(b[2*i + 1], sh); xa = shl(b[4 + 2*i + 1], sh);
            o[3 - i] = lc3_mulh(-xa, v[1]) + lc3_mulh(xb, v[0]);
            o[7 - i] = -lc3_mulh(xb, v[1]) - lc3_mulh(xa, v[0]);
        }
        memcpy(b, o, sizeof(o));
    }
    lc3_xt_mdct_pre_fft(x, t->rot, n, sh);
}

#endif
