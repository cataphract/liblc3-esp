/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Fast encoder on Xtensa vector instructions: gain search, quantization and coding of the spectrum. The results are those of the C
 * functions of liblc3/src/spec.c named below, bit for bit. */
#ifndef LC3_XT_ENC_SPEC_H
#define LC3_XT_ENC_SPEC_H

#include <stdbool.h>
#include <stdint.h>
#include "bits.h"

/* The first loop of estimate_gain_fx(): the levels e of the ne / 4 blocks, the sum of e >> 4 and the largest |x|. x is aligned to
 * 16 bytes and has room for ne rounded up to 16 values (those past ne are set to 0), as e for a multiple of 4 plus 4. */
uint32_t lc3_xt_block_levels(int32_t *x, int ne, int h, int32_t *e, int32_t *e_sum);

/* The bit estimate of estimate_gain_fx() at the gain gn (Q16), over the blocks up to s->j: s->j becomes the last one that
 * counts, s->slope the count of blocks at slope 1 plus twice that of those at slope 2. An estimate above 2^29 is not exact
 * (but above 2^29). */
struct lc3_xt_level_sum { int j, slope; };
int32_t lc3_xt_level_sum(const int32_t *e, struct lc3_xt_level_sum *s, int32_t gn);

/* The two loops of estimate_noise_fx(): the sum of |x[c]| over first <= c < bw_stop with |x[c-w]| .. |x[c+w]| below the
 * value that is quantized to 10, those from end on not looked at. Returns the count of such c, or -1 when the sum is too
 * large for this code. */
int lc3_xt_noise(const int32_t *x, uint32_t gm, int gs, int first, int w, int end, int bw_stop, uint64_t *sum);

/* quantize_nbits_fx(): x in Q(4+h) with |x| < 2^31 - 1, gm and gs from the gain tables (gs without h), ne a multiple of 4.
 * Values below 10 in magnitude are stored in q as 0 (their pair is 0) or as they are: the coding of the spectrum treats all of them
 * alike. q is written up to the last pair that is not 0 only. */
int lc3_xt_quantize_nbits(const int32_t *x, int32_t *q, int ne, uint32_t gm, int gs, bool high_rate, bool lsb_mode,
    int nbits_budget, int *n, bool *p_lsb_mode);

/* put_quantized_fx() */
void lc3_xt_put_quantized(lc3_bits_t *bits, const int32_t *q, int ne, int nq, bool high_rate, bool lsb_mode);

#endif
