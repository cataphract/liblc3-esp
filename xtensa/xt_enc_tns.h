/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* TNS analysis of the fast encoder, called from tns.c. The results are those of its C code.
 *
 * Where a kernel says that it reads past the end, the data is not used, but it must be memory of the codec. */
#ifndef LC3_XT_ENC_TNS_H
#define LC3_XT_ENC_TNS_H

#include <stdint.h>

/**
 * The n <= 76 values of x (at least 4), rounded to 12 bits and the sign, and their autocorrelation at the lags 0 to 8
 * return          A value with the highest bit of the largest magnitude
 */
uint32_t lc3_xt_tns_autocorr(const int32_t *x, int n, int32_t c[9]);

/* reflection_fx() */
int32_t lc3_xt_reflection(int32_t r[9], int32_t rc[8]);

/* forward_filtering_fx(), on the first m coefficients rc in Q31, the others being null */
void lc3_xt_tns_forward_filtering(int32_t *x, int n, const int32_t rc[8], int m, int32_t s[8], int sh);

#endif
