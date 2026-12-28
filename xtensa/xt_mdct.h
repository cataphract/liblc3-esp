/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Kernels of the integer MDCT for the Xtensa vector instructions (xt_mdct.S), called by xt_mdct_fx.h. The FFT data are
 * blocks of four complex numbers, four real parts and then four imaginary parts, aligned to 16 bytes. n of the rotations
 * and of the window is the count of complex points. Arguments: see the head of each function. */
#ifndef LC3_XT_MDCT_H
#define LC3_XT_MDCT_H

#include <stdint.h>

/* FFT stages. x: the data, in place; loc: offsets of the butterflies; tw: twiddles in Q31 */
void lc3_xt_fft5(int32_t *x, int n);
void lc3_xt_fft_bf3(int32_t *x, const uint16_t *loc, const int32_t *tw, int n3, int n);
void lc3_xt_fft_bf4(int32_t *x, const uint16_t *loc, const int32_t *tw, int step, int a, int m);
void lc3_xt_fft_bf4_2(int32_t *x, const uint16_t *loc, const int32_t *tw, int step, int a);

/* The last stage: y in natural order, real and imaginary parts interleaved */
void lc3_xt_fft_bf4_last(const int32_t *x, const uint16_t *loc, const int32_t *tw, int a, int32_t *y);
void lc3_xt_fft_bf2_last(const int32_t *x, const uint16_t *loc, const int32_t *tw, int a, int32_t *y);

/* Forward transform: copies of the input, window with the running extrema mm of its output, rotations. The copies read up
 * to 16 bytes past the end of x, the window as much past a, which need not be aligned; b, w and y are aligned to 16 */
void lc3_xt_copy2(const int16_t *x, int16_t *y, int n8);
void lc3_xt_reverse(const int16_t *x, int stride, int16_t *y, int n8);
void lc3_xt_mdct_win2(const int16_t *a, const int16_t *b, const int16_t *w, int32_t *y, int inc, int n8, int32_t *mm);
void lc3_xt_mdct_win1(const int16_t *a, const int16_t *w, int32_t *y, int inc, int n8, int32_t *mm);
void lc3_xt_mdct_pre_fft(int32_t *x, const int32_t *rot, int n, int sh);
void lc3_xt_mdct_post_fft(int32_t *y, const int32_t *rot, int n, int sh);

/* Inverse transform: rotations, window and overlap */
void lc3_xt_imdct_pre_fft(const int32_t *x, const int32_t *rot, int n, int32_t *y);
void lc3_xt_imdct_post_fft(const int32_t *x, const int32_t *rot, int n, int32_t *y);
void lc3_xt_imdct_window(const int32_t *x, const int32_t *win, int s, int32_t *d, int32_t *y, int n, int nd);

#endif
