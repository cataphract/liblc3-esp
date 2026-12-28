/* Modified by cataphract, 2026: declarations of the integer LTPF synthesis for the fast decoder and analysis for the fast encoder. */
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

#ifndef __LC3_LTPF_H
#define __LC3_LTPF_H

#include "common.h"
#include "bits.h"


/**
 * LTPF data
 */

typedef struct lc3_ltpf_data {
    bool active;
    int pitch_index;
} lc3_ltpf_data_t;


/* ----------------------------------------------------------------------------
 *  Encoding
 * -------------------------------------------------------------------------- */

/**
 * LTPF analysis
 * dt, sr          Duration and samplerate of the frame
 * ltpf            Context of analysis
 * allowed         True when activation of LTPF is allowed
 * x               [-d..-1] Previous, [0..ns-1] Current samples
 * data            Return bitstream data
 * return          True when pitch present, False otherwise
 *
 * The `x` vector is aligned on 32 bits
 * The number of previous samples `d` accessed on `x` is :
 *   d: { 10, 20, 30, 40, 60 } - 1 for samplerates from 8KHz to 48KHz
 */
bool lc3_ltpf_analyse(enum lc3_dt dt, enum lc3_srate sr,
    lc3_ltpf_analysis_t *ltpf, const int16_t *x, lc3_ltpf_data_t *data);

/**
 * LTPF analysis of the fast encoder, in integers, for 7.5 and 10 ms frames
 * work            Working buffer of LC3_LTPF_ANALYSE_FX_WORK samples
 *
 * The decisions are those of lc3_ltpf_analyse(), except for values within
 * rounding of a threshold or of one another.
 */
/* values of `work`: 8 zeros and the 404 values of the 12.8 KHz signal; 512 for the resampling on the vector kernels, in
 * the place of the 4 + 192 + 2*128 of the later steps; alignment and reads past the end */
#define LC3_LTPF_ANALYSE_FX_WORK  ( 8 + 404 + 512 + 36 )

bool lc3_ltpf_analyse_fx(enum lc3_dt dt, enum lc3_srate sr,
    lc3_ltpf_analysis_fx_t *ltpf, const int16_t *x, lc3_ltpf_data_t *data, int16_t *work);

/**
 * True when the decoder filters frames of `nbytes` with a null gain: the
 * analysis has no effect
 */
bool lc3_ltpf_null_gain(enum lc3_dt dt, enum lc3_srate sr, int nbytes);

/**
 * LTPF disable
 * data            LTPF data, disabled activation on return
 */
void lc3_ltpf_disable(lc3_ltpf_data_t *data);

/**
 * Return number of bits coding the bitstream data
 * pitch           True when pitch present, False otherwise
 * return          Bit consumption, including the pitch present flag
 */
int lc3_ltpf_get_nbits(bool pitch);

/**
 * Put bitstream data
 * bits            Bitstream context
 * data            LTPF data
 */
void lc3_ltpf_put_data(lc3_bits_t *bits, const lc3_ltpf_data_t *data);


/* ----------------------------------------------------------------------------
 *  Decoding
 * -------------------------------------------------------------------------- */
/**
 * Get bitstream data
 * bits            Bitstream context
 * data            Return bitstream data
 */
void lc3_ltpf_get_data(lc3_bits_t *bits, lc3_ltpf_data_t *data);

/**
 * LTPF synthesis
 * dt, sr          Duration and samplerate of the frame
 * nbytes          Size in bytes of the frame
 * ltpf            Context of synthesis
 * data            Bitstream data, NULL when pitch not present
 * xr              Base address of ring buffer of decoded samples
 * x               Samples to proceed in the ring buffer, filtered as output
 *
 * The size of the ring buffer is `nh + ns`.
 * The filtering needs an history of at least 18 ms.
 */
void lc3_ltpf_synthesize(enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    lc3_ltpf_synthesis_t *ltpf, const lc3_ltpf_data_t *data,
    const float *xr, float *x);


/**
 * The same on int32 samples in Q10 (fast decoder)
 */
void lc3_ltpf_synthesize_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    lc3_ltpf_synthesis_t *ltpf, const lc3_ltpf_data_t *data,
    const int32_t *xr, int32_t *x);


#endif /* __LC3_LTPF_H */
