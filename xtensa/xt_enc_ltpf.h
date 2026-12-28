/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Kernels of the LTPF analysis of the fast encoder, called from ltpf.c.
 *
 * Where a kernel says that it reads past the end, the data is not used, but it must be memory of the codec. */
#ifndef LC3_XT_ENC_LTPF_H
#define LC3_XT_ENC_LTPF_H

#include <stdint.h>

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

#endif
