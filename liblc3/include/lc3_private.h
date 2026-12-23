/* Modified by cataphract, 2026: decoder state of the fast decoder (lc3_fast_decode); LC3_REFERENCE_PATHS, LC3_ENCODER, LC3_DECODER, LC3_ENCODER_LTPF; encoder state of the fast encoder (integer LTPF analysis), compact encoder state. */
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

#ifndef __LC3_PRIVATE_H
#define __LC3_PRIVATE_H

#include <stdint.h>
#include <stdbool.h>

/* The state of the encoder leaves out what only the reference float encoder uses (LTPF analysis, time and spectrum
 * buffers) when the build says it has no reference paths: LC3_REFERENCE_PATHS defined as 0. A header seen without
 * the definition (a build that does not pass it to every file that includes lc3.h) keeps the full state, so the
 * size it gives, as the LC3_ENCODER_MEM_T macros do, is never smaller than the library's. The library and the code
 * that sizes memory with these macros must be compiled with the same LC3_REFERENCE_PATHS and LC3_ENCODER_LTPF (the
 * ESP-IDF component exports both to the components that require it). */
#ifdef LC3_REFERENCE_PATHS
#define LC3_STATE_COMPACT (!(LC3_REFERENCE_PATHS))
#else
#define LC3_STATE_COMPACT 0
#endif

/* 0 (default): only the fast integer encoder (lc3_fast_encode 1) and decoder (lc3_fast_decode 1) are compiled in;
 * lc3_setup_encoder() and lc3_setup_decoder() return NULL for any configuration they do not serve. 1: the reference
 * float encoder and decoder are compiled in as well (tests). See include/lc3_fast.h. */
#ifndef LC3_REFERENCE_PATHS
#define LC3_REFERENCE_PATHS 0
#endif

/* 1 (default): the encoder, resp. the decoder, is compiled in. 0: its API functions (lc3_*encoder*, lc3_encode,
 * lc3_*decoder*, lc3_decode) are not defined, and the code and tables only it uses leave the image when the linker
 * discards unused sections. */
#ifndef LC3_ENCODER
#define LC3_ENCODER 1
#endif
#ifndef LC3_DECODER
#define LC3_DECODER 1
#endif

/* 1 (default): the fast encoder analyses the pitch for the long term postfilter (LTPF) of the decoder. 0: its frames
 * never signal a pitch, and its state is smaller. The reference encoder and the decoders do not depend on it. */
#ifndef LC3_ENCODER_LTPF
#define LC3_ENCODER_LTPF 1
#endif


/**
 * Characteristics
 *
 * - The number of samples within a frame
 *
 * - The number of MDCT delayed samples, sum of half a frame and
 *   an ovelap of future by 1.25 ms (2.5ms, 5ms and 10ms frame durations)
 *   or 2 ms (7.5ms frame duration).
 *
 * - For decoding, keep 18 ms of history, aligned on a frame
 *
 * - For encoding, keep 1.25 ms of temporal previous samples
 */

#define LC3_NS(dt_us, sr_hz) \
    ( (dt_us) * (sr_hz) / 1000 / 1000 )

#define LC3_ND(dt_us, sr_hz) \
    ( LC3_NS(dt_us, sr_hz) / 2 + \
      LC3_NS((dt_us) == 7500 ? 2000 : 1250, sr_hz) )

#define LC3_NH(dt_us, sr_hz) \
    ( (sr_hz) > 48000 ? 0 : ( LC3_NS(18000, sr_hz) + \
      LC3_NS(dt_us, sr_hz) - (LC3_NS(18000, sr_hz) % LC3_NS(dt_us, sr_hz)) ) )

#define LC3_NT(sr_hz) \
    ( LC3_NS(1250, sr_hz) )


/**
 * Frame duration
 */

enum lc3_dt {
    LC3_DT_2M5 = 0,
    LC3_DT_5M  = 1,
    LC3_DT_7M5 = 2,
    LC3_DT_10M = 3,

    LC3_NUM_DT
};


/**
 * Sampling frequency and high-resolution mode
 */

enum lc3_srate {
    LC3_SRATE_8K,
    LC3_SRATE_16K,
    LC3_SRATE_24K,
    LC3_SRATE_32K,
    LC3_SRATE_48K,
    LC3_SRATE_48K_HR,
    LC3_SRATE_96K_HR,

    LC3_NUM_SRATE
};


/**
 * Encoder state and memory
 */

typedef struct lc3_attdet_analysis {
    int32_t en1, an1;
    int p_att;
} lc3_attdet_analysis_t;

struct lc3_ltpf_hp50_state {
    int64_t s1, s2;
};

typedef struct lc3_ltpf_analysis {
    bool active;
    int pitch;
    float nc[2];

    struct lc3_ltpf_hp50_state hp50;
    int16_t x_12k8[384];
    int16_t x_6k4[178];
    int tc;
} lc3_ltpf_analysis_t;

/* The same for the fast encoder: the 12.8 KHz samples before the next frame, normalized correlations in Q15 */
typedef struct lc3_ltpf_analysis_fx {
    struct lc3_ltpf_hp50_state hp50;
    int16_t x_12k8[276];
    int16_t nc[2];
    int16_t pitch;
    int8_t tc;
    bool active, idle;
} lc3_ltpf_analysis_fx_t;

/* nbits_off_fx is the smoothed offset of the fast encoder, in Q24. It shares the memory of nbits_off only when there is
 * no reference encoder to switch to between two frames. */
typedef struct lc3_spec_analysis {
#if LC3_STATE_COMPACT
    union { float nbits_off; int32_t nbits_off_fx; };
#else
    float nbits_off;
    int32_t nbits_off_fx;
#endif
    int nbits_spare;
} lc3_spec_analysis_t;

struct lc3_encoder {
    enum lc3_dt dt;
    enum lc3_srate sr, sr_pcm;

    lc3_attdet_analysis_t attdet;
#if !LC3_STATE_COMPACT
    lc3_ltpf_analysis_t ltpf;
#endif
#if LC3_ENCODER_LTPF
    lc3_ltpf_analysis_fx_t ltpf_fx;
#endif
    lc3_spec_analysis_t spec;

    int xt_off, xs_off, xd_off;

    float x[1];
};

/* Compact state (fast encoder only): the last LC3_ENCODER_HIST samples of the previous frame (int16; the attack
 * detector needs 6, the LTPF analysis LC3_NT) and the delay line of the MDCT (LC3_ND int16); the frame samples, the spectrum and the quantized spectrum live in scratch
 * buffers shared by all encoders */
#if LC3_STATE_COMPACT && !LC3_ENCODER_LTPF
#define LC3_ENCODER_HIST(sr_hz)  6
#else
#define LC3_ENCODER_HIST(sr_hz)  LC3_NT(sr_hz)
#endif

#if LC3_STATE_COMPACT
#define LC3_ENCODER_BUFFER_COUNT(dt_us, sr_hz) \
    ( LC3_ENCODER_HIST(sr_hz) / 2 + ( LC3_ND(dt_us, sr_hz) + 1 ) / 2 )
#else
#define LC3_ENCODER_BUFFER_COUNT(dt_us, sr_hz) \
    ( ( LC3_NS(dt_us, sr_hz) + LC3_NT(sr_hz) ) / 2 + \
        LC3_NS(dt_us, sr_hz) + LC3_ND(dt_us, sr_hz) )
#endif

#define LC3_ENCODER_MEM_T(dt_us, sr_hz) \
    struct { \
        struct lc3_encoder __e; \
        float __x[LC3_ENCODER_BUFFER_COUNT(dt_us, sr_hz)-1]; \
    }


/**
 * Decoder state and memory
 */

typedef struct lc3_ltpf_synthesis {
    bool active;
    int pitch;
    float c[2*12], x[12];
} lc3_ltpf_synthesis_t;

typedef struct lc3_plc_state {
    uint16_t seed;
    int count;
    float alpha;
} lc3_plc_state_t;

struct lc3_decoder {
    enum lc3_dt dt;
    enum lc3_srate sr, sr_pcm;

    lc3_ltpf_synthesis_t ltpf;
    lc3_plc_state_t plc;

    int xh_off, xs_off, xd_off, xg_off;

    /* fast decoder (lc3_fast_decode, fixed at setup): the buffers below hold int32, the samples in Q10 and the
     * spectrum kept for PLC as int32 times 2^fast_e; fast_alpha is the PLC attenuation in Q30 */
    bool fast;
    int fast_e;
    int32_t fast_alpha;

    float x[1];
};

#define LC3_DECODER_BUFFER_COUNT(dt_us, sr_hz) \
    ( LC3_NH(dt_us, sr_hz) + LC3_NS(dt_us, sr_hz) + \
      LC3_ND(dt_us, sr_hz) + LC3_NS(dt_us, sr_hz)   )

#define LC3_DECODER_MEM_T(dt_us, sr_hz) \
    struct { \
        struct lc3_decoder __d; \
        float __x[LC3_DECODER_BUFFER_COUNT(dt_us, sr_hz)-1]; \
    }


/**
 * Change the visibility of interface functions
 */

#ifdef _WIN32
#define LC3_EXPORT __declspec(dllexport)
#else
#define LC3_EXPORT __attribute__((visibility ("default")))
#endif


#endif /* __LC3_PRIVATE_H */
