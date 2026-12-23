/* Modified by cataphract, 2026: integer TNS synthesis for the fast decoder; integer TNS analysis for the fast encoder; Xtensa vector code (LC3_XTENSA_SIMD). */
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

#include "tns.h"
#include "tables.h"
#if LC3_XTENSA_SIMD
#include "xt_enc_tns_ltpf.h"
#include "xt_dec.h"
#endif


/* ----------------------------------------------------------------------------
 *  Filter Coefficients
 * -------------------------------------------------------------------------- */

/**
 * Resolve LPC Weighting indication according bitrate
 * dt, nbytes      Duration and size of the frame
 * return          True when LPC Weighting enabled
 */
static bool resolve_lpc_weighting(enum lc3_dt dt, int nbytes)
{
    return nbytes * 8 < 120 * (int)(1 + dt);
}

/**
 * Return dot product of 2 vectors
 * a, b, n         The 2 vectors of size `n`
 * return          sum( a[i] * b[i] ), i = [0..n-1]
 */
LC3_HOT static inline float dot(const float *a, const float *b, int n)
{
    float v = 0;

    while (n--)
        v += *(a++) * *(b++);

    return v;
}

/**
 * LPC Coefficients
 * dt, bw          Duration and bandwidth of the frame
 * maxorder        Maximum order of filter
 * x               Spectral coefficients
 * gain, a         Output the prediction gains and LPC coefficients
 */
LC3_HOT static void compute_lpc_coeffs(
    enum lc3_dt dt, enum lc3_bandwidth bw, int maxorder,
    const float *x, float *gain, float (*a)[9])
{

#if LC3_PLUS

    static const int sub_2m5_nb[]   = {  3,  10,  20 };
    static const int sub_2m5_wb[]   = {  3,  20,  40 };
    static const int sub_2m5_sswb[] = {  3,  30,  60 };
    static const int sub_2m5_swb[]  = {  3,  40,  80 };
    static const int sub_2m5_fb[]   = {  3,  51, 100 };

    static const int sub_5m_nb[]    = {  6,  23,  40 };
    static const int sub_5m_wb[]    = {  6,  43,  80 };
    static const int sub_5m_sswb[]  = {  6,  63, 120 };
    static const int sub_5m_swb[]   = {  6,  43,  80, 120, 160 };
    static const int sub_5m_fb[]    = {  6,  53, 100, 150, 200 };

#endif /* LC3_PLUS */

    static const int sub_7m5_nb[]   = {  9,  26,  43,  60 };
    static const int sub_7m5_wb[]   = {  9,  46,  83, 120 };
    static const int sub_7m5_sswb[] = {  9,  66, 123, 180 };
    static const int sub_7m5_swb[]  = {  9,  46,  82, 120, 159, 200, 240 };
    static const int sub_7m5_fb[]   = {  9,  56, 103, 150, 200, 250, 300 };

    static const int sub_10m_nb[]   = { 12,  34,  57,  80 };
    static const int sub_10m_wb[]   = { 12,  61, 110, 160 };
    static const int sub_10m_sswb[] = { 12,  88, 164, 240 };
    static const int sub_10m_swb[]  = { 12,  61, 110, 160, 213, 266, 320 };
    static const int sub_10m_fb[]   = { 12,  74, 137, 200, 266, 333, 400 };

    static const float lag_window[] = {
        1.00000000e+00, 9.98028026e-01, 9.92135406e-01, 9.82391584e-01,
        9.68910791e-01, 9.51849807e-01, 9.31404933e-01, 9.07808230e-01,
        8.81323137e-01
    };

    const int *sub = (const int * const [LC3_NUM_DT][LC3_NUM_BANDWIDTH]){

#if LC3_PLUS

        [LC3_DT_2M5] = {
          sub_2m5_nb, sub_2m5_wb, sub_2m5_sswb, sub_2m5_swb,
          sub_2m5_fb, sub_2m5_fb, sub_2m5_fb                },

        [LC3_DT_5M] = {
            sub_5m_nb , sub_5m_wb , sub_5m_sswb , sub_5m_swb ,
            sub_5m_fb , sub_5m_fb , sub_5m_fb                 },

#endif /* LC3_PLUS */

        [LC3_DT_7M5] = {
            sub_7m5_nb, sub_7m5_wb, sub_7m5_sswb, sub_7m5_swb,
            sub_7m5_fb                                        },

        [LC3_DT_10M] = {
            sub_10m_nb, sub_10m_wb, sub_10m_sswb, sub_10m_swb,
            sub_10m_fb, sub_10m_fb, sub_10m_fb                },

    }[dt][bw];

    /* --- Normalized autocorrelation --- */

    int nfilters = 1 + (dt >= LC3_DT_5M && bw >= LC3_BANDWIDTH_SWB);
    int nsubdivisions = 2 + (dt >= LC3_DT_7M5);

    const float *xs, *xe = x + *sub;
    float r[2][9];

    for (int f = 0; f < nfilters; f++) {
        float c[9][3] = { 0 };

        for (int s = 0; s < nsubdivisions; s++) {
            xs = xe, xe = x + *(++sub);

            for (int k = 0; k <= maxorder; k++)
                c[k][s] = dot(xs, xs + k, (xe - xs) - k);
        }

        r[f][0] = nsubdivisions;
        if (nsubdivisions == 2) {
            float e0 = c[0][0], e1 = c[0][1];
            for (int k = 1; k <= maxorder; k++)
                r[f][k] = e0 == 0 || e1 == 0 ? 0 :
                  (c[k][0]/e0 + c[k][1]/e1) * lag_window[k];

        } else {
            float e0 = c[0][0], e1 = c[0][1], e2 = c[0][2];
            for (int k = 1; k <= maxorder; k++)
                r[f][k] = e0 == 0 || e1 == 0 || e2 == 0 ? 0 :
                  (c[k][0]/e0 + c[k][1]/e1 + c[k][2]/e2) * lag_window[k];
        }
    }

    /* --- Levinson-Durbin recursion --- */

    for (int f = 0; f < nfilters; f++) {
        float *a0 = a[f], a1[9];
        float err = r[f][0], rc;

        gain[f] = err;

        a0[0] = 1;
        for (int k = 1; k <= maxorder; ) {

            rc = -r[f][k];
            for (int i = 1; i < k; i++)
                rc -= a0[i] * r[f][k-i];

            rc /= err;
            err *= 1 - rc * rc;

            for (int i = 1; i < k; i++)
                a1[i] = a0[i] + rc * a0[k-i];
            a1[k++] = rc;

            rc = -r[f][k];
            for (int i = 1; i < k; i++)
                rc -= a1[i] * r[f][k-i];

            rc /= err;
            err *= 1 - rc * rc;

            for (int i = 1; i < k; i++)
                a0[i] = a1[i] + rc * a1[k-i];
            a0[k++] = rc;
        }

        gain[f] /= err;
    }
}

/**
 * LPC Weighting
 * gain, a         Prediction gain and LPC coefficients, weighted as output
 */
LC3_HOT static void lpc_weighting(float pred_gain, float *a)
{
    float gamma = 1.f - (1.f - 0.85f) * (2.f - pred_gain) / (2.f - 1.5f);
    float g = 1.f;

    for (int i = 1; i < 9; i++)
        a[i] *= (g *= gamma);
}

/**
 * LPC reflection
 * a, maxorder     LPC coefficients, and maximum order (4 or 8)
 * rc              Output refelection coefficients
 */
LC3_HOT static void lpc_reflection(
    const float *a, int maxorder, float *rc)
{
    float e, b[2][7], *b0, *b1;

    rc[maxorder-1] = a[maxorder];
    e = 1 - rc[maxorder-1] * rc[maxorder-1];

    b1 = b[1];
    for (int i = 0; i < maxorder-1; i++)
        b1[i] = (a[1+i] - rc[maxorder-1] * a[(maxorder-1)-i]) / e;

    for (int k = maxorder-2; k > 0; k--) {
        b0 = b1, b1 = b[k & 1];

        rc[k] = b0[k];
        e = 1 - rc[k] * rc[k];

        for (int i = 0; i < k; i++)
            b1[i] = (b0[i] - rc[k] * b0[k-1-i]) / e;
    }

    rc[0] = b1[0];
}

/**
 * Quantization of RC coefficients
 * rc, maxorder    Refelection coefficients, and maximum order (4 or 8)
 * order           Return order of coefficients
 * rc_i            Return quantized coefficients
 */
static void quantize_rc(const float *rc, int maxorder, int *order, int *rc_q)
{
    /* Quantization table, sin(delta * (i + 0.5)), delta = Pi / 17,
     * rounded to fixed point Q15 value (LC3-Plus HR requirements). */

    static float q_thr[] = {
        0x0bcfp-15, 0x2307p-15, 0x390ep-15, 0x4d23p-15,
        0x5e98p-15, 0x6cd4p-15, 0x775bp-15, 0x7dd2p-15,
    };

    *order = maxorder;

    for (int i = 0; i < maxorder; i++) {
        float rc_m = fabsf(rc[i]);

        rc_q[i] = 4 * (rc_m >= q_thr[4]);
        for (int j = 0; j < 4 && rc_m >= q_thr[rc_q[i]]; j++, rc_q[i]++);

        if (rc[i] < 0)
            rc_q[i] = -rc_q[i];

        *order = rc_q[i] != 0 ? maxorder : *order - 1;
    }
}

/**
 * Unquantization of RC coefficients
 * rc_q, order     Quantized coefficients, and order
 * rc              Return refelection coefficients
 */
static void unquantize_rc(const int *rc_q, int order, float rc[8])
{
    /* Quantization table, sin(delta * i), delta = Pi / 17,
     * rounded to fixed point Q15 value (LC3-Plus HR requirements). */

    static float q_inv[] = {
        0x0000p-15, 0x1785p-15, 0x2e3dp-15, 0x4362p-15,
        0x563cp-15, 0x6625p-15, 0x7295p-15, 0x7b1dp-15, 0x7f74p-15,
    };

    int i;

    for (i = 0; i < order; i++) {
        float rc_m = q_inv[LC3_ABS(rc_q[i])];
        rc[i] = rc_q[i] < 0 ? -rc_m : rc_m;
    }
}


/* ----------------------------------------------------------------------------
 *  Filtering
 * -------------------------------------------------------------------------- */

/**
 * Forward filtering
 * dt, bw          Duration and bandwidth of the frame
 * rc_order, rc    Order of coefficients, and coefficients
 * x               Spectral coefficients, filtered as output
 */
LC3_HOT static void forward_filtering(
    enum lc3_dt dt, enum lc3_bandwidth bw,
    const int rc_order[2], float (* const rc)[8], float *x)
{
    int nfilters = 1 + (dt >= LC3_DT_5M && bw >= LC3_BANDWIDTH_SWB);
    int nf = lc3_ne(dt, (enum lc3_srate)LC3_MIN(bw, LC3_BANDWIDTH_FB))
                >> (nfilters - 1);
    int i0, ie = 3*(1 + dt);

    float s[8] = { 0 };

    for (int f = 0; f < nfilters; f++) {

        i0 = ie;
        ie = nf * (1 + f);

        if (!rc_order[f])
            continue;

        for (int i = i0; i < ie; i++) {
            float xi = x[i];
            float s0, s1 = xi;

            for (int k = 0; k < rc_order[f]; k++) {
                s0 = s[k];
                s[k] = s1;

                s1  = rc[f][k] * xi + s0;
                xi += rc[f][k] * s0;
            }

            x[i] = xi;
        }
    }
}

/**
 * Inverse filtering
 * dt, bw          Duration and bandwidth of the frame
 * rc_order, rc    Order of coefficients, and unquantized coefficients
 * x               Spectral coefficients, filtered as output
 */
LC3_HOT static void inverse_filtering(
    enum lc3_dt dt, enum lc3_bandwidth bw,
    const int rc_order[2], float (* const rc)[8], float *x)
{
    int nfilters = 1 + (dt >= LC3_DT_5M && bw >= LC3_BANDWIDTH_SWB);
    int nf = lc3_ne(dt, (enum lc3_srate)LC3_MIN(bw, LC3_BANDWIDTH_FB))
                >> (nfilters - 1);
    int i0, ie = 3*(1 + dt);

    float s[8] = { 0 };

    for (int f = 0; f < nfilters; f++) {

        i0 = ie;
        ie = nf * (1 + f);

        if (!rc_order[f])
            continue;

        for (int i = i0; i < ie; i++) {
            float xi = x[i];

            xi -= s[7] * rc[f][7];
            for (int k = 6; k >= 0; k--) {
                xi -= s[k] * rc[f][k];
                s[k+1] = s[k] + rc[f][k] * xi;
            }
            s[0] = xi;
            x[i] = xi;
        }

        for (int k = 7; k >= rc_order[f]; k--)
            s[k] = 0;
    }
}


/* ----------------------------------------------------------------------------
 *  Interface
 * -------------------------------------------------------------------------- */

/**
 * TNS analysis
 */
void lc3_tns_analyze(enum lc3_dt dt, enum lc3_bandwidth bw,
    bool nn_flag, int nbytes, struct lc3_tns_data *data, float *x)
{
    /* Processing steps :
     * - Determine the LPC (Linear Predictive Coding) Coefficients
     * - Check is the filtering is disabled
     * - The coefficients are weighted on low bitrates and predicition gain
     * - Convert to reflection coefficients and quantize
     * - Finally filter the spectral coefficients */

    float pred_gain[2], a[2][9];
    float rc[2][8];

    data->lpc_weighting = resolve_lpc_weighting(dt, nbytes);
    data->nfilters = 1 + (dt >= LC3_DT_5M && bw >= LC3_BANDWIDTH_SWB);
    int maxorder = dt <= LC3_DT_5M ? 4 : 8;

    compute_lpc_coeffs(dt, bw, maxorder, x, pred_gain, a);

    for (int f = 0; f < data->nfilters; f++) {

        data->rc_order[f] = 0;
        if (nn_flag || pred_gain[f] <= 1.5f)
            continue;

        if (data->lpc_weighting && pred_gain[f] < 2.f)
            lpc_weighting(pred_gain[f], a[f]);

        lpc_reflection(a[f], maxorder, rc[f]);

        quantize_rc(rc[f], maxorder, &data->rc_order[f], data->rc[f]);
        unquantize_rc(data->rc[f], data->rc_order[f], rc[f]);
    }

    forward_filtering(dt, bw, data->rc_order, rc, x);
}

/**
 * TNS synthesis
 */
void lc3_tns_synthesize(enum lc3_dt dt, enum lc3_bandwidth bw,
    const struct lc3_tns_data *data, float *x)
{
    float rc[2][8] = { 0 };

    for (int f = 0; f < data->nfilters; f++)
        if (data->rc_order[f])
            unquantize_rc(data->rc[f], data->rc_order[f], rc[f]);

    inverse_filtering(dt, bw, data->rc_order, rc, x);
}

/**
 * Bit consumption of bitstream data
 */
int lc3_tns_get_nbits(const struct lc3_tns_data *data)
{
    int nbits = 0;

    for (int f = 0; f < data->nfilters; f++) {

        int nbits_2048 = 2048;
        int rc_order = data->rc_order[f];

        nbits_2048 += rc_order > 0 ? lc3_tns_order_bits
            [data->lpc_weighting][rc_order-1] : 0;

        for (int i = 0; i < rc_order; i++)
            nbits_2048 += lc3_tns_coeffs_bits[i][8 + data->rc[f][i]];

        nbits += (nbits_2048 + (1 << 11) - 1) >> 11;
    }

    return nbits;
}

/**
 * Put bitstream data
 */
void lc3_tns_put_data(lc3_bits_t *bits, const struct lc3_tns_data *data)
{
    for (int f = 0; f < data->nfilters; f++) {
        int rc_order = data->rc_order[f];

        lc3_put_bits(bits, rc_order > 0, 1);
        if (rc_order <= 0)
            continue;

        lc3_put_symbol(bits,
            lc3_tns_order_models + data->lpc_weighting, rc_order-1);

        for (int i = 0; i < rc_order; i++)
            lc3_put_symbol(bits,
                lc3_tns_coeffs_models + i, 8 + data->rc[f][i]);
    }
}

/**
 * Get bitstream data
 */
int lc3_tns_get_data(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_bandwidth bw, int nbytes, lc3_tns_data_t *data)
{
    data->nfilters = 1 + (dt >= LC3_DT_5M && bw >= LC3_BANDWIDTH_SWB);
    data->lpc_weighting = resolve_lpc_weighting(dt, nbytes);

    for (int f = 0; f < data->nfilters; f++) {

        data->rc_order[f] = lc3_get_bit(bits);
        if (!data->rc_order[f])
            continue;

        data->rc_order[f] += lc3_get_symbol(bits,
            lc3_tns_order_models + data->lpc_weighting);
        if (dt <= LC3_DT_5M && data->rc_order[f] > 4)
            return -1;

        for (int i = 0; i < data->rc_order[f]; i++)
            data->rc[f][i] = (int)lc3_get_symbol(bits,
                lc3_tns_coeffs_models + i) - 8;
    }

    return 0;
}


/* ----------------------------------------------------------------------------
 *  Integer synthesis (fast decoder, lc3_fast_decode 1)
 * -------------------------------------------------------------------------- */

/* high 32 bits of a signed 32 x 32 product (one mulh on RV32IM) */
static inline int32_t tns_mulh(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b) >> 32);
}

/**
 * TNS synthesis on int32 coefficients, as lc3_tns_synthesize(): the same
 * lattice with the reflection coefficients of the table in Q15 (exact), each
 * product a * rc computed as one mulh with rc in Q31, times 2. The caller
 * keeps the filtered coefficients below 2^24, so the filter has 7 bits of
 * headroom.
 */
void lc3_tns_synthesize_fx(enum lc3_dt dt, enum lc3_bandwidth bw,
    const struct lc3_tns_data *data, int32_t *x)
{
    static const int16_t q_inv[] = {
        0x0000, 0x1785, 0x2e3d, 0x4362,
        0x563c, 0x6625, 0x7295, 0x7b1d, 0x7f74,
    };

    int nfilters = 1 + (dt >= LC3_DT_5M && bw >= LC3_BANDWIDTH_SWB);
    int nf = lc3_ne(dt, (enum lc3_srate)LC3_MIN(bw, LC3_BANDWIDTH_FB))
                >> (nfilters - 1);
    int i0, ie = 3*(1 + dt);

    int32_t sb[1 + 8] = { 0 }, *s = sb + 1;     /* the kernel reads s[-1] */

    for (int f = 0; f < nfilters; f++) {
        int m = data->rc_order[f];

        i0 = ie;
        ie = nf * (1 + f);

        if (!m)
            continue;

        int32_t rc[8];
        for (int k = 0; k < m; k++) {
            int r = data->rc[f][k];
            int32_t v = (int32_t)q_inv[LC3_ABS(r)] << 16;
            rc[k] = r < 0 ? -v : v;
        }

#if LC3_XTENSA_SIMD
        if (ie > i0)
            lc3_xt_tns_filter(x + i0, ie - i0, s, rc, m);
        i0 = ie;
#endif

        for (int i = i0; i < ie; i++) {
            int32_t xi = x[i];

            xi -= tns_mulh(s[m-1], rc[m-1]) << 1;
            for (int k = m-2; k >= 0; k--) {
                xi -= tns_mulh(s[k], rc[k]) << 1;
                s[k+1] = s[k] + (tns_mulh(rc[k], xi) << 1);
            }
            s[0] = xi;
            x[i] = xi;
        }

        for (int k = 7; k >= m; k--)
            s[k] = 0;
    }
}


/* ----------------------------------------------------------------------------
 *  Integer analysis (fast encoder, lc3_fast_encode 1)
 * -------------------------------------------------------------------------- */

static bool autocorr_fx(const int32_t *x, const uint8_t *len, int32_t r[9], uint32_t *mag);
static int32_t reflection_fx(int32_t r[9], int32_t rc[8]);
static void weight_reflection_fx(int32_t err, int32_t rc[8]);
static int quantize_rc_fx(const int32_t rc[8], int rc_q[8]);
static int headroom_shift_fx(const int32_t *x, int n);
static void forward_filtering_fx(int32_t *x, int n, const int *rc_q, int m, int32_t s[8], int sh);

/**
 * TNS analysis on int32 coefficients, as lc3_tns_analyze(), 7.5 and 10 ms.
 * The filter coefficients are those of the float analysis unless a reflection
 * coefficient is within rounding of a quantization threshold.
 */
void lc3_tns_analyze_fx(enum lc3_dt dt, enum lc3_bandwidth bw,
    bool nn_flag, int nbytes, struct lc3_tns_data *data, int32_t *x)
{
    /* sizes of the 3 subdivisions of each filter (compute_lpc_coeffs()) */
    static const uint8_t len_7m5[][6] = {
        { 17, 17, 17 }, { 37, 37, 37 }, { 57, 57, 57 },
        { 37, 36, 38, 39, 41, 40 }, { 47, 47, 47, 50, 50, 50 } };
    static const uint8_t len_10m[][6] = {
        { 22, 23, 23 }, { 49, 49, 50 }, { 76, 76, 76 },
        { 49, 49, 50, 53, 53, 54 }, { 62, 63, 63, 66, 67, 67 } };

    const uint8_t *len = (dt == LC3_DT_7M5 ? len_7m5 : len_10m)[bw];
    int32_t *x0 = x + 3*(1 + dt);

    data->lpc_weighting = resolve_lpc_weighting(dt, nbytes);
    data->nfilters = 1 + (bw >= LC3_BANDWIDTH_SWB);
    x = x0;

    int n[2] = { 0, 0 };
    uint32_t mag = 0;
    bool mag_ok = true;
    for (int f = 0; f < data->nfilters; f++, len += 3) {
        n[f] = len[0] + len[1] + len[2];

        data->rc_order[f] = 0;
        if (!nn_flag) {
            int32_t r[9], rc[8];
            mag_ok &= autocorr_fx(x, len, r, &mag);

            /* prediction gain 1 / err: a filter above 1.5, LPC weighting below 2 */
            int32_t err = reflection_fx(r, rc);
            if (err < 715827883) {
                if (data->lpc_weighting && err > 1 << 29)
                    weight_reflection_fx(err, rc);
                data->rc_order[f] = quantize_rc_fx(rc, data->rc[f]);
            }
        }

        x += n[f];
    }

    if (!data->rc_order[0] && !(data->nfilters > 1 && data->rc_order[1]))
        return;

    /* the filters share their state, hence the scale */
    int32_t s[8] = { 0 };
    int nx = n[0] + n[1];
    int sh = mag_ok ? (mag ? 9 - __builtin_clz(mag) : 0) : headroom_shift_fx(x0, nx);

    x = x0;
    for (int f = 0; f < data->nfilters; f++) {
        if (data->rc_order[f])
            forward_filtering_fx(x, n[f], data->rc[f], data->rc_order[f], s, sh);
        else if (sh > 0)
            for (int i = 0; i < n[f]; i++)
                x[i] &= -(1 << sh);
        x += n[f];
    }
}

/* a * b in Q31 */
static inline int32_t tns_mul31(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)tns_mulh(a, b) << 1);
}

/**
 * Inverse of d in [2^30, 2^31), as 2^61 / d (Q30 of the inverse of d in Q31,
 * from 2^30 to 2^31): 16 bits from a division, then one Newton step
 */
static inline uint32_t tns_inv(uint32_t d)
{
    uint32_t v = (0xffffffffu / (d >> 15)) << 14;                       /* 2^61 / d, 15 bits */
    uint32_t e = (uint32_t)(((uint64_t)v * d) >> 32);                   /* near 2^29 */
    int32_t c = (int32_t)((1u << 29) - e);                              /* relative error in Q29 */
    return v + (uint32_t)((int32_t)(((int64_t)(v >> 1) * c) >> 32) * 16);
}

/**
 * num / den in Q31, with |num| <= den and den > 0. Saturated below 1
 */
static inline int32_t tns_div31(int32_t num, int32_t den)
{
    int sh = __builtin_clz(den) - 1;
    int32_t q = (int32_t)(((int64_t)(int32_t)((uint32_t)num << sh) * tns_inv((uint32_t)den << sh)) >> 32);    /* Q29 */
    return q >= 1 << 29 ? INT32_MAX : q <= -(1 << 29) ? -INT32_MAX : (int32_t)((uint32_t)q << 2);
}

/**
 * Autocorrelation of the n values of y at the lags k to k+3. y is followed by
 * zeros up to n + 12
 */
static inline void autocorr_4_fx(const int16_t *y, int n, int k, int32_t c[4])
{
    int32_t c0 = 0, c1 = 0, c2 = 0, c3 = 0, a;
    const int16_t *b = y + k, *end = y + n;
    int32_t b0 = b[0], b1 = b[1], b2 = b[2], b3;

    for ( ; b < end; y += 4, b += 4) {
        a = y[0], b3 = b[3];
        c0 += a * b0, c1 += a * b1, c2 += a * b2, c3 += a * b3;
        a = y[1], b0 = b[4];
        c0 += a * b1, c1 += a * b2, c2 += a * b3, c3 += a * b0;
        a = y[2], b1 = b[5];
        c0 += a * b2, c1 += a * b3, c2 += a * b0, c3 += a * b1;
        a = y[3], b2 = b[6];
        c0 += a * b3, c1 += a * b0, c2 += a * b1, c3 += a * b2;
    }

    c[0] = c0, c[1] = c1, c[2] = c2, c[3] = c3;
}

/**
 * Normalized autocorrelation: the mean over the 3 subdivisions of the
 * autocorrelation divided by the energy, times the lag window, in Q30
 * (r[0] = 1). The lags are 0 when a subdivision is null.
 */
static bool autocorr_fx(const int32_t *x, const uint8_t *len, int32_t r[9], uint32_t *mag)
{
    /* lag_window[k] / 3 in Q31 */
    static const int32_t window[9] = {
        715827883, 714416276, 710198187, 703223244, 693573360,
        681361235, 666725621, 649836062, 630875698 };

#if !LC3_XTENSA_SIMD
    int16_t y[76 + 12];     /* a subdivision and zeros: the lags are read 4 by 4 */
#endif

    for (int k = 0; k < 9; k++)
        r[k] = 0;

    for (int s = 0; s < 3; s++) {
        int n = len[s];

#if LC3_XTENSA_SIMD
        int32_t cx[9];
        *mag |= xt_tns_autocorr(x, n, cx);
        int32_t e = cx[0];
        x += n;
#else
        /* 12 bits and the sign: the sum of 76 products holds in 32 bits */
        uint32_t t = 0;
        for (int i = 0; i < n; i++)
            t |= (uint32_t)(x[i] ^ (x[i] >> 31));
        *mag |= t;
        int sh = t >> 12 ? 20 - __builtin_clz(t) : 0;
        int32_t rnd = sh ? 1 << (sh - 1) : 0, e = 0;
        for (int i = 0; i < n; i++) {
            int32_t v = (x[i] + rnd) >> sh;
            y[i] = v;
            e += v * v;
        }
        for (int i = n; i < n + 12; i++)
            y[i] = 0;
        x += n;
#endif

        if (!e) {
            for (int k = 1; k < 9; k++)
                r[k] = 0;
            r[0] = 1 << 30;
            return s == 2;
        }

        int e_sh = __builtin_clz(e) - 1;
        uint32_t inv = tns_inv((uint32_t)e << e_sh);

        for (int k = 1; k < 9; k += 4) {
#if LC3_XTENSA_SIMD
            const int32_t *c = cx + k;
#else
            int32_t c[4];
            autocorr_4_fx(y, n, k, c);
#endif
            for (int i = 0; i < 4; i++) {
                int32_t q = (int32_t)(((int64_t)(int32_t)((uint32_t)c[i] << e_sh) * inv) >> 32);   /* Q29 */
                r[k+i] += tns_mulh(q, window[k+i]) * 4;
            }
        }
    }

    r[0] = 1 << 30;
    return true;
}

/**
 * Reflection coefficients of the autocorrelation r (Q30, overwritten), in Q31
 * (Schur recursion: every value stays within r[0]).
 * return          The normalized prediction error in Q30, the inverse of the
 *                 prediction gain
 */
static int32_t reflection_fx(int32_t r[9], int32_t rc[8])
{
#if LC3_XTENSA_SIMD
    return lc3_xt_reflection(r, rc);
#else
    int32_t v[9];
    int m;

    for (int k = 0; k < 9; k++)
        v[k] = r[k];

    /* v[0 ..]: backward error, r[1 ..]: forward error, of the order m */
    for (m = 0; m < 8 && v[0] > 0; m++) {
        int32_t k = rc[m] = tns_div31(-r[m+1], v[0]);

        for (int i = m+1; i < 9; i++) {
            int32_t fi = r[i], bi = v[i-m-1];
            v[i-m-1] = bi + tns_mul31(k, fi);
            r[i] = fi + tns_mul31(k, bi);
        }
    }

    for (int i = m; i < 8; i++)
        rc[i] = 0;
    return v[0];
#endif
}

/**
 * LPC weighting of the filter given by its reflection coefficients
 * (lpc_weighting() and lpc_reflection()). The prediction gain is below 2, which
 * keeps the LPC coefficients below 8: they are in Q27.
 * err             Normalized prediction error, Q30, over a half
 * (not inlined: the only part of the analysis left in flash, low bitrates only)
 */
static __attribute__((noinline)) void weight_reflection_fx(int32_t err, int32_t rc[8])
{
    int32_t a[8], b[8];

    for (int m = 0; m < 8; m++) {
        for (int i = 0; i < m; i++)
            b[i] = a[i] + tns_mul31(rc[m], a[m-1-i]);
        for (int i = 0; i < m; i++)
            a[i] = b[i];
        a[m] = rc[m] >> 4;
    }

    /* gamma = 1 - 0.3 (2 - gain) = 0.4 + 0.3 gain, in Q31 */
    int32_t gamma = 858993459 + tns_mulh(644245094, (int32_t)(tns_inv((uint32_t)err << 1) >> 1)) * 8;
    int32_t g = gamma;
    for (int i = 0; i < 8; i++, g = tns_mul31(g, gamma))
        a[i] = tns_mul31(a[i], g);

    for (int m = 7; m >= 0; m--) {
        int32_t k = a[m];
        k = rc[m] = k >= 1 << 27 ? INT32_MAX : k <= -(1 << 27) ? -INT32_MAX : (int32_t)((uint32_t)k << 4);

        int32_t e = (1 << 30) - tns_mulh(k, k);     /* 1 - k^2 in Q30 */
        if (m == 0 || e <= 0)
            continue;
        int sh = __builtin_clz(e) - 1;
        uint32_t inv = tns_inv((uint32_t)e << sh);  /* 1 / e = inv 2^(sh - 31) with e in Q30 */
        for (int i = 0; i < m; i++) {
            int64_t t = (int64_t)(a[i] - tns_mul31(k, a[m-1-i])) * inv;
            b[i] = (int32_t)(t >> (31 - sh > 0 ? 31 - sh : 0));
        }
        for (int i = 0; i < m; i++)
            a[i] = b[i];
    }
}

/**
 * Quantization of the reflection coefficients, see quantize_rc()
 * return          The order, 0 when all are null
 */
static int quantize_rc_fx(const int32_t rc[8], int rc_q[8])
{
    static const int16_t q_thr[] = {
        0x0bcf, 0x2307, 0x390e, 0x4d23, 0x5e98, 0x6cd4, 0x775b, 0x7dd2 };
    int order = 0;

    for (int i = 0; i < 8; i++) {
        int32_t a = LC3_ABS(rc[i]);
        int q = 0;
        while (q < 8 && a >= (int32_t)q_thr[q] << 16)
            q++;
        rc_q[i] = rc[i] < 0 ? -q : q;
        if (q)
            order = i + 1;
    }

    return order;
}

/**
 * Right shift (left when negative) that brings the largest coefficient between
 * 2^22 and 2^23: each of the 8 stages of the lattice at most doubles its values,
 * and the truncation of its products stays far below the coefficients of quiet
 * frames
 */
static int headroom_shift_fx(const int32_t *x, int n)
{
#if LC3_XTENSA_SIMD
    uint32_t t = lc3_xt_magnitude_s32(x, n);
#else
    uint32_t t = 0;
    for (int i = 0; i < n; i++)
        t |= (uint32_t)(x[i] ^ (x[i] >> 31));
#endif
    return t ? 9 - __builtin_clz(t) : 0;
}

/**
 * Forward filtering of n coefficients by m quantized reflection coefficients
 * s               State of the lattice, shared by the 2 filters of a frame (null
 *                 for the first one, so are the stages it does not use)
 */
static void forward_filtering_fx(int32_t *x, int n, const int *rc_q, int m, int32_t s[8], int sh)
{
    static const int16_t q_inv[] = {
        0x0000, 0x1785, 0x2e3d, 0x4362,
        0x563c, 0x6625, 0x7295, 0x7b1d, 0x7f74,
    };

    int32_t rc[8] = { 0 };
    for (int k = 0; k < m; k++) {
        int32_t v = (int32_t)q_inv[LC3_ABS(rc_q[k])] << 16;
        rc[k] = rc_q[k] < 0 ? -v : v;
    }

#if LC3_XTENSA_SIMD
    xt_tns_forward_filtering(x, n, rc, m, s, sh);
#else
    /* always the 8 stages, on registers: a null coefficient only delays its state */
    int32_t s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
    int32_t s4 = s[4], s5 = s[5], s6 = s[6], s7 = s[7];
    int32_t r0 = rc[0], r1 = rc[1], r2 = rc[2], r3 = rc[3];
    int32_t r4 = rc[4], r5 = rc[5], r6 = rc[6], r7 = rc[7];

    int shr = sh > 0 ? sh : 0, shl = sh < 0 ? -sh : 0;
    int32_t rnd = shl ? 1 << (shl - 1) : 0, lim = INT32_MAX >> shr;

    for (int32_t *xe = x + n; x < xe; x++) {
        int32_t xi = (int32_t)((uint32_t)(*x >> shr) << shl), u = xi, v;

        #define STAGE(s, r) \
            v = s + tns_mul31(r, xi), xi += tns_mul31(r, s), s = u, u = v

        STAGE(s0, r0); STAGE(s1, r1); STAGE(s2, r2); STAGE(s3, r3);
        STAGE(s4, r4); STAGE(s5, r5); STAGE(s6, r6);
        xi += tns_mul31(r7, s7), s7 = u;

        #undef STAGE

        *x = xi > lim ? INT32_MAX : xi < -lim ? -INT32_MAX :
            (int32_t)((uint32_t)((xi + rnd) >> shl) << shr);
    }

    s[0] = s0, s[1] = s1, s[2] = s2, s[3] = s3;
    s[4] = s4, s[5] = s5, s[6] = s6, s[7] = s7;
#endif
    for (int k = m; k < 8; k++)
        s[k] = 0;
}
