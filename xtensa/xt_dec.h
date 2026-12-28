/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Fast decoder on Xtensa vector instructions (CONFIG_LC3_XTENSA_SIMD): same results as the C code of liblc3/src, bit for
 * bit. Where a function says that it reads past the end, the data is not used, but it must be memory of the codec. */
#ifndef LC3_XT_DEC_H
#define LC3_XT_DEC_H

#include "bits.h"

/**
 * Get quantized spectrum, as get_quantized_dfx() of spec.c
 * high_rate       Table selection, from resolve_modes()
 * nq, ne          Count of coded and of all coefficients
 * return          0: Ok  -1: Invalid bitstream  1: Not decoded, `bits` is unchanged: use the C code
 */
int lc3_xt_get_quantized(lc3_bits_t *bits, bool high_rate, int nq, int ne,
    bool lsb_mode, int32_t *x, uint16_t *nf_seed);

/**
 * Noise filling, as the loops of fill_noise_dfx() of spec.c
 * x, i, nq, end   Spectrum; first coefficient tested, end of the tested ones, end of the band
 * w, s            Half width of the window, noise level
 */
void lc3_xt_fill_noise(int32_t *x, int i, int nq, int end, int w, int32_t s, unsigned seed);

/**
 * Gains and scaling for the inverse MDCT, as shape_fx() of lc3.c
 * nb, lim         Bands, none empty
 * x               Spectrum; the word past the end is read
 * return          Exponent of y
 */
int lc3_xt_shape(int nb, const int *lim,
    const int32_t *x, int s0, const int8_t *n, const int32_t *m, int32_t *y);

/**
 * Gains of the bands, as the last loop of lc3_sns_synthesize_fx() of sns.c
 */
void lc3_xt_sns_gains(const int32_t *scf, int nb, int32_t g_log2,
    const uint32_t *exp2_q30, int8_t *n, int32_t *m);

/**
 * TNS synthesis filter, as the loop over the coefficients of lc3_tns_synthesize_fx() of tns.c
 * x, n            Coefficients, n > 0
 * s, rc, m        State, reflection coefficients and order (1 to 8); s[-1] is read
 */
void lc3_xt_tns_filter(int32_t *x, int n, int32_t *s, const int32_t *rc, int m);

/**
 * Samples in Q10 to PCM, as store_s16_fx() of lc3.c; n is a multiple of 4. Reads up to 16 bytes past the end of x
 */
void lc3_xt_store_s16(const int32_t *x, int n, int16_t *pcm, int stride);

/**
 * LTPF synthesis filter of width w (4, 6, 8 or 12), as synthesize_fx_template() of ltpf.c; n is a multiple of 4.
 * Reads up to 16 bytes past the end of the lagged samples and of x
 */
void lc3_xt_ltpf_synthesize(const int32_t *xh, int nh, int lag,
    const int32_t *x0, int32_t *x, int n, const int32_t *c, int w, int fade);

#endif
