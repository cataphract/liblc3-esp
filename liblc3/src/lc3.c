/* Modified by cataphract, 2026: fast encoder (lc3_fast_encode) and fast decoder (lc3_fast_decode); LC3_REFERENCE_PATHS, LC3_ENCODER, LC3_DECODER, LC3_ENCODER_LTPF. */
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

#include <lc3.h>

#include "common.h"
#include "bits.h"

#include "attdet.h"
#include "bwdet.h"
#include "ltpf.h"
#include "mdct.h"
#include "energy.h"
#include "sns.h"
#include "tns.h"
#include "mdct_fx.h"
#include "spec.h"
#include "plc.h"
#if LC3_S3_VECTOR
#include "../../s3/enc_bands.h"
#include "dec.h"
#endif


int lc3_fast_encode = 1;
int lc3_fast_decode = 1;

/**
 * Frame side data
 */

struct side_data {
    enum lc3_bandwidth bw;
    bool pitch_present;
    lc3_ltpf_data_t ltpf;
    lc3_sns_data_t sns;
    lc3_tns_data_t tns;
    lc3_spec_side_t spec;
    bool fast;  /* the fast encoder produced this frame (quantized values in fast_q_scratch) */
};


/* ----------------------------------------------------------------------------
 *  General
 * -------------------------------------------------------------------------- */

/**
 * Resolve frame duration in us
 * us              Frame duration in us
 * hrmode          High-resolution mode indication
 * return          Frame duration identifier, or LC3_NUM_DT
 */
static enum lc3_dt resolve_dt(int us, bool hrmode)
{
    return LC3_PLUS && us ==  2500 ? LC3_DT_2M5 :
           LC3_PLUS && us ==  5000 ? LC3_DT_5M  :
           !hrmode  && us ==  7500 ? LC3_DT_7M5 :
                       us == 10000 ? LC3_DT_10M : LC3_NUM_DT;
}

/**
 * Resolve samplerate in Hz
 * hz              Samplerate in Hz
 * hrmode          High-resolution mode indication
 * return          Sample rate identifier, or LC3_NUM_SRATE
 */
static enum lc3_srate resolve_srate(int hz, bool hrmode)
{
    hrmode = LC3_PLUS_HR && hrmode;

    return !hrmode && hz ==  8000 ? LC3_SRATE_8K     :
           !hrmode && hz == 16000 ? LC3_SRATE_16K    :
           !hrmode && hz == 24000 ? LC3_SRATE_24K    :
           !hrmode && hz == 32000 ? LC3_SRATE_32K    :
           !hrmode && hz == 48000 ? LC3_SRATE_48K    :
            hrmode && hz == 48000 ? LC3_SRATE_48K_HR :
            hrmode && hz == 96000 ? LC3_SRATE_96K_HR : LC3_NUM_SRATE;
}

/**
 * Return the number of PCM samples in a frame
 */
LC3_EXPORT int lc3_hr_frame_samples(bool hrmode, int dt_us, int sr_hz)
{
    enum lc3_dt dt = resolve_dt(dt_us, hrmode);
    enum lc3_srate sr = resolve_srate(sr_hz, hrmode);

    if (dt >= LC3_NUM_DT || sr >= LC3_NUM_SRATE)
        return -1;

    return lc3_ns(dt, sr);
}

LC3_EXPORT int lc3_frame_samples(int dt_us, int sr_hz)
{
    return lc3_hr_frame_samples(false, dt_us, sr_hz);
}

/**
 * Return the size of frames or frame blocks, from bitrate
 */
LC3_EXPORT int lc3_hr_frame_block_bytes(
    bool hrmode, int dt_us, int sr_hz, int nchannels, int bitrate)
{
    enum lc3_dt dt = resolve_dt(dt_us, hrmode);
    enum lc3_srate sr = resolve_srate(sr_hz, hrmode);

    if (dt >= LC3_NUM_DT || sr >= LC3_NUM_SRATE
            || nchannels < 1 || nchannels > 8 || bitrate < 0)
        return -1;

    bitrate = LC3_CLIP(bitrate, 0, 8*LC3_HR_MAX_BITRATE);

    return LC3_CLIP((bitrate * (int)(1 + dt)) / 3200,
        nchannels * lc3_min_frame_bytes(dt, sr),
        nchannels * lc3_max_frame_bytes(dt, sr) );
}

LC3_EXPORT int lc3_frame_bock_bytes(int dt_us, int nchannels, int bitrate)
{
    return lc3_hr_frame_block_bytes(false, dt_us, 8000, nchannels, bitrate);
}

LC3_EXPORT int lc3_hr_frame_bytes(
    bool hrmode, int dt_us, int sr_hz, int bitrate)
{
    return lc3_hr_frame_block_bytes(hrmode, dt_us, sr_hz, 1, bitrate);
}

LC3_EXPORT int lc3_frame_bytes(int dt_us, int bitrate)
{
    return lc3_hr_frame_bytes(false, dt_us, 8000, bitrate);
}

/**
 * Resolve the bitrate, from the size of frames or frame blocks
 */
LC3_EXPORT int lc3_hr_resolve_bitrate(
    bool hrmode, int dt_us, int sr_hz, int nbytes)
{
    enum lc3_dt dt = resolve_dt(dt_us, hrmode);
    enum lc3_srate sr = resolve_srate(sr_hz, hrmode);

    if (dt >= LC3_NUM_DT || sr >= LC3_NUM_SRATE || nbytes < 0)
        return -1;

    return LC3_MIN(((int64_t)nbytes * 3200 + dt) / (1 + dt), INT_MAX);
}

LC3_EXPORT int lc3_resolve_bitrate(int dt_us, int nbytes)
{
    return lc3_hr_resolve_bitrate(false, dt_us, 8000, nbytes);
}

/**
 * Return algorithmic delay, as a number of samples
 */
LC3_EXPORT int lc3_hr_delay_samples(bool hrmode, int dt_us, int sr_hz)
{
    enum lc3_dt dt = resolve_dt(dt_us, hrmode);
    enum lc3_srate sr = resolve_srate(sr_hz, hrmode);

    if (dt >= LC3_NUM_DT || sr >= LC3_NUM_SRATE)
        return -1;

    return 2 * lc3_nd(dt, sr) - lc3_ns(dt, sr);
}

LC3_EXPORT int lc3_delay_samples(int dt_us, int sr_hz)
{
    return lc3_hr_delay_samples(false, dt_us, sr_hz);
}


#if LC3_ENCODER
/* ----------------------------------------------------------------------------
 *  Encoder
 * -------------------------------------------------------------------------- */

/* Scratch of the fast encoder, alive only within one lc3_encode() call and shared by all encoders: calls to
 * lc3_encode() must not run concurrently. fast_q_scratch holds the quantized spectrum (Q4) for the bitstream. With
 * the compact state it also holds the time samples of the frame, after the last ones of the previous frame, until the MDCT has consumed them (the quantized
 * spectrum is written later; 16-bit input is read where the caller has it instead), and fast_x_scratch the spectrum
 * (Q4) from the MDCT to the quantizer; otherwise the encoder holds the samples and the spectrum. The quantizer writes the first lc3_ne() <= LC3_MAX_NE values of q. */
#if LC3_STATE_COMPACT
static struct { int32_t x[480]; int32_t q[LC3_MAX_NE]; } fast_scratch;
#define fast_x_scratch fast_scratch.x
#define fast_q_scratch fast_scratch.q
_Static_assert(sizeof(fast_scratch.q) >= (60 + 480) * sizeof(int16_t), "time samples must fit in q");
#define fast_ltpf_work ((int16_t *)fast_scratch.x)
_Static_assert(sizeof(fast_scratch.x) >= LC3_LTPF_ANALYSE_FX_WORK * sizeof(int16_t), "LTPF analysis must fit in x");
#if LC3_S3_VECTOR
static __typeof__(fast_scratch) fast_scratch __attribute__((aligned(16)));   /* for the vector loads */
#endif
#else
#if LC3_S3_VECTOR
static int32_t fast_x_scratch[480] __attribute__((aligned(16)));   /* the spectrum: the encoder is not aligned */
#endif
static int32_t fast_q_scratch[480];
#if LC3_ENCODER_LTPF
static int16_t fast_ltpf_work[LC3_LTPF_ANALYSE_FX_WORK];
#endif
#endif

/**
 * Count of time samples of the previous frame the encoder keeps
 */
static int encoder_hist(enum lc3_srate sr_pcm)
{
#if LC3_STATE_COMPACT && !LC3_ENCODER_LTPF
    (void)sr_pcm;
    return LC3_ENCODER_HIST(0);
#else
    return lc3_nt(sr_pcm);
#endif
}

/**
 * Time samples of the frame, with room for lc3_nt() previous ones
 */
static int16_t *encoder_xt(struct lc3_encoder *encoder)
{
#if LC3_STATE_COMPACT
    return (int16_t *)fast_q_scratch + lc3_nt(encoder->sr_pcm);
#else
    return (int16_t *)encoder->x + encoder->xt_off;
#endif
}

/**
 * Input PCM Samples from signed 16 bits
 * encoder         Encoder state
 * pcm, stride     Input PCM samples, and count between two consecutives
 */
static void load_s16(
    struct lc3_encoder *encoder, const void *_pcm, int stride)
{
    const int16_t *pcm = _pcm;

    enum lc3_dt dt = encoder->dt;
    enum lc3_srate sr = encoder->sr_pcm;

    int16_t *xt = encoder_xt(encoder);
    float *xs = encoder->x + encoder->xs_off;
    int ns = lc3_ns(dt, sr);

    if (lc3_fast_encode) {  /* the integer MDCT reads the int16 copy only */
        for (int i = 0; i < ns; i++, pcm += stride)
            xt[i] = *pcm;
        return;
    }

    for (int i = 0; i < ns; i++, pcm += stride)
        xt[i] = *pcm, xs[i] = *pcm;
}

/**
 * Input PCM Samples from signed 24 bits
 * encoder         Encoder state
 * pcm, stride     Input PCM samples, and count between two consecutives
 */
static void load_s24(
    struct lc3_encoder *encoder, const void *_pcm, int stride)
{
    const int32_t *pcm = _pcm;

    enum lc3_dt dt = encoder->dt;
    enum lc3_srate sr = encoder->sr_pcm;

    int16_t *xt = encoder_xt(encoder);
    float *xs = encoder->x + encoder->xs_off;
    int ns = lc3_ns(dt, sr);

    if (lc3_fast_encode) {
        for (int i = 0; i < ns; i++, pcm += stride)
            xt[i] = *pcm >> 8;
        return;
    }

    for (int i = 0; i < ns; i++, pcm += stride) {
        xt[i] = *pcm >> 8;
        xs[i] = lc3_ldexpf(*pcm, -8);
    }
}

/**
 * Input PCM Samples from signed 24 bits packed
 * encoder         Encoder state
 * pcm, stride     Input PCM samples, and count between two consecutives
 */
static void load_s24_3le(
    struct lc3_encoder *encoder, const void *_pcm, int stride)
{
    const uint8_t *pcm = _pcm;

    enum lc3_dt dt = encoder->dt;
    enum lc3_srate sr = encoder->sr_pcm;

    int16_t *xt = encoder_xt(encoder);
    float *xs = encoder->x + encoder->xs_off;
    int ns = lc3_ns(dt, sr);

    if (lc3_fast_encode) {
        for (int i = 0; i < ns; i++, pcm += 3*stride)
            xt[i] = (int32_t)(((uint32_t)pcm[1] << 16) | ((uint32_t)pcm[2] << 24)) >> 16;
        return;
    }

    for (int i = 0; i < ns; i++, pcm += 3*stride) {
        int32_t in = ((uint32_t)pcm[0] <<  8) |
                     ((uint32_t)pcm[1] << 16) |
                     ((uint32_t)pcm[2] << 24)  ;

        xt[i] = in >> 16;
        xs[i] = lc3_ldexpf(in, -16);
    }
}

/**
 * Input PCM Samples from float 32 bits
 * encoder         Encoder state
 * pcm, stride     Input PCM samples, and count between two consecutives
 */
static void load_float(
    struct lc3_encoder *encoder, const void *_pcm, int stride)
{
    const float *pcm = _pcm;

    enum lc3_dt dt = encoder->dt;
    enum lc3_srate sr = encoder->sr_pcm;

    int16_t *xt = encoder_xt(encoder);
    float *xs = encoder->x + encoder->xs_off;
    int ns = lc3_ns(dt, sr);

    if (lc3_fast_encode) {
        for (int i = 0; i < ns; i++, pcm += stride)
            xt[i] = LC3_SAT16((int32_t)lc3_ldexpf(*pcm, 15));
        return;
    }

    for (int i = 0; i < ns; i++, pcm += stride) {
        xs[i] = lc3_ldexpf(*pcm, 15);
        xt[i] = LC3_SAT16((int32_t)xs[i]);
    }
}

/* ----------------------------------------------------------------------------
 *  Fast encoder (lc3_fast_encode 1): integers from the PCM to the bitstream
 *
 *  7.5 and 10 ms frames at 8 to 48 kHz, PCM rate equal to or above the coded
 *  rate (the MDCT runs at the PCM rate and keeps the coefficients of the coded
 *  band, as the reference does). The frames do not signal a pitch when the
 *  LTPF of the decoder has a null gain. The spectrum is int32 in Q4 (value
 *  x 16) from the integer MDCT to the bitstream.
 * -------------------------------------------------------------------------- */

typedef int32_t __attribute__((may_alias)) i32a_t;

/* SNS gains (Q20), shared by all encoders as the scratch above */
static int32_t fast_gq_scratch[LC3_MAX_BANDS];
static uint32_t fast_t_all;   /* bound of the spectrum magnitudes from energy_fx(), read by apply_band_gains() */

/**
 * Return true when the fast encoder serves the configuration of the encoder
 * (the setup also checks that the tables of the integer MDCT exist)
 */
static bool fast_served(const struct lc3_encoder *encoder)
{
    return (encoder->dt == LC3_DT_7M5 || encoder->dt == LC3_DT_10M) && !lc3_hr(encoder->sr_pcm);
}

/* Band energies of the Q4 spectrum, kept as integers: Eb[i] = sum(x^2) / n / 256 in Q16 (so float e = Eb / 65536). The
 * 8 bits below the unit of x^2 matter in near silence, where the mean over a band is below that unit.
 * Returns the OR over the spectrum of x ^ (x >> 31): |x| <= that value + 1 for every coefficient. */
static __attribute__((noinline)) uint32_t energy_fx(enum lc3_dt dt, enum lc3_srate sr, const i32a_t *x, uint64_t *Eb)
{
    int nb = lc3_num_bands[dt][sr];
    const int *lim = lc3_band_lim[dt][sr];
#if LC3_S3_VECTOR
    int32_t ab[LC3_MAX_NE] __attribute__((aligned(16)));
    return lc3_s3_energies((const int32_t *)x, lim, nb, Eb, ab, lim[nb] / 4);
#endif
    uint32_t t_all = 0;

    for (int iband = 0, i = lim[iband]; iband < nb; iband++) {
        int ie = lim[iband+1];
        int i0 = i;
        int n = ie - i;
        /* squares in 32 bits: the band is shifted right by sh until its largest value fits in 13 bits (n <= 64 squares
         * of 13 bits sum below 2^32); the mean is scaled back by 2^(2 sh). The first pass (no shift) also gathers
         * t, the OR of the ones' complement magnitudes, which bounds the largest magnitude from above to a power of
         * two and is sufficient when all values are below 8191 */
        uint32_t t = 0, s = 0;
        for ( ; i < ie; i++) {
            int32_t v = x[i];
            t |= (uint32_t)(v ^ (v >> 31));
            s += (uint32_t)v * (uint32_t)v;
        }
        t_all |= t;

        int sh = 0;
        if (t >= 8191) {
            /* the shift is the smallest one that brings every magnitude below 8192; t gives a lower bound, the
             * loop moves up when the magnitudes shifted by it reach 8192 (a negative power of two) */
            sh = t >> 13 ? 19 - __builtin_clz(t) : 0;
            for (;;) {
                uint32_t m = 0;
                s = 0;
                for (i = i0; i < ie; i++) {
                    int32_t v = x[i];
                    uint32_t a = (v < 0 ? -(uint32_t)v : (uint32_t)v) >> sh;
                    m |= a;
                    s += a * a;
                }
                if (!(m >> 13))
                    break;
                sh++;
            }
        }

        *Eb++ = s >> 24 ? (uint64_t)(s / (uint32_t)n) << (2 * sh + 8) : (uint64_t)((s << 8) / (uint32_t)n) << (2 * sh);
    }

    return t_all;
}

/* Multiplies the Q4 spectrum by the Q20 gain of each band; the coefficients above the last band (nsp > lim[nb]
 * at 48 kHz) are set to 0. The result is in Q(4+h), with the h returned: up to 16 more bits as long as the product of
 * the largest magnitude and gain stays below 2^19 (values above 2^15 cost time in estimate_gain_fx()). In near silence the coefficients far below the peak still decide the global
 * gain: without these bits they round to 0 and the gain comes out too low.
 * The product is rounded to nearest, ties up: (x g + 2^(19-h)) >> (20 - h). With x << sx, g << sg (both in 32 bits)
 * and sx + sg = 12 + h, it is the high word of the 64-bit product plus the top bit of its low word, the rounding bit.
 * |x| <= 2^bx (from energy_fx()) and g < 2^bg give bx + bg + h <= 47 (39 when h > 0), so such a pair of shifts exists; a larger product
 * (not reached by the integer MDCT of 16-bit samples) is formed in 64 bits with h = 0. */
static int apply_band_gains(enum lc3_dt dt, enum lc3_srate sr, const int32_t *gq, i32a_t *X)
{
    int nb = lc3_num_bands[dt][sr];
    const int *lim = lc3_band_lim[dt][sr];
    int i = 0;

    uint32_t g_all = 1;
    for (int ib = 0; ib < nb; ib++)
        g_all |= (uint32_t)gq[ib];

    int bx = 32 - __builtin_clz(fast_t_all | 1), bg = 32 - __builtin_clz(g_all);
    int h = LC3_CLIP(39 - bx - bg, 0, 16);
    int sx = LC3_MIN(31 - bx, 12 + h), sg = 12 + h - sx;
    bool wide = sx < 0 || sg > 31 - bg;

#if LC3_S3_VECTOR
    /* the product keeps one more bit, for the rounding */
    int sx1 = LC3_MIN(31 - bx, 13 + h), sg1 = 13 + h - sx1;
    if (sg1 <= 31 - bg) {
        lc3_s3_gains((int32_t *)X, gq, lim, nb, sx1, sg1);
        i = lim[nb];
        nb = 0;
    }
#endif

    for (int ib = 0; ib < nb; ib++) {
        int32_t g = gq[ib];
        int ie = lim[ib+1];

        if (!wide) {
            g <<= sg;
            for (i32a_t *x = X + i, *xe = X + ie; x < xe; x++) {
                int32_t u = (int32_t)((uint32_t)*x << sx);
                *x = (int32_t)(((int64_t)u * g) >> 32) + (int32_t)((uint32_t)u * (uint32_t)g >> 31);
            }
        } else
            for (i32a_t *x = X + i, *xe = X + ie; x < xe; x++)
                *x = (int32_t)((*x * (int64_t)g + (1 << 19)) >> 20);
        i = ie;
    }

    for (int nsp = lc3_ns(dt, sr); i < nsp; i++)
        X[i] = 0;

    return h;
}

/* lc3_bwdet_run() of bwdet.c for 7.5 and 10 ms frames, on the integer band energies (float e = Eb / 65536): the same
 * regions and thresholds, compared in integers. Stage 1: sum(e) >= T n becomes sum(Eb) >= 65536 T n. Stage 2:
 * e[i-l] > tc e[i] becomes Eb[i-l] 2^16 > tc_q16 Eb[i] on both values shifted right until the larger fits in 32 bits
 * (the compare is exact unless a value exceeds 2^32, then to 2^-32 relative). */
static enum lc3_bandwidth bwdet_fx(enum lc3_dt dt, enum lc3_srate sr, const uint64_t *Eb)
{
    struct region { int is : 8; int ie : 8; };

    static const struct region bws_table_7m5[][LC3_BANDWIDTH_SWB+1] = {
        [LC3_BANDWIDTH_WB] = { { 51, 63+1 } },
        [LC3_BANDWIDTH_SSWB] = { { 45, 55+1 }, { 58, 63+1 } },
        [LC3_BANDWIDTH_SWB] = { { 42, 51+1 }, { 53, 58+1 }, { 60, 63+1 } },
        [LC3_BANDWIDTH_FB] = { { 40, 48+1 }, { 51, 55+1 }, { 57, 60+1 }, { 61, 63+1 } },
    };
    static const struct region bws_table_10m[][LC3_BANDWIDTH_SWB+1] = {
        [LC3_BANDWIDTH_WB] = { { 53, 63+1 } },
        [LC3_BANDWIDTH_SSWB] = { { 47, 56+1 }, { 59, 63+1 } },
        [LC3_BANDWIDTH_SWB] = { { 44, 52+1 }, { 54, 59+1 }, { 60, 63+1 } },
        [LC3_BANDWIDTH_FB] = { { 41, 49+1 }, { 51, 55+1 }, { 57, 60+1 }, { 61, 63+1 } },
    };
    static const int l_table_7m5[LC3_BANDWIDTH_SWB+1] = { 4, 4, 3, 2 };
    static const int l_table_10m[LC3_BANDWIDTH_SWB+1] = { 4, 4, 3, 1 };
    static const uint32_t tc_q16[LC3_BANDWIDTH_SWB+1] = {   /* 10^(n/10) * 2^16, n = 15, 23, 20, 20 */
        2072430, 13076151, 6553600, 6553600 };

    enum lc3_bandwidth bw0 = LC3_BANDWIDTH_NB;
    enum lc3_bandwidth bwn = (enum lc3_bandwidth)sr;

    if (bwn <= bw0 || lc3_hr(sr))
        return bwn;

    const struct region *bwr = (dt == LC3_DT_7M5 ? bws_table_7m5 : bws_table_10m)[bwn];
    const int *l_table = dt == LC3_DT_7M5 ? l_table_7m5 : l_table_10m;

    for (enum lc3_bandwidth bw = bw0; bw < bwn; bw++) {
        int i = bwr[bw].is, ie = bwr[bw].ie;
        uint64_t se = 0;

        for ( ; i < ie; i++)
            se += Eb[i];

        if (se >= (uint64_t)(65536 * (10 << (bw == LC3_BANDWIDTH_NB)) * (bwr[bw].ie - bwr[bw].is)))
            bw0 = bw + 1;
    }

    int hold = bw0 >= bwn;

    if (!hold) {
        int i0 = bwr[bw0].is, l = l_table[bw0];
        uint32_t tc = tc_q16[bw0];

        for (int i = i0 - l + 1; !hold && i <= i0 + 1; i++) {
            uint64_t a = Eb[i-l], b = Eb[i], m = a > b ? a : b;
            int sh = (uint32_t)(m >> 32) ? 32 - __builtin_clz((uint32_t)(m >> 32)) : 0;
            hold = ((uint64_t)(uint32_t)(a >> sh) << 16) > (uint64_t)tc * (uint32_t)(b >> sh);
        }
    }

    return hold ? bw0 : bwn;
}

/* Resampling of the spectrum to a lower coded rate, as lc3_mdct_forward() does it: the first ns coefficients of the
 * transform at the PCM rate, scaled by sqrt(ns / ns_pcm) (Q31, rounded) */
static void rescale_fx(enum lc3_dt dt, enum lc3_srate sr_pcm, enum lc3_srate sr, i32a_t *X)
{
    static const int32_t scale_q31[LC3_SRATE_48K+1][LC3_SRATE_48K+1] = {
        [LC3_SRATE_16K] = { 1518500250 },
        [LC3_SRATE_24K] = { 1239850262, 1753413056 },
        [LC3_SRATE_32K] = { 1073741824, 1518500250, 1859775393 },
        [LC3_SRATE_48K] = {  876706528, 1239850262, 1518500250, 1753413056 },
    };

    int32_t g = scale_q31[sr_pcm][sr];

    /* (x g + 2^30) >> 31 as the high word of (2 x) g plus the top bit of its low word (bit 30 of x g, the rounding
     * bit). |x| < 2^30: the spectrum comes from 16-bit samples, |x| <= 32768 * 16 sqrt(2 / ns_pcm) (ns_pcm + nd) < 2^26 */
    for (i32a_t *x = X, *xe = X + lc3_ns(dt, sr); x < xe; x++) {
        int32_t u = (int32_t)((uint32_t)*x << 1);
        *x = (int32_t)(((int64_t)u * g) >> 32) + (int32_t)((uint32_t)u * (uint32_t)g >> 31);
    }
}

/* The near-Nyquist flag of lc3_energy_compute(), on the integer band energies */
static bool near_nyquist_fx(enum lc3_dt dt, enum lc3_srate sr, const uint64_t *Eb)
{
    int nb = lc3_num_bands[dt][sr], nl = nb - (dt == LC3_DT_7M5 ? 4 : 2);
    uint64_t lo = 0, hi = 0;

    for (int i = 0; i < nl; i++)
        lo += Eb[i];
    for (int i = nl; i < nb; i++)
        hi += Eb[i];

    return hi / 30 > lo;
}

/**
 * Spectral analysis of the fast encoder (the delay line `xd` holds int16
 * samples)
 * x, stride       Time samples of the frame, and count between two consecutives
 * return          0 on success, -1 when the integer MDCT has no tables
 */
static int analyze_fast(struct lc3_encoder *encoder,
    const int16_t *x, int stride, int nbytes, bool att, struct side_data *side)
{
    enum lc3_dt dt = encoder->dt;
    enum lc3_srate sr = encoder->sr;

#if LC3_STATE_COMPACT
    int16_t *xd = (int16_t *)(encoder->x + encoder_hist(encoder->sr_pcm) / 2);
    i32a_t *X = (i32a_t *)fast_x_scratch;
#else
    int16_t *xd = (int16_t *)(encoder->x + encoder->xd_off);
#if LC3_S3_VECTOR
    i32a_t *X = (i32a_t *)fast_x_scratch;
#else
    i32a_t *X = (i32a_t *)(encoder->x + encoder->xs_off);
#endif
#endif

    if (lc3_mdct_forward_fx_q4(dt, encoder->sr_pcm, x, stride, xd, (int32_t *)X) != 0)
        return -1;

    if (encoder->sr_pcm != sr)
        rescale_fx(dt, encoder->sr_pcm, sr, X);

    uint64_t Eb[LC3_MAX_BANDS];
    fast_t_all = energy_fx(dt, sr, X, Eb);

    side->bw = bwdet_fx(dt, sr, Eb);

    lc3_sns_analyze_fx(dt, sr, nbytes, Eb, att, &side->sns, fast_gq_scratch);
    int h = apply_band_gains(dt, sr, fast_gq_scratch, X);

    bool nn_flag = near_nyquist_fx(dt, sr, Eb);
    if (nn_flag)
        lc3_ltpf_disable(&side->ltpf);

    lc3_tns_analyze_fx(dt, side->bw, nn_flag, nbytes, &side->tns, (int32_t *)X);

    lc3_spec_analyze_fx(dt, sr, side->bw,
        nbytes, side->pitch_present, &side->tns,
        &encoder->spec, X, h, fast_q_scratch, &side->spec);

    side->fast = true;
    return 0;
}

#if LC3_ENCODER_LTPF
/**
 * LTPF analysis of the fast encoder, left out when it has no effect
 * hist            The lc3_nt() samples before the frame
 * x, stride       Time samples of the frame, and count between two consecutives
 * return          True when pitch present
 */
static bool analyze_ltpf_fast(struct lc3_encoder *encoder, const int16_t *hist,
    const int16_t *x, int stride, int nbytes, lc3_ltpf_data_t *data)
{
    enum lc3_dt dt = encoder->dt;
    enum lc3_srate sr_pcm = encoder->sr_pcm;
    struct lc3_ltpf_analysis_fx *ltpf = &encoder->ltpf_fx;

    *data = (lc3_ltpf_data_t){ 0 };
    if (lc3_ltpf_null_gain(dt, encoder->sr, nbytes)) {
        if (!ltpf->idle)
            *ltpf = (struct lc3_ltpf_analysis_fx){ .idle = true };
        return false;
    }
    ltpf->idle = false;

#if LC3_STATE_COMPACT
    int16_t *xt = encoder_xt(encoder);
    int ns = lc3_ns(dt, sr_pcm), nt = lc3_nt(sr_pcm);

    memcpy(xt - nt, hist, nt * sizeof(*xt));
    if (x != xt)
        for (int i = 0; i < ns; i++, x += stride)
            xt[i] = *x;
    x = xt;
#else
    (void)hist, (void)stride;
#endif

    return lc3_ltpf_analyse_fx(dt, sr_pcm, ltpf, x, data, fast_ltpf_work);
}
#endif /* LC3_ENCODER_LTPF */

/**
 * Frame Analysis
 * encoder         Encoder state
 * x, stride       Time samples of the frame, and count between two consecutives
 *                 (those in the encoder with stride 1, for the reference encoder)
 * nbytes          Size in bytes of the frame
 * side            Return frame data
 * return          0 on success, -1 when the fast encoder cannot run
 */
static int analyze(struct lc3_encoder *encoder,
    const int16_t *x, int stride, int nbytes, struct side_data *side)
{
    enum lc3_dt dt = encoder->dt;
    enum lc3_srate sr_pcm = encoder->sr_pcm;

    int ns = lc3_ns(dt, sr_pcm);
    int nt = encoder_hist(sr_pcm);

    /* --- Temporal --- */

    side->fast = false;
#if LC3_STATE_COMPACT
    int16_t *hist = (int16_t *)encoder->x;   /* the samples before the frame, kept in the encoder */
#else
    int16_t *xt = encoder_xt(encoder);
    int16_t *hist = xt - nt;
#endif
    bool att;

    if (lc3_fast_encode) {
        att = lc3_attdet_run_fx(dt, sr_pcm, nbytes, &encoder->attdet, hist + nt - 6, x, stride);
#if LC3_ENCODER_LTPF
        side->pitch_present = analyze_ltpf_fast(encoder, hist, x, stride, nbytes, &side->ltpf);
#else
        side->pitch_present = false;
        lc3_ltpf_disable(&side->ltpf);
#endif
    } else {
#if LC3_REFERENCE_PATHS
        att = lc3_attdet_run(dt, sr_pcm, nbytes, &encoder->attdet, xt);
        side->pitch_present =
            lc3_ltpf_analyse(dt, sr_pcm, &encoder->ltpf, xt, &side->ltpf);
#endif
    }

#if LC3_STATE_COMPACT
    for (int i = 0; i < nt; i++)
        hist[i] = x[(ns - nt + i) * stride];
#else
    /* nt and ns - nt are even, the int16 delay line is 4-byte aligned: move words */
    i32a_t *dst = (i32a_t *)(xt - nt), *src = (i32a_t *)(xt + (ns-nt));
    for (int i = 0; i < nt / 2; i++)
        dst[i] = src[i];
#endif

    /* --- Spectral --- */

    if (lc3_fast_encode)
        return analyze_fast(encoder, x, stride, nbytes, att, side);

#if LC3_REFERENCE_PATHS
    enum lc3_srate sr = encoder->sr;
    float *xs = encoder->x + encoder->xs_off;
    float *xd = encoder->x + encoder->xd_off;
    float *xf = xs;
    float e[LC3_MAX_BANDS];

    lc3_mdct_forward(dt, sr_pcm, sr, xs, xd, xf);

    bool nn_flag = lc3_energy_compute(dt, sr, xf, e);
    if (nn_flag)
        lc3_ltpf_disable(&side->ltpf);

    side->bw = lc3_bwdet_run(dt, sr, e);

    lc3_sns_analyze(dt, sr, nbytes, e, att, &side->sns, xf, xf);

    lc3_tns_analyze(dt, side->bw, nn_flag, nbytes, &side->tns, xf);

    lc3_spec_analyze(dt, sr,
        nbytes, side->pitch_present, &side->tns,
        &encoder->spec, xf, &side->spec);

    return 0;
#else
    return -1;
#endif
}

/**
 * Encode bitstream
 * encoder         Encoder state
 * side            The frame data
 * nbytes          Target size of the frame (20 to 400)
 * buffer          Output bitstream buffer of `nbytes` size
 */
static void encode(struct lc3_encoder *encoder,
    const struct side_data *side, int nbytes, void *buffer)
{
    enum lc3_dt dt = encoder->dt;
    enum lc3_srate sr = encoder->sr;

    enum lc3_bandwidth bw = side->bw;

    lc3_bits_t bits;

    lc3_setup_bits(&bits, LC3_BITS_MODE_WRITE, buffer, nbytes);

    lc3_bwdet_put_bw(&bits, sr, bw);

    lc3_spec_put_side(&bits, dt, sr, &side->spec);

    lc3_tns_put_data(&bits, &side->tns);

    lc3_put_bit(&bits, side->pitch_present);

    lc3_sns_put_data(&bits, &side->sns);

    if (side->pitch_present)
        lc3_ltpf_put_data(&bits, &side->ltpf);

    if (side->fast)
        lc3_spec_encode_fx(&bits, dt, sr, nbytes, &side->spec, fast_q_scratch);
#if LC3_REFERENCE_PATHS
    else
        lc3_spec_encode(&bits, dt, sr, bw, nbytes, &side->spec, encoder->x + encoder->xs_off);
#endif

    lc3_flush_bits(&bits);
}

/**
 * Return size needed for an encoder
 */
LC3_EXPORT unsigned lc3_hr_encoder_size(bool hrmode, int dt_us, int sr_hz)
{
    if (resolve_dt(dt_us, hrmode) >= LC3_NUM_DT ||
        resolve_srate(sr_hz, hrmode) >= LC3_NUM_SRATE)
        return 0;

    return sizeof(struct lc3_encoder) +
        (LC3_ENCODER_BUFFER_COUNT(dt_us, sr_hz)-1) * sizeof(float);
}

LC3_EXPORT unsigned lc3_encoder_size(int dt_us, int sr_hz)
{
    return lc3_hr_encoder_size(false, dt_us, sr_hz);
}

/**
 * Setup encoder
 */
LC3_EXPORT struct lc3_encoder *lc3_hr_setup_encoder(
    bool hrmode, int dt_us, int sr_hz, int sr_pcm_hz, void *mem)
{
    if (sr_pcm_hz <= 0)
        sr_pcm_hz = sr_hz;

    enum lc3_dt dt = resolve_dt(dt_us, hrmode);
    enum lc3_srate sr = resolve_srate(sr_hz, hrmode);
    enum lc3_srate sr_pcm = resolve_srate(sr_pcm_hz, hrmode);

    if (dt >= LC3_NUM_DT || sr_pcm >= LC3_NUM_SRATE || sr > sr_pcm || !mem)
        return NULL;

    struct lc3_encoder *encoder = mem;
    int ns = lc3_ns(dt, sr_pcm);
    int nt = lc3_nt(sr_pcm);

    *encoder = (struct lc3_encoder){
        .dt = dt, .sr = sr,
        .sr_pcm = sr_pcm,

        .xt_off = nt,
        .xs_off = (nt + ns) / 2,
        .xd_off = (nt + ns) / 2 + ns,
    };

    memset(encoder->x, 0,
        LC3_ENCODER_BUFFER_COUNT(dt_us, sr_pcm_hz) * sizeof(float));

    /* the fast encoder refuses what it does not serve; the reference encoder exists only with LC3_REFERENCE_PATHS */
    if (lc3_fast_encode ? !fast_served(encoder) || lc3_mdct_fx_forward_ready(dt, sr_pcm) != 0
                        : !LC3_REFERENCE_PATHS)
        return NULL;

    if (lc3_fast_encode)
        lc3_spec_analyze_fx_ready();

    return encoder;
}

LC3_EXPORT struct lc3_encoder *lc3_setup_encoder(
    int dt_us, int sr_hz, int sr_pcm_hz, void *mem)
{
    return lc3_hr_setup_encoder(false, dt_us, sr_hz, sr_pcm_hz, mem);
}

/**
 * Encode a frame
 */
LC3_EXPORT int lc3_encode(struct lc3_encoder *encoder,
    enum lc3_pcm_format fmt, const void *pcm, int stride, int nbytes, void *out)
{
    static void (* const load[])(struct lc3_encoder *, const void *, int) = {
        [LC3_PCM_FORMAT_S16    ] = load_s16,
        [LC3_PCM_FORMAT_S24    ] = load_s24,
        [LC3_PCM_FORMAT_S24_3LE] = load_s24_3le,
        [LC3_PCM_FORMAT_FLOAT  ] = load_float,
    };

    /* --- Check parameters --- */

    if (!encoder || nbytes < lc3_min_frame_bytes(encoder->dt, encoder->sr)
                 || nbytes > lc3_max_frame_bytes(encoder->dt, encoder->sr))
        return -1;

    if (lc3_fast_encode ? !fast_served(encoder) : !LC3_REFERENCE_PATHS)
        return -1;

    /* --- Processing --- */

    struct side_data side;

    const int16_t *x = pcm;

    if (!LC3_STATE_COMPACT || fmt != LC3_PCM_FORMAT_S16) {
        load[fmt](encoder, pcm, stride);
        x = encoder_xt(encoder), stride = 1;
    }

    if (analyze(encoder, x, stride, nbytes, &side) < 0)
        return -1;

    encode(encoder, &side, nbytes, out);

    return 0;
}


#endif /* LC3_ENCODER */

#if LC3_DECODER
/* ----------------------------------------------------------------------------
 *  Decoder
 * -------------------------------------------------------------------------- */

#if LC3_REFERENCE_PATHS
/**
 * Output PCM Samples to signed 16 bits
 * decoder         Decoder state
 * pcm, stride     Output PCM samples, and count between two consecutives
 */
static void store_s16(
    struct lc3_decoder *decoder, void *_pcm, int stride)
{
    int16_t *pcm = _pcm;

    enum lc3_dt dt = decoder->dt;
    enum lc3_srate sr = decoder->sr_pcm;

    float *xs = decoder->x + decoder->xs_off;
    int ns = lc3_ns(dt, sr);

    for ( ; ns > 0; ns--, xs++, pcm += stride) {
        int32_t s = *xs >= 0 ? (int)(*xs + 0.5f) : (int)(*xs - 0.5f);
        *pcm = LC3_SAT16(s);
    }
}

/**
 * Output PCM Samples to signed 24 bits
 * decoder         Decoder state
 * pcm, stride     Output PCM samples, and count between two consecutives
 */
static void store_s24(
    struct lc3_decoder *decoder, void *_pcm, int stride)
{
    int32_t *pcm = _pcm;

    enum lc3_dt dt = decoder->dt;
    enum lc3_srate sr = decoder->sr_pcm;

    float *xs = decoder->x + decoder->xs_off;
    int ns = lc3_ns(dt, sr);

    for ( ; ns > 0; ns--, xs++, pcm += stride) {
        int32_t s = *xs >= 0 ? (int32_t)(lc3_ldexpf(*xs, 8) + 0.5f)
                             : (int32_t)(lc3_ldexpf(*xs, 8) - 0.5f);
        *pcm = LC3_SAT24(s);
    }
}

/**
 * Output PCM Samples to signed 24 bits packed
 * decoder         Decoder state
 * pcm, stride     Output PCM samples, and count between two consecutives
 */
static void store_s24_3le(
    struct lc3_decoder *decoder, void *_pcm, int stride)
{
    uint8_t *pcm = _pcm;

    enum lc3_dt dt = decoder->dt;
    enum lc3_srate sr = decoder->sr_pcm;

    float *xs = decoder->x + decoder->xs_off;
    int ns = lc3_ns(dt, sr);

    for ( ; ns > 0; ns--, xs++, pcm += 3*stride) {
        int32_t s = *xs >= 0 ? (int32_t)(lc3_ldexpf(*xs, 8) + 0.5f)
                             : (int32_t)(lc3_ldexpf(*xs, 8) - 0.5f);

        s = LC3_SAT24(s);
        pcm[0] = (s >>  0) & 0xff;
        pcm[1] = (s >>  8) & 0xff;
        pcm[2] = (s >> 16) & 0xff;
    }
}

/**
 * Output PCM Samples to float 32 bits
 * decoder         Decoder state
 * pcm, stride     Output PCM samples, and count between two consecutives
 */
static void store_float(
    struct lc3_decoder *decoder, void *_pcm, int stride)
{
    float *pcm = _pcm;

    enum lc3_dt dt = decoder->dt;
    enum lc3_srate sr = decoder->sr_pcm;

    float *xs = decoder->x + decoder->xs_off;
    int ns = lc3_ns(dt, sr);

    for ( ; ns > 0; ns--, xs++, pcm += stride) {
        float s = lc3_ldexpf(*xs, -15);
        *pcm = fminf(fmaxf(s, -1.f), 1.f);
    }
}

/**
 * Decode bitstream
 * decoder         Decoder state
 * data, nbytes    Input bitstream buffer
 * side            Return the side data
 * return          0: Ok  < 0: Bitsream error detected
 */
static int decode(struct lc3_decoder *decoder,
    const void *data, int nbytes, struct side_data *side)
{
    enum lc3_dt dt = decoder->dt;
    enum lc3_srate sr = decoder->sr;

    float *xf = decoder->x + decoder->xs_off;
    int ns = lc3_ns(dt, sr);
    int ne = lc3_ne(dt, sr);

    lc3_bits_t bits;
    int ret = 0;

    lc3_setup_bits(&bits, LC3_BITS_MODE_READ, (void *)data, nbytes);

    if ((ret = lc3_bwdet_get_bw(&bits, sr, &side->bw)) < 0)
        return ret;

    if ((ret = lc3_spec_get_side(&bits, dt, sr, &side->spec)) < 0)
        return ret;

    if ((ret = lc3_tns_get_data(&bits, dt, side->bw, nbytes, &side->tns)) < 0)
        return ret;

    side->pitch_present = lc3_get_bit(&bits);

    if ((ret = lc3_sns_get_data(&bits, &side->sns)) < 0)
        return ret;

    if (side->pitch_present)
      lc3_ltpf_get_data(&bits, &side->ltpf);

    if ((ret = lc3_spec_decode(&bits, dt, sr,
                    side->bw, nbytes, &side->spec, xf)) < 0)
        return ret;

    memset(xf + ne, 0, (ns - ne) * sizeof(float));

    return lc3_check_bits(&bits);
}

/**
 * Frame synthesis
 * decoder         Decoder state
 * side            Frame data, NULL performs PLC
 * nbytes          Size in bytes of the frame
 */
static void synthesize(struct lc3_decoder *decoder,
    const struct side_data *side, int nbytes)
{
    enum lc3_dt dt = decoder->dt;
    enum lc3_srate sr = decoder->sr;
    enum lc3_srate sr_pcm = decoder->sr_pcm;

    float *xf = decoder->x + decoder->xs_off;
    int ns = lc3_ns(dt, sr_pcm);
    int ne = lc3_ne(dt, sr);

    float *xg = decoder->x + decoder->xg_off;
    float *xs = xf;

    float *xd = decoder->x + decoder->xd_off;
    float *xh = decoder->x + decoder->xh_off;

    if (side) {
        enum lc3_bandwidth bw = side->bw;

        lc3_plc_suspend(&decoder->plc);

        lc3_tns_synthesize(dt, bw, &side->tns, xf);

        lc3_sns_synthesize(dt, sr, &side->sns, xf, xg);

        lc3_mdct_inverse(dt, sr_pcm, sr, xg, xd, xs);

    } else {
        lc3_plc_synthesize(dt, sr, &decoder->plc, xg, xf);

        memset(xf + ne, 0, (ns - ne) * sizeof(float));

        lc3_mdct_inverse(dt, sr_pcm, sr, xf, xd, xs);
    }

    if (!lc3_hr(sr))
        lc3_ltpf_synthesize(dt, sr_pcm, nbytes, &decoder->ltpf,
            side && side->pitch_present ? &side->ltpf : NULL, xh, xs);
}
#endif /* LC3_REFERENCE_PATHS */

/**
 * Update decoder state on decoding completion
 * decoder         Decoder state
 */
static void complete(struct lc3_decoder *decoder)
{
    enum lc3_dt dt = decoder->dt;
    enum lc3_srate sr_pcm = decoder->sr_pcm;
    int nh = lc3_nh(dt, sr_pcm);
    int ns = lc3_ns(dt, sr_pcm);

    decoder->xs_off = decoder->xs_off - decoder->xh_off < nh ?
        decoder->xs_off + ns : decoder->xh_off;
}

/* ----------------------------------------------------------------------------
 *  Fast decoder (lc3_fast_decode 1): integers from the bitstream to the PCM
 *
 *  The spectrum is decoded in Q4 of the quantized values, TNS is filtered on it,
 *  then the global and SNS gains are applied per band in one step that also
 *  scales the frame for the integer inverse MDCT (block floating point: the
 *  largest coefficient below 2^22, the exponent kept in `fast_e`). The inverse
 *  MDCT, the delay line, LTPF and the output buffers hold samples in Q10.
 * -------------------------------------------------------------------------- */



typedef int32_t __attribute__((may_alias)) dec_i32a;

static void store_s16_fx(
    struct lc3_decoder *decoder, void *_pcm, int stride)
{
    int16_t *pcm = _pcm;

    const dec_i32a *xs = (dec_i32a *)decoder->x + decoder->xs_off;
    int ns = lc3_ns(decoder->dt, decoder->sr_pcm);

#if LC3_S3_VECTOR
    lc3_s3_store_s16(xs, ns, pcm, stride);
    return;
#endif

    /* two samples per iteration (ns is even), one range test for both */
    for (const dec_i32a *xe = xs + ns; xs < xe; xs += 2, pcm += 2 * stride) {
        int32_t s0 = (xs[0] + (1 << 9)) >> 10;
        int32_t s1 = (xs[1] + (1 << 9)) >> 10;

        if (((uint32_t)(s0 + (1 << 15)) | (uint32_t)(s1 + (1 << 15))) >> 16)
            s0 = LC3_SAT16(s0), s1 = LC3_SAT16(s1);

        pcm[0] = s0;
        pcm[stride] = s1;
    }
}

static void store_s24_fx(
    struct lc3_decoder *decoder, void *_pcm, int stride)
{
    int32_t *pcm = _pcm;

    const dec_i32a *xs = (dec_i32a *)decoder->x + decoder->xs_off;
    int ns = lc3_ns(decoder->dt, decoder->sr_pcm);

    for ( ; ns > 0; ns--, xs++, pcm += stride) {
        int32_t s = (*xs + (1 << 1)) >> 2;
        *pcm = LC3_SAT24(s);
    }
}

static void store_s24_3le_fx(
    struct lc3_decoder *decoder, void *_pcm, int stride)
{
    uint8_t *pcm = _pcm;

    const dec_i32a *xs = (dec_i32a *)decoder->x + decoder->xs_off;
    int ns = lc3_ns(decoder->dt, decoder->sr_pcm);

    for ( ; ns > 0; ns--, xs++, pcm += 3*stride) {
        int32_t s = (*xs + (1 << 1)) >> 2;

        s = LC3_SAT24(s);
        pcm[0] = (s >>  0) & 0xff;
        pcm[1] = (s >>  8) & 0xff;
        pcm[2] = (s >> 16) & 0xff;
    }
}

static void store_float_fx(
    struct lc3_decoder *decoder, void *_pcm, int stride)
{
    float *pcm = _pcm;

    const dec_i32a *xs = (dec_i32a *)decoder->x + decoder->xs_off;
    int ns = lc3_ns(decoder->dt, decoder->sr_pcm);

    for ( ; ns > 0; ns--, xs++, pcm += stride) {
        float s = lc3_ldexpf((float)*xs, -25);
        *pcm = fminf(fmaxf(s, -1.f), 1.f);
    }
}

/**
 * Decode bitstream, as decode(), the spectrum as int32 in Q4
 */
static int decode_fx(struct lc3_decoder *decoder,
    const void *data, int nbytes, struct side_data *side)
{
    enum lc3_dt dt = decoder->dt;
    enum lc3_srate sr = decoder->sr;

    dec_i32a *xf = (dec_i32a *)decoder->x + decoder->xs_off;
    int ns = lc3_ns(dt, sr);
    int ne = lc3_ne(dt, sr);

    lc3_bits_t bits;
    int ret = 0;

    lc3_setup_bits(&bits, LC3_BITS_MODE_READ, (void *)data, nbytes);

    if ((ret = lc3_bwdet_get_bw(&bits, sr, &side->bw)) < 0)
        return ret;

    if ((ret = lc3_spec_get_side(&bits, dt, sr, &side->spec)) < 0)
        return ret;

    if ((ret = lc3_tns_get_data(&bits, dt, side->bw, nbytes, &side->tns)) < 0)
        return ret;

    side->pitch_present = lc3_get_bit(&bits);

    if ((ret = lc3_sns_get_data(&bits, &side->sns)) < 0)
        return ret;

    if (side->pitch_present)
      lc3_ltpf_get_data(&bits, &side->ltpf);

    if ((ret = lc3_spec_decode_fx(&bits, dt, sr,
                    side->bw, nbytes, &side->spec, xf)) < 0)
        return ret;

    memset(xf + ne, 0, (ns - ne) * sizeof(int32_t));

    return lc3_check_bits(&bits);
}

/* bit length of v > 0 */
static inline int dec_bitlen(uint32_t v)
{
    return 32 - __builtin_clz(v);
}

/* high 32 bits of a signed 32 x 32 product (one mulh on RV32IM) */
static inline int32_t dec_mulh(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b) >> 32);
}

/**
 * Global gain, SNS gains and scaling for the inverse MDCT
 * x               Spectrum, Q4 of the quantized values times 2^s0
 * n, m            Gain of each band from Q4 values, 2^n m / 2^29 (lc3_sns_synthesize_fx())
 * y               Return the coefficients
 * return          The exponent e: y times 2^e are the float coefficients
 *
 * The exponent is the smallest that keeps the sum of the magnitudes of y
 * below 2^30, from an upper bound of that sum computed per band: every value
 * of the inverse MDCT is a sum of the coefficients times twiddles of
 * magnitude below 0.5, so it stays below 2^30 whatever the phases. Within
 * band b, of peak below 2^p, the values are shifted to 2^30 (a = 30 - p),
 * multiplied by m (mulh, below 2^28) and shifted by
 * r = e + a + s0 - 3 - n (to the left when r < 0).
 */
static int shape_fx(enum lc3_dt dt, enum lc3_srate sr,
    const int32_t *x, int s0, const int8_t *n, const int32_t *m, dec_i32a *y)
{
    int nb = lc3_num_bands[dt][sr];
    const int *lim = lc3_band_lim[dt][sr];
#if LC3_S3_VECTOR
    return lc3_s3_shape(nb, lim, x, s0, n, m, (int32_t *)y);
#endif
    int8_t p[LC3_MAX_BANDS], t[LC3_MAX_BANDS];
    uint32_t l[LC3_MAX_BANDS];
    int tmax = INT32_MIN;

    /* --- Peak and bound of the sum of magnitudes, per band:
     *     sum |y| < l 2^t (l below 2^31) --- */

    for (int i = 0, ib = 0; ib < nb; ib++) {
        uint32_t v = 0, s = lim[ib+1] - i;
        for ( ; i < lim[ib+1]; i++) {
            uint32_t xa = (uint32_t)(x[i] < 0 ? -x[i] : x[i]);
            v |= xa;
            s += xa >> 6;
        }

        p[ib] = v ? dec_bitlen(v) : 0;
        if (!v)
            continue;

        int bl = dec_bitlen(s);
        l[ib] = (uint32_t)(((uint64_t)(s << (31 - bl)) * ((uint32_t)m[ib] << 1)) >> 32) + 1;
        t[ib] = (int8_t)LC3_CLIP(bl + n[ib] - s0 - 23, -128, 127);
        if (t[ib] > tmax)
            tmax = t[ib];
    }

    if (tmax == INT32_MIN) {
        memset(y, 0, lim[nb] * sizeof(int32_t));
        return 0;
    }

    uint32_t acc = 64;
    for (int ib = 0; ib < nb; ib++)
        if (p[ib] && tmax - t[ib] < 26)
            acc += (l[ib] >> 6 >> (tmax - t[ib])) + 1;

    int e = dec_bitlen(acc) + tmax + 6 - 30;

    /* --- Shaping --- */

    for (int i = 0, ib = 0; ib < nb; ib++) {
        int a = 30 - p[ib];
        int r = e + a + s0 - 3 - n[ib];
        int ie = lim[ib+1];

        if (!p[ib] || r >= 31) {
            for ( ; i < ie; i++)
                y[i] = 0;
            continue;
        }

        int32_t mb = m[ib];
        const int32_t *xp = x + i;
        dec_i32a *yp = y + i, *ye = y + ie;
        i = ie;

        if (a < 0) {    /* a peak of 31 bits or more (after the TNS filter) */
            for ( ; yp < ye; xp++, yp++) {
                int32_t v = dec_mulh(*xp >> -a, mb);
                *yp = r > 0 ? (v + (1 << (r - 1))) >> r : v << -r;
            }
        } else if (r > 0) {
            int32_t rnd = 1 << (r - 1);
            for ( ; yp < ye; xp++, yp++)
                *yp = (dec_mulh(*xp << a, mb) + rnd) >> r;
        } else
            for ( ; yp < ye; xp++, yp++)
                *yp = dec_mulh(*xp << a, mb) << -r;
    }

    return e;
}

/**
 * Frame synthesis, as synthesize(), on int32
 */
static void synthesize_fx(struct lc3_decoder *decoder,
    const struct side_data *side, int nbytes)
{
    enum lc3_dt dt = decoder->dt;
    enum lc3_srate sr = decoder->sr;

    dec_i32a *xf = (dec_i32a *)decoder->x + decoder->xs_off;
    int ns = lc3_ns(dt, sr);
    int ne = lc3_ne(dt, sr);

    dec_i32a *xg = (dec_i32a *)decoder->x + decoder->xg_off;
    dec_i32a *xs = xf;

    dec_i32a *xd = (dec_i32a *)decoder->x + decoder->xd_off;
    dec_i32a *xh = (dec_i32a *)decoder->x + decoder->xh_off;

    if (side) {
        int8_t n[LC3_MAX_BANDS];
        int32_t m[LC3_MAX_BANDS];
        int s0 = 0;

        lc3_plc_suspend(&decoder->plc);
        decoder->fast_alpha = 1 << 30;

        if (side->tns.rc_order[0] || (side->tns.nfilters > 1 && side->tns.rc_order[1])) {
            /* the filtered coefficients (from 3 (1 + dt)) below 2^24, 7 bits of headroom for the filter (the
             * reference encoder needs 3 on the evaluation corpus); the first ones, not filtered, below 2^30 */
            int i0 = 3 * (1 + dt);
            uint32_t v0 = 0, v1 = 0;
            for (int i = 0; i < i0; i++)
                v0 |= (uint32_t)(xf[i] < 0 ? -xf[i] : xf[i]);
            for (int i = i0; i < ne; i++)
                v1 |= (uint32_t)(xf[i] < 0 ? -xf[i] : xf[i]);

            s0 = v1 ? 24 - dec_bitlen(v1) : 0;
            if (v0 && s0 > 30 - dec_bitlen(v0))
                s0 = 30 - dec_bitlen(v0);
            if (s0 > 0)
                for (int i = 0; i < ne; i++)
                    xf[i] <<= s0;
            else if (s0 < 0)
                for (int i = 0; i < ne; i++)
                    xf[i] >>= -s0;

            lc3_tns_synthesize_fx(dt, side->bw, &side->tns, xf);
        }

        lc3_sns_synthesize_fx(dt, sr, &side->sns,
            lc3_spec_gain_log2_fx(sr, nbytes, side->spec.g_idx) - (4 << 19), n, m);

        decoder->fast_e = shape_fx(dt, sr, xf, s0, n, m, xg);

        lc3_mdct_inverse_fx(dt, sr, xg, decoder->fast_e, xd, xs);

    } else {
        lc3_plc_synthesize_fx(dt, sr, &decoder->plc, &decoder->fast_alpha, xg, xf);

        memset(xf + ne, 0, (ns - ne) * sizeof(int32_t));

        lc3_mdct_inverse_fx(dt, sr, xf, decoder->fast_e, xd, xs);
    }

    lc3_ltpf_synthesize_fx(dt, sr, nbytes, &decoder->ltpf,
        side && side->pitch_present ? &side->ltpf : NULL, xh, xs);
}

/**
 * Decode a frame with the fast decoder
 */
static int decode_fast(struct lc3_decoder *decoder,
    const void *in, int nbytes, enum lc3_pcm_format fmt, void *pcm, int stride)
{
    static void (* const store[])(struct lc3_decoder *, void *, int) = {
        [LC3_PCM_FORMAT_S16    ] = store_s16_fx,
        [LC3_PCM_FORMAT_S24    ] = store_s24_fx,
        [LC3_PCM_FORMAT_S24_3LE] = store_s24_3le_fx,
        [LC3_PCM_FORMAT_FLOAT  ] = store_float_fx,
    };

    struct side_data side;

    int ret = !in || (decode_fx(decoder, in, nbytes, &side) < 0);

    synthesize_fx(decoder, ret ? NULL : &side, nbytes);

    store[fmt](decoder, pcm, stride);

    complete(decoder);

    return ret;
}

/**
 * Return size needed for a decoder
 */
LC3_EXPORT unsigned lc3_hr_decoder_size(bool hrmode, int dt_us, int sr_hz)
{
    if (resolve_dt(dt_us, hrmode) >= LC3_NUM_DT ||
        resolve_srate(sr_hz, hrmode) >= LC3_NUM_SRATE)
        return 0;

    return sizeof(struct lc3_decoder) +
        (LC3_DECODER_BUFFER_COUNT(dt_us, sr_hz)-1) * sizeof(float);
}

LC3_EXPORT unsigned lc3_decoder_size(int dt_us, int sr_hz)
{
    return lc3_hr_decoder_size(false, dt_us, sr_hz);
}

/**
 * Setup decoder
 */
LC3_EXPORT struct lc3_decoder *lc3_hr_setup_decoder(
    bool hrmode, int dt_us, int sr_hz, int sr_pcm_hz, void *mem)
{
    if (sr_pcm_hz <= 0)
        sr_pcm_hz = sr_hz;

    enum lc3_dt dt = resolve_dt(dt_us, hrmode);
    enum lc3_srate sr = resolve_srate(sr_hz, hrmode);
    enum lc3_srate sr_pcm = resolve_srate(sr_pcm_hz, hrmode);

    if (dt >= LC3_NUM_DT || sr_pcm >= LC3_NUM_SRATE || sr > sr_pcm || !mem)
        return NULL;

    struct lc3_decoder *decoder = mem;
    int nh = lc3_nh(dt, sr_pcm);
    int ns = lc3_ns(dt, sr_pcm);
    int nd = lc3_nd(dt, sr_pcm);

    *decoder = (struct lc3_decoder){
        .dt = dt, .sr = sr,
        .sr_pcm = sr_pcm,

        .xh_off = 0,
        .xs_off = nh,
        .xd_off = nh + ns,
        .xg_off = nh + ns + nd,
    };

    lc3_plc_reset(&decoder->plc);

    memset(decoder->x, 0,
        LC3_DECODER_BUFFER_COUNT(dt_us, sr_pcm_hz) * sizeof(float));

    decoder->fast = lc3_fast_decode != 0;
    if (decoder->fast ? hrmode || sr_pcm != sr || (dt != LC3_DT_7M5 && dt != LC3_DT_10M) ||
                        lc3_mdct_fx_ready(dt, sr) != 0
                      : !LC3_REFERENCE_PATHS)
        return NULL;
    decoder->fast_alpha = 1 << 30;

    return decoder;
}

LC3_EXPORT struct lc3_decoder *lc3_setup_decoder(
    int dt_us, int sr_hz, int sr_pcm_hz, void *mem)
{
    return lc3_hr_setup_decoder(false, dt_us, sr_hz, sr_pcm_hz, mem);
}

/**
 * Decode a frame
 */
LC3_EXPORT int lc3_decode(struct lc3_decoder *decoder,
    const void *in, int nbytes, enum lc3_pcm_format fmt, void *pcm, int stride)
{
#if LC3_REFERENCE_PATHS
    static void (* const store[])(struct lc3_decoder *, void *, int) = {
        [LC3_PCM_FORMAT_S16    ] = store_s16,
        [LC3_PCM_FORMAT_S24    ] = store_s24,
        [LC3_PCM_FORMAT_S24_3LE] = store_s24_3le,
        [LC3_PCM_FORMAT_FLOAT  ] = store_float,
    };
#endif

    /* --- Check parameters --- */

    if (!decoder)
        return -1;

    if (in && (nbytes < LC3_MIN_FRAME_BYTES ||
               nbytes > lc3_max_frame_bytes(decoder->dt, decoder->sr) ))
        return -1;

    if (decoder->fast)
        return decode_fast(decoder, in, nbytes, fmt, pcm, stride);

#if LC3_REFERENCE_PATHS
    /* --- Processing --- */

    struct side_data side;

    int ret = !in || (decode(decoder, in, nbytes, &side) < 0);

    synthesize(decoder, ret ? NULL : &side, nbytes);

    store[fmt](decoder, pcm, stride);

    complete(decoder);

    return ret;
#else
    return -1;
#endif
}

#endif /* LC3_DECODER */