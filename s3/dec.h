/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Fast decoder on the ESP32-S3 (CONFIG_LC3_S3_VECTOR): same results as the C code of liblc3/src, bit for bit */
#ifndef __LC3_S3_DEC_H
#define __LC3_S3_DEC_H

#include "bits.h"

/**
 * Get quantized spectrum, as get_quantized_dfx() of spec.c
 * high_rate       Table selection, from resolve_modes()
 * nq, ne          Count of coded and of all coefficients
 * return          0: Ok  -1: Invalid bitstream  1: Not decoded, `bits` is unchanged: use the C code
 */
int lc3_s3_get_quantized(lc3_bits_t *bits, bool high_rate, int nq, int ne,
    bool lsb_mode, int32_t *x, uint16_t *nf_seed);

/**
 * Noise filling, as the loops of fill_noise_dfx() of spec.c
 * x, i, nq, end   Spectrum; first coefficient tested, end of the tested ones, end of the band
 * w, s            Half width of the window, noise level
 */
void lc3_s3_fill_noise(int32_t *x, int i, int nq, int end, int w, int32_t s, unsigned seed);

/**
 * Gains and scaling for the inverse MDCT, as shape_fx() of lc3.c
 * nb, lim         Bands
 */
int lc3_s3_shape(int nb, const int *lim,
    const int32_t *x, int s0, const int8_t *n, const int32_t *m, int32_t *y);

/**
 * Gains of the bands, as the last loop of lc3_sns_synthesize_fx() of sns.c
 */
void lc3_s3_sns_gains(const int32_t *scf, int nb, int32_t g_log2,
    const uint32_t *exp2_q30, int8_t *n, int32_t *m);

/**
 * dct16_fx(x, y, true) of sns.c, t: its table dct16_q32
 */
void lc3_s3_idct16(const int32_t *x, int32_t *y, const int32_t *t);

/**
 * TNS synthesis filter, as the loop over the coefficients of lc3_tns_synthesize_fx() of tns.c
 * x, n            Coefficients, n > 0
 * s, rc, m        State, reflection coefficients and order (1 to 8); s[-1] is read
 */
void lc3_s3_tns_filter(int32_t *x, int n, int32_t *s, const int32_t *rc, int m);

/**
 * Samples in Q10 to PCM, as store_s16_fx() of lc3.c
 */
void lc3_s3_store_s16(const int32_t *x, int n, int16_t *pcm, int stride);

/**
 * LTPF synthesis filter of width w (4, 6, 8 or 12), as synthesize_fx_template() of ltpf.c; n is a multiple of 4
 */
void lc3_s3_ltpf_synthesize(const int32_t *xh, int nh, int lag,
    const int32_t *x0, int32_t *x, int n, const int32_t *c, int w, int fade);

#endif
