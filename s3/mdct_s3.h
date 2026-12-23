/* Copyright 2026 cataphract. Licensed under the Apache License, Version 2.0. */
/* Kernels of the integer MDCT for the ESP32-S3 (mdct_s3.S), called by liblc3/src/mdct_fx.c. The FFT data are blocks of
 * four complex numbers, four real parts and then four imaginary parts, aligned to 16 bytes. */
#ifndef MDCT_S3_H
#define MDCT_S3_H

#include <stdint.h>

void lc3_s3_fft5(int32_t *x, int n);
void lc3_s3_fft_bf3(int32_t *x, const uint16_t *loc, const int32_t *tw, int n3, int n);
void lc3_s3_fft_bf4(int32_t *x, const uint16_t *loc, const int32_t *tw, int step, int a, int m);
void lc3_s3_fft_bf4_2(int32_t *x, const uint16_t *loc, const int32_t *tw, int step, int a);
void lc3_s3_fft_bf4_last(const int32_t *x, const uint16_t *loc, const int32_t *tw, int a, int32_t *y);
void lc3_s3_fft_bf2_last(const int32_t *x, const uint16_t *loc, const int32_t *tw, int a, int32_t *y);

void lc3_s3_copy2(const int16_t *x, int16_t *y, int n8);
void lc3_s3_reverse(const int16_t *x, int stride, int16_t *y, int n8);
void lc3_s3_mdct_win2(const int16_t *a, const int16_t *b, const int16_t *w, int32_t *y, int inc, int n8, int32_t *mm);
void lc3_s3_mdct_win1(const int16_t *a, const int16_t *w, int32_t *y, int inc, int n8, int32_t *mm);
void lc3_s3_mdct_pre_fft(int32_t *x, const int32_t *rot, int n, int sh);
void lc3_s3_mdct_post_fft(int32_t *y, const int32_t *rot, int n, int sh);

void lc3_s3_imdct_pre_fft(const int32_t *x, const int32_t *rot, int n, int32_t *y);
void lc3_s3_imdct_post_fft(const int32_t *x, const int32_t *rot, int n, int32_t *y);
void lc3_s3_imdct_window(const int32_t *x, const int32_t *win, int s, int32_t *d, int32_t *y, int n, int nd);

#endif /* MDCT_S3_H */
