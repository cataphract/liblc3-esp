/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Kernels that the TNS (tns.c) and the LTPF analysis (ltpf.c) of the fast encoder share.
 *
 * Where a kernel says that it reads past the end, the data is not used, but it must be memory of the codec. */
#ifndef LC3_XT_ENC_DOT_H
#define LC3_XT_ENC_DOT_H

#include <stdint.h>

/**
 * y[k] = sum( a[i] * b[i + k * step/2] ), i = [0..32*n32-1], k = [0..nc-1], modulo 2^32. a is aligned on 16 bytes.
 * step is in bytes. Reads up to 32 bytes past the end of a, 48 of b
 */
void lc3_xt_correlate(const int16_t *a, const int16_t *b, int n32, int32_t *y, int nc, int step);

/**
 * A value with the highest bit set in the n values x[i] ^ (x[i] >> 31), 0 when they are all null. n >= 8 for 16 bits,
 * 4 for 32 bits. Reads up to 32 bytes past the end
 */
uint32_t lc3_xt_magnitude_s16(const int16_t *x, int n);
uint32_t lc3_xt_magnitude_s32(const int32_t *x, int n);

#endif
