/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Kernel of the attack detector of the fast encoder, called from attdet.c.
 *
 * Where a kernel says that it reads past the end, the data is not used, but it must be memory of the codec. */
#ifndef LC3_XT_ENC_ATTDET_H
#define LC3_XT_ENC_ATTDET_H

#include <stdint.h>

/**
 * Sum of (y*y) >> 5, y = (3 x[i] - 4 x[i-1] + x[i-2]) >> 3, i = [0..8*n8-1], for |x| <= 24576. x and c are aligned on
 * 16 bytes, c is { 1, -4, 3, -1, 31 }
 */
int32_t lc3_xt_attdet_energy(const int16_t *x, int n8, const int16_t c[8]);

#endif
