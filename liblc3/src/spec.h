/* Modified by cataphract, 2026: declarations of the integer spectrum path of the fast encoder and of the integer spectrum decoding. */
/******************************************************************************
 *
 *  Copyright 2022 Google LLC
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at:
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 ******************************************************************************/

#ifndef __LC3_SPEC_H
#define __LC3_SPEC_H

#include "common.h"
#include "tables.h"
#include "bwdet.h"
#include "ltpf.h"
#include "tns.h"
#include "sns.h"


/**
 * Spectral quantization side data
 */
typedef struct lc3_spec_side {
    int g_idx, nq;
    bool lsb_mode;
    int nf;     /* noise factor, set by lc3_spec_analyze_fx() only */
} lc3_spec_side_t;


/* ----------------------------------------------------------------------------
 *  Encoding
 * -------------------------------------------------------------------------- */

/**
 * Spectrum analysis
 * dt, sr, nbytes  Duration, samplerate and size of the frame
 * pitch, tns      Pitch present indication and TNS bistream data
 * spec            Context of analysis
 * x               Spectral coefficients, scaled as output
 * side            Return quantization data
 */
void lc3_spec_analyze(
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    bool pitch, const lc3_tns_data_t *tns, lc3_spec_analysis_t *spec,
    float *x, lc3_spec_side_t *side);

/* Integer spectrum path of the fast encoder: x = spectrum in Q(4+h), q = quantized values in Q4 (480 entries).
 * The vector kernels clear x past its lc3_ne() values up to a multiple of 16.
 * lc3_spec_analyze_fx_ready() builds its gain tables (also built at the first analysis otherwise). */
void lc3_spec_analyze_fx_ready(void);
void lc3_spec_analyze_fx(
    enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw, int nbytes,
    bool pitch, const lc3_tns_data_t *tns, lc3_spec_analysis_t *spec,
    int32_t *x, int h, int32_t *q, lc3_spec_side_t *side);
void lc3_spec_encode_fx(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, int nbytes, const lc3_spec_side_t *side, int32_t *q);

/**
 * Put spectral quantization side data
 * bits            Bitstream context
 * dt, sr          Duration and samplerate of the frame
 * side            Spectral quantization side data
 */
void lc3_spec_put_side(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, const lc3_spec_side_t *side);

/**
 * Encode spectral coefficients
 * bits            Bitstream context
 * dt, sr, bw      Duration, samplerate, bandwidth
 * nbytes          and size of the frame
 * side, x         Quantization data, and scaled coefficients
 */
void lc3_spec_encode(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw,
    int nbytes, const lc3_spec_side_t *side, float *x);


/* ----------------------------------------------------------------------------
 *  Decoding
 * -------------------------------------------------------------------------- */

/**
 * Get spectral quantization side data
 * bits            Bitstream context
 * dt, sr          Duration and samplerate of the frame
 * side            Return quantization side data
 * return          0: Ok  -1: Invalid bandwidth indication
 */
int lc3_spec_get_side(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, lc3_spec_side_t *side);

/**
 * Decode spectral coefficients
 * bits            Bitstream context
 * dt, sr, bw      Duration, samplerate, bandwidth
 * nbytes          and size of the frame
 * side            Quantization side data
 * x               Spectral coefficients
 * return          0: Ok  -1: Invalid bitstream data
 */
int lc3_spec_decode(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw,
    int nbytes, const lc3_spec_side_t *side, float *x);


/**
 * Decode spectral coefficients on int32 (fast decoder): the values in Q4 of
 * the quantized spectrum, before the global gain (see spec.c)
 */
int lc3_spec_decode_fx(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw,
    int nbytes, const lc3_spec_side_t *side, int32_t *x);

/**
 * Global gain of the frame in log2, Q19
 */
int32_t lc3_spec_gain_log2_fx(enum lc3_srate sr, int nbytes, int g_idx);


#endif /* __LC3_SPEC_H */
