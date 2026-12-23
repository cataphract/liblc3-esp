/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Fast encoder on Xtensa vector instructions: band energies, band gains and SNS analysis. The results are those of the C functions of
 * liblc3/src/lc3.c and liblc3/src/sns.c named below, bit for bit. */
#ifndef LC3_XT_ENC_BANDS_H
#define LC3_XT_ENC_BANDS_H

#include <stdint.h>

/* energy_fx(): x aligned to 16 bytes, blocks = values / 4; ab is work space for as many values, aligned too. The four
 * words after x are read. */
uint32_t lc3_xt_energies(const int32_t *x, const int *lim, int nb, uint64_t *Eb, int32_t *ab, int blocks);

/* apply_band_gains(): x = (x << sx) (g << sg) / 2^33, rounded to nearest, ties up; both shifted factors fit in 32 bits.
 * x is aligned to 16 bytes and lim[nb] a multiple of 4; the four words after x are read. */
void lc3_xt_gains(int32_t *x, const int32_t *gq, const int *lim, int nb, int sx, int sg);

/* scale_factors_fx(): the smoothing of the 64 energies (e[-1] = e[0], e[64] = e[63]; values below 2^61), returns the OR
 * of the high words; */
uint32_t lc3_xt_sns_smooth(const uint64_t *e, uint64_t *s);
/* then the energy sum, on s >> shift with shift < 32, and the levels before the noise floor (-2^31 for a zero) */
struct lc3_xt_sns_levels { int shift; uint32_t ratio; int32_t tilt; const int32_t *log2; };
void lc3_xt_sns_levels(const uint64_t *s, int32_t *l, const struct lc3_xt_sns_levels *p, uint64_t *sum);

/* resolve_codebook_fx() with lim false */
int lc3_xt_sns_codebook(const int32_t *scf, const int32_t (*cb)[8]);

/* add_pulse_fx(), count = end - start; corr_energy: *corr, *energy */
void lc3_xt_sns_pulses(const int32_t *x, int *y, int n, int count, int32_t corr_energy[2]);

/* quantize_fx(), arrays aligned to 16 bytes: xm = |x| and xs = xm with the largest at 12 bits, returns the sum of xs; */
int lc3_xt_sns_magnitudes(const int32_t *x, int32_t *xm, int32_t *xs);
/* the products of the 4 pulse configurations with xm; */
void lc3_xt_sns_dots(const int (*c)[16], const int32_t *xm, int32_t dot[4]);
/* and the signs of x on the pulses */
void lc3_xt_sns_signs(int (*c)[16], const int32_t *x);

/* band_gains_fx(): the gains 2^(20 - scf), scf in Q19, exp2: exp2_q30 */
void lc3_xt_sns_exp2(const int32_t *scf, int32_t *gq, int nb, const uint32_t *exp2);

/* dct16_fx() with inv false and true, t: dct16_q32; x and y do not overlap */
void lc3_xt_dct16(const int32_t *x, int32_t *y, const int32_t *t);
void lc3_xt_idct16(const int32_t *x, int32_t *y, const int32_t *t);

#endif
