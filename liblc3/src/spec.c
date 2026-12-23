/* Modified by cataphract, 2026: integer spectrum analysis and coding for the fast encoder; integer spectrum decoding for the fast decoder. */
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

#include "spec.h"
#include "bits.h"
#include "tables.h"
#include "tables_fx.h"
#if LC3_S3_VECTOR
#include "dec.h"
#endif


/* ----------------------------------------------------------------------------
 *  Global Gain / Quantization
 * -------------------------------------------------------------------------- */

/**
 * Resolve quantized gain index offset
 * sr, nbytes      Samplerate and size of the frame
 * return          Gain index offset
 */
static int resolve_gain_offset(enum lc3_srate sr, int nbytes)
{
    int sr_ind = lc3_hr(sr) ? 4 + (sr - LC3_SRATE_48K_HR) : sr;

    int g_off = (nbytes * 8) / (10 * (1 + sr_ind));
    return LC3_MIN(sr >= LC3_SRATE_96K_HR ? 181 : 255,
        105 + 5*(1 + sr_ind) + LC3_MIN(g_off, 115));
}

/**
 * Unquantize gain
 * g_int           Quantization gain value
 * return          Unquantized gain value
 */
static float unquantize_gain(int g_int)
{
    /* Unquantization gain table :
     * G[i] = 10 ^ (i / 28) , i = [0..27] */

    static const float iq_table[] = {
        1.00000000e+00, 1.08571112e+00, 1.17876863e+00, 1.27980221e+00,
        1.38949549e+00, 1.50859071e+00, 1.63789371e+00, 1.77827941e+00,
        1.93069773e+00, 2.09617999e+00, 2.27584593e+00, 2.47091123e+00,
        2.68269580e+00, 2.91263265e+00, 3.16227766e+00, 3.43332002e+00,
        3.72759372e+00, 4.04708995e+00, 4.39397056e+00, 4.77058270e+00,
        5.17947468e+00, 5.62341325e+00, 6.10540230e+00, 6.62870316e+00,
        7.19685673e+00, 7.81370738e+00, 8.48342898e+00, 9.21055318e+00
    };

    float g = 1.f;

    for ( ; g_int <   0; g_int += 28, g *= 0.1f);
    for ( ; g_int >= 28; g_int -= 28, g *= 10.f);

    return g * iq_table[g_int];
}

/**
 * Global Gain Estimation
 * dt, sr          Duration and samplerate of the frame
 * x               Spectral coefficients
 * nbytes          Size of the frame
 * nbits_budget    Number of bits available coding the spectrum
 * nbits_off       Offset on the available bits, temporarily smoothed
 * g_off           Gain index offset
 * reset_off       Return True when the nbits_off must be reset
 * g_min           Return lower bound of quantized gain value
 * return          The quantized gain value
 */
LC3_HOT static int estimate_gain(
    enum lc3_dt dt, enum lc3_srate sr, const float *x,
    int nbytes, int nbits_budget, float nbits_off, int g_off,
    bool *reset_off, int *g_min)
{
    int n4 = lc3_ne(dt, sr) / 4;
    union { float f; int32_t q16; } e[LC3_MAX_NE / 4];

    /* --- Signal adaptative noise floor --- */

    int reg_bits = 0;
    float low_bits = 0;

    if (lc3_hr(sr)) {
        int reg_c = (const int [LC3_NUM_DT][LC3_NUM_SRATE - LC3_SRATE_48K_HR]){
            [LC3_DT_2M5] = { -6, -6 },
            [LC3_DT_5M ] = {  0,  0 },
            [LC3_DT_10M] = {  2,  5 }
        }[dt][sr - LC3_SRATE_48K_HR];

        reg_bits = (8*nbytes * 4) / (125 * (1 + dt));
        reg_bits = LC3_CLIP(reg_bits + reg_c, 6, 23);

        float m0 = 1e-5f, m1 = 1e-5f, k = 0;

        for (int i = 0; i < n4; i++) {
            m0 += fabsf(x[4*i + 0]),  m1 += fabsf(x[4*i + 0]) * k++;
            m0 += fabsf(x[4*i + 1]),  m1 += fabsf(x[4*i + 1]) * k++;
            m0 += fabsf(x[4*i + 2]),  m1 += fabsf(x[4*i + 2]) * k++;
            m0 += fabsf(x[4*i + 3]),  m1 += fabsf(x[4*i + 3]) * k++;
        }

        int m = roundf((1.6f * m0) / ((1 + dt) * m1));
        low_bits = 8 - LC3_MIN(m, 8);
    }

    /* --- Energy (dB) by 4 MDCT blocks --- */

    float x2_max = 0;

    for (int i = 0; i < n4; i++) {
        float x0 = x[4*i + 0] * x[4*i + 0];
        float x1 = x[4*i + 1] * x[4*i + 1];
        float x2 = x[4*i + 2] * x[4*i + 2];
        float x3 = x[4*i + 3] * x[4*i + 3];

        x2_max = fmaxf(x2_max, x0);
        x2_max = fmaxf(x2_max, x1);
        x2_max = fmaxf(x2_max, x2);
        x2_max = fmaxf(x2_max, x3);

        e[i].f = x0 + x1 + x2 + x3;
    }

    float x_max = sqrtf(x2_max);
    float nf = lc3_hr(sr) ?
        lc3_ldexpf(x_max, -reg_bits) * lc3_exp2f(-low_bits) : 0;

    for (int i = 0; i < n4; i++)
        e[i].q16 = lc3_db_q16(fmaxf(e[i].f + nf, 1e-10f));

    /* --- Determine gain index --- */

    int nbits = nbits_budget + nbits_off + 0.5f;
    int g_int = 255 - g_off;

    const int k_20_28 = 20.f/28 * 0x1p16f + 0.5f;
    const int k_2u7 = 2.7f * 0x1p16f + 0.5f;
    const int k_1u4 = 1.4f * 0x1p16f + 0.5f;

    for (int i = 128, j, j0 = n4-1, j1 ; i > 0; i >>= 1) {
        int gn = (g_int - i) * k_20_28;
        int v = 0;

        for (j = j0; j >= 0 && e[j].q16 < gn; j--);

        for (j1 = j; j >= 0; j--) {
            int e_diff = e[j].q16 - gn;

            v += e_diff < 0 ? k_2u7 :
                 e_diff < 43 << 16 ?   e_diff + ( 7 << 16)
                                   : 2*e_diff - (36 << 16);
        }

        if (v > nbits * k_1u4)
            j0 = j1;
        else
            g_int = g_int - i;
    }

    /* --- Limit gain index --- */

    float x_lim = lc3_hr(sr) ? 0x7fffp8f : 0x7fffp0f;

    *g_min = 255 - g_off;
    for (int i = 128 ; i > 0; i >>= 1)
        if (x_lim * unquantize_gain(*g_min - i) > x_max)
            *g_min -= i;

    *reset_off = g_int < *g_min || x_max == 0;
    if (*reset_off)
        g_int = *g_min;

    return g_int;
}

/**
 * Global Gain Adjustment
 * dt, sr          Duration and samplerate of the frame
 * g_idx           The estimated quantized gain index
 * nbits           Computed number of bits coding the spectrum
 * nbits_budget    Number of bits available for coding the spectrum
 * g_idx_min       Minimum gain index value
 * return          Gain adjust value (-1 to 2)
 */
LC3_HOT static int adjust_gain(
    enum lc3_dt dt, enum lc3_srate sr,
    int g_idx, int nbits, int nbits_budget, int g_idx_min)
{
    /* --- Compute delta threshold --- */

    const int *t = (const int [LC3_NUM_SRATE][3]){
        {  80,  500,  850 }, { 230, 1025, 1700 }, { 380, 1550, 2550 },
        { 530, 2075, 3400 }, { 680, 2600, 4250 },
        { 680, 2600, 4250 }, { 830, 3125, 5100 }
    }[sr];

    int delta, den = 48;

    if (nbits < t[0]) {
        delta = 3*(nbits + 48);

    } else if (nbits < t[1]) {
        int n0 = 3*(t[0] + 48), range = t[1] - t[0];
        delta = n0 * range + (nbits - t[0]) * (t[1] - n0);
        den *= range;

    } else {
        delta = LC3_MIN(nbits, t[2]);
    }

    delta = (delta + den/2) / den;

    /* --- Adjust gain --- */

    if (lc3_hr(sr) && nbits > nbits_budget) {
        int factor = 1 + (dt <= LC3_DT_5M) +
            (dt <= LC3_DT_2M5) * (1 + (nbits >= 520));

        int g_incr = factor + (factor * (nbits - nbits_budget)) / delta;
        return LC3_MIN(g_idx + g_incr, 255) - g_idx;
    }

    if (!lc3_hr(sr) && nbits < nbits_budget - (delta + 2))
        return -(g_idx > g_idx_min);

    if (!lc3_hr(sr) && nbits > nbits_budget)
        return (g_idx < 255) + (g_idx < 254 && nbits >= nbits_budget + delta);

    return 0;
}

/**
 * Spectrum quantization
 * dt, sr          Duration and samplerate of the frame
 * g_int           Quantization gain value
 * x               Spectral coefficients, scaled as output
 * n               Return count of significants
 */
LC3_HOT static void quantize(
    enum lc3_dt dt, enum lc3_srate sr, int g_int, float *x, int *n)
{
    float g_inv = unquantize_gain(-g_int);
    int ne = lc3_ne(dt, sr);

    *n = ne;

    for (int i = 0; i < ne; i += 2) {
        float xq_min = lc3_hr(sr) ? 0.5f : 10.f/16;

        x[i+0] *= g_inv;
        x[i+1] *= g_inv;

        *n = fabsf(x[i+0]) >= xq_min ||
             fabsf(x[i+1]) >= xq_min   ? ne : *n - 2;
    }
}

/**
 * Spectrum quantization inverse
 * dt, sr          Duration and samplerate of the frame
 * g_int           Quantization gain value
 * x, nq           Spectral quantized, and count of significants
 * return          Unquantized gain value
 */
LC3_HOT static float unquantize(
    enum lc3_dt dt, enum lc3_srate sr,
    int g_int, float *x, int nq)
{
    float g = unquantize_gain(g_int);
    int i, ne = lc3_ne(dt, sr);

    for (i = 0; i < nq; i++)
        x[i] = x[i] * g;

    for ( ; i < ne; i++)
        x[i] = 0;

    return g;
}


/* ----------------------------------------------------------------------------
 *  Spectrum coding
 * -------------------------------------------------------------------------- */

/**
 * Resolve High-bitrate and LSB modes according size of the frame
 * sr, nbytes      Samplerate and size of the frame
 * p_lsb_mode      True when LSB mode allowed, when not NULL
 * return          True when High-Rate mode enabled
 */
static bool resolve_modes(enum lc3_srate sr, int nbytes, bool *p_lsb_mode)
{
    int sr_ind = lc3_hr(sr) ? 4 + (sr - LC3_SRATE_48K_HR) : sr;

    if (p_lsb_mode)
      *p_lsb_mode = (nbytes >= 20 * (3 + sr_ind)) && (sr < LC3_SRATE_96K_HR);

    return (nbytes > 20 * (1 + sr_ind)) && (sr < LC3_SRATE_96K_HR);
}

/**
 * Bit consumption
 * dt, sr, nbytes  Duration, samplerate and size of the frame
 * x               Spectral quantized coefficients
 * n               Count of significant coefficients, updated on truncation
 * nbits_budget    Truncate to stay in budget, when not zero
 * p_lsb_mode      Return True when LSB's are not AC coded, or NULL
 * return          The number of bits coding the spectrum
 */
LC3_HOT static int compute_nbits(
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    const float *x, int *n, int nbits_budget, bool *p_lsb_mode)
{
    bool lsb_mode, high_rate = resolve_modes(sr, nbytes, &lsb_mode);
    int ne = lc3_ne(dt, sr);

    /* --- Loop on quantized coefficients --- */

    int nbits = 0, nbits_lsb = 0;
    uint8_t state = 0;

    int nbits_end = 0;
    int n_end = 0;

    nbits_budget = nbits_budget ? nbits_budget * 2048 : INT_MAX;

    for (int i = 0, h = 0; h < 2; h++) {
        const uint8_t (*lut_coeff)[4] = lc3_spectrum_lookup[high_rate][h];

        for ( ; i < LC3_MIN(*n, (ne + 2) >> (1 - h))
                && nbits <= nbits_budget; i += 2) {

            float xq_off = lc3_hr(sr) ? 0.5f : 6.f/16;
            uint32_t a = fabsf(x[i+0]) + xq_off;
            uint32_t b = fabsf(x[i+1]) + xq_off;

            const uint8_t *lut = lut_coeff[state];

            /* --- Sign values --- */

            int s = (a != 0) + (b != 0);
            nbits += s * 2048;

            /* --- LSB values Reduce to 2*2 bits MSB values ---
             * Reduce to 2x2 bits MSB values. The LSB's pair are arithmetic
             * coded with an escape code followed by 1 bit for each values.
             * The LSB mode does not arthmetic code the first LSB,
             * add the sign of the LSB when one of pair was at value 1 */

            uint32_t m = (a | b) >> 2;
            unsigned k = 0;

            if (m) {

                if (lsb_mode) {
                    nbits += lc3_spectrum_bits[lut[k++]][16] - 2*2048;
                    nbits_lsb += 2 + (a == 1) + (b == 1);
                }

                for (m >>= lsb_mode; m; m >>= 1, k++)
                    nbits += lc3_spectrum_bits[lut[LC3_MIN(k, 3)]][16];

                nbits += k * 2*2048;
                a >>= k;
                b >>= k;

                k = LC3_MIN(k, 3);
            }

            /* --- MSB values --- */

            nbits += lc3_spectrum_bits[lut[k]][a + 4*b];

            /* --- Update state --- */

            if (s && nbits <= nbits_budget) {
                n_end = i + 2;
                nbits_end = nbits;
            }

            state = (state << 4) + (k > 1 ? 12 + k : 1 + (a + b) * (k + 1));
        }
    }

    /* --- Return --- */

    *n = n_end;

    if (p_lsb_mode)
        *p_lsb_mode = lsb_mode &&
            nbits_end + nbits_lsb * 2048 > nbits_budget;

    if (nbits_budget >= INT_MAX)
        nbits_end += nbits_lsb * 2048;

    return (nbits_end + 2047) / 2048;
}

/**
 * Put quantized spectrum
 * bits            Bitstream context
 * dt, sr, nbytes  Duration, samplerate and size of the frame
 * x               Spectral quantized coefficients
 * nq, lsb_mode    Count of significants, and LSB discard indication
 */
LC3_HOT static void put_quantized(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    const float *x, int nq, bool lsb_mode)
{
    bool high_rate = resolve_modes(sr, nbytes, NULL);
    int ne = lc3_ne(dt, sr);

    /* --- Loop on quantized coefficients --- */

    uint8_t state = 0;

    for (int i = 0, h = 0; h < 2; h++) {
        const uint8_t (*lut_coeff)[4] = lc3_spectrum_lookup[high_rate][h];

        for ( ; i < LC3_MIN(nq, (ne + 2) >> (1 - h)); i += 2) {

            float xq_off = lc3_hr(sr) ? 0.5f : 6.f/16;
            uint32_t a = fabsf(x[i+0]) + xq_off;
            uint32_t b = fabsf(x[i+1]) + xq_off;

            const uint8_t *lut = lut_coeff[state];

            /* --- LSB values Reduce to 2*2 bits MSB values ---
             * Reduce to 2x2 bits MSB values. The LSB's pair are arithmetic
             * coded with an escape code and 1 bits for each values.
             * The LSB mode discard the first LSB (at this step) */

            uint32_t m = (a | b) >> 2;
            unsigned k = 0, shr = 0;

            if (m) {

                if (lsb_mode)
                    lc3_put_symbol(bits,
                        lc3_spectrum_models + lut[k++], 16);

                for (m >>= lsb_mode; m; m >>= 1, k++) {
                    lc3_put_bit(bits, (a >> k) & 1);
                    lc3_put_bit(bits, (b >> k) & 1);
                    lc3_put_symbol(bits,
                        lc3_spectrum_models + lut[LC3_MIN(k, 3)], 16);
                }

                a >>= lsb_mode;
                b >>= lsb_mode;

                shr = k - lsb_mode;
                k = LC3_MIN(k, 3);
            }

            /* --- Sign values --- */

            if (a) lc3_put_bit(bits, x[i+0] < 0);
            if (b) lc3_put_bit(bits, x[i+1] < 0);

            /* --- MSB values --- */

            a >>= shr;
            b >>= shr;

            lc3_put_symbol(bits, lc3_spectrum_models + lut[k], a + 4*b);

            /* --- Update state --- */

            state = (state << 4) + (k > 1 ? 12 + k : 1 + (a + b) * (k + 1));
        }
    }
}

/**
 * Get quantized spectrum
 * bits            Bitstream context
 * dt, sr, nbytes  Duration, samplerate and size of the frame
 * nq, lsb_mode    Count of significants, and LSB discard indication
 * x               Return `nq` spectral quantized coefficients
 * nf_seed         Return the noise factor seed associated
 * return          0: Ok  -1: Invalid bitstream data
 */
LC3_HOT static int get_quantized(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    int nq, bool lsb_mode, float *x, uint16_t *nf_seed)
{
    bool high_rate = resolve_modes(sr, nbytes, NULL);
    int ne = lc3_ne(dt, sr);

    *nf_seed = 0;

    /* --- Loop on quantized coefficients --- */

    uint8_t state = 0;

    for (int i = 0, h = 0; h < 2; h++) {
        const uint8_t (*lut_coeff)[4] = lc3_spectrum_lookup[high_rate][h];

        for ( ; i < LC3_MIN(nq, (ne + 2) >> (1 - h)); i += 2) {

            const uint8_t *lut = lut_coeff[state];
            int max_shl = lc3_hr(sr) ? 22 : 14;

            /* --- LSB values ---
             * Until the symbol read indicates the escape value 16,
             * read an LSB bit for each values.
             * The LSB mode discard the first LSB (at this step) */

            int u = 0, v = 0;
            int k = 0, shl = 0;

            unsigned s = lc3_get_symbol(bits, lc3_spectrum_models + lut[k]);

            if (lsb_mode && s >= 16) {
                s = lc3_get_symbol(bits, lc3_spectrum_models + lut[++k]);
                shl++;
            }

            for ( ; s >= 16 && shl < max_shl; shl++) {
                u |= lc3_get_bit(bits) << shl;
                v |= lc3_get_bit(bits) << shl;

                k += (k < 3);
                s  = lc3_get_symbol(bits, lc3_spectrum_models + lut[k]);
            }

            if (s >= 16)
                return -1;

            /* --- MSB & sign values --- */

            int a = s % 4;
            int b = s / 4;

            u |= a << shl;
            v |= b << shl;

            x[i+0] = u && lc3_get_bit(bits) ? -u : u;
            x[i+1] = v && lc3_get_bit(bits) ? -v : v;

            *nf_seed = (*nf_seed + (u & 0x7fff) * (i  )
                                 + (v & 0x7fff) * (i+1)) & 0xffff;

            /* --- Update state --- */

            state = (state << 4) + (k > 1 ? 12 + k : 1 + (a + b) * (k + 1));
        }
    }

    return 0;
}

/**
 * Put residual bits of quantization
 * bits            Bitstream context
 * nbits           Maximum number of bits to output
 * hrmode          High-Resolution mode
 * x, n            Spectral quantized, and count of significants
 */
LC3_HOT static void put_residual(lc3_bits_t *bits,
    int nbits, bool hrmode, float *x, int n)
{
    float xq_lim = hrmode ? 0.5f : 10.f/16;
    float xq_off = xq_lim / 2;

    for (int iter = 0; iter < (hrmode ? 20 : 1) && nbits > 0; iter++) {
        for (int i = 0; i < n && nbits > 0; i++) {

            float xr = fabsf(x[i]);
            if (xr < xq_lim)
                continue;

            bool b = (xr - truncf(xr) < xq_lim) ^ (x[i] < 0);
            lc3_put_bit(bits, b);
            nbits--;

            x[i] += b ? -xq_off : xq_off;
        }

        xq_off *= xq_lim;
    }
}

/**
 * Get residual bits of quantization
 * bits            Bitstream context
 * nbits           Maximum number of bits to output
 * hrmode          High-Resolution mode
 * x, nq           Spectral quantized, and count of significants
 */
LC3_HOT static void get_residual(lc3_bits_t *bits,
    int nbits, bool hrmode, float *x, int n)
{
    float xq_off_1 = hrmode ? 0.25f : 5.f/16;
    float xq_off_2 = hrmode ? 0.25f : 3.f/16;

    for (int iter = 0; iter < (hrmode ? 20 : 1) && nbits > 0; iter++) {
        for (int i = 0; i < n && nbits > 0; i++) {

            if (x[i] == 0)
              continue;

            if (lc3_get_bit(bits) == 0)
                x[i] -= x[i] < 0 ? xq_off_1 : xq_off_2;
            else
                x[i] += x[i] > 0 ? xq_off_1 : xq_off_2;

            nbits--;
        }

        xq_off_1 *= 0.5f;
        xq_off_2 *= 0.5f;
    }
}

/**
 * Put LSB values of quantized spectrum values
 * bits            Bitstream context
 * nbits           Maximum number of bits to output
 * hrmode          High-Resolution mode
 * x, n            Spectral quantized, and count of significants
 */
LC3_HOT static void put_lsb(lc3_bits_t *bits,
    int nbits, bool hrmode, const float *x, int n)
{
    for (int i = 0; i < n && nbits > 0; i += 2) {

        float xq_off = hrmode ? 0.5f : 6.f/16;
        uint32_t a = fabsf(x[i+0]) + xq_off;
        uint32_t b = fabsf(x[i+1]) + xq_off;

        if ((a | b) >> 2 == 0)
            continue;

        if (nbits-- > 0)
            lc3_put_bit(bits, a & 1);

        if (a == 1 && nbits-- > 0)
            lc3_put_bit(bits, x[i+0] < 0);

        if (nbits-- > 0)
            lc3_put_bit(bits, b & 1);

        if (b == 1 && nbits-- > 0)
            lc3_put_bit(bits, x[i+1] < 0);
    }
}

/**
 * Get LSB values of quantized spectrum values
 * bits            Bitstream context
 * nbits           Maximum number of bits to output
 * x, nq           Spectral quantized, and count of significants
 * nf_seed         Update the noise factor seed according
 */
LC3_HOT static void get_lsb(lc3_bits_t *bits,
    int nbits, float *x, int nq, uint16_t *nf_seed)
{
    for (int i = 0; i < nq && nbits > 0; i += 2) {

        float a = fabsf(x[i]), b = fabsf(x[i+1]);

        if (fmaxf(a, b) < 4)
            continue;

        if (nbits-- > 0 && lc3_get_bit(bits)) {
            if (a) {
                x[i] += x[i] < 0 ? -1 : 1;
                *nf_seed = (*nf_seed + i) & 0xffff;
            } else if (nbits-- > 0) {
                x[i] = lc3_get_bit(bits) ? -1 : 1;
                *nf_seed = (*nf_seed + i) & 0xffff;
            }
        }

        if (nbits-- > 0 && lc3_get_bit(bits)) {
            if (b) {
                x[i+1] += x[i+1] < 0 ? -1 : 1;
                *nf_seed = (*nf_seed + i+1) & 0xffff;
            } else if (nbits-- > 0) {
                x[i+1] = lc3_get_bit(bits) ? -1 : 1;
                *nf_seed = (*nf_seed + i+1) & 0xffff;
            }
        }
    }
}


/* ----------------------------------------------------------------------------
 *  Noise coding
 * -------------------------------------------------------------------------- */

/**
 * Estimate noise level
 * dt, bw          Duration and bandwidth of the frame
 * hrmode          High-Resolution mode
 * x, n            Spectral quantized, and count of significants
 * return          Noise factor (0 to 7)
 */
LC3_HOT static int estimate_noise(
    enum lc3_dt dt, enum lc3_bandwidth bw, bool hrmode, const float *x, int n)
{
    int bw_stop = lc3_ne(dt, (enum lc3_srate)LC3_MIN(bw, LC3_BANDWIDTH_FB));
    int w = 1 + (dt >= LC3_DT_7M5) + (dt>= LC3_DT_10M);

    float xq_lim = hrmode ? 0.5f : 10.f/16;
    float sum = 0;
    int i, ns = 0, z = 0;

    for (i = 6 * (1 + dt) - w; i < LC3_MIN(n, bw_stop); i++) {
        z = fabsf(x[i]) < xq_lim ? z + 1 : 0;
        if (z > 2*w)
            sum += fabsf(x[i - w]), ns++;
    }

    for ( ; i < bw_stop + w; i++)
        if (++z > 2*w)
            sum += fabsf(x[i - w]), ns++;

    int nf = ns ? 8 - (int)((16 * sum) / ns + 0.5f) : 8;

    return LC3_CLIP(nf, 0, 7);
}

/**
 * Noise filling
 * dt, bw          Duration and bandwidth of the frame
 * nf, nf_seed     The noise factor and pseudo-random seed
 * g               Quantization gain
 * x, nq           Spectral quantized, and count of significants
 */
LC3_HOT static void fill_noise(enum lc3_dt dt, enum lc3_bandwidth bw,
    int nf, uint16_t nf_seed, float g, float *x, int nq)
{
    int bw_stop = lc3_ne(dt, (enum lc3_srate)LC3_MIN(bw, LC3_BANDWIDTH_FB));
    int w = 1 + (dt >= LC3_DT_7M5) + (dt>= LC3_DT_10M);

    float s = g * (float)(8 - nf) / 16;
    int i, z = 0;

    for (i = 6 * (1 + dt) - w; i < LC3_MIN(nq, bw_stop); i++) {
        if (x[i]) {
            z = 0;
        } else if (++z > 2*w) {
            nf_seed = (13849 + nf_seed*31821) & 0xffff;
            x[i - w] = nf_seed & 0x8000 ? -s : s;
        }
    }

    /* beyond nq all values are zero: noise from the sample that makes
     * the run longer than 2 w */

    for (i = LC3_MAX(i, i + 2*w - z); i < bw_stop + w; i++) {
        nf_seed = (13849 + nf_seed*31821) & 0xffff;
        x[i - w] = nf_seed & 0x8000 ? -s : s;
    }
}

/**
 * Put noise factor
 * bits            Bitstream context
 * nf              Noise factor (0 to 7)
 */
static void put_noise_factor(lc3_bits_t *bits, int nf)
{
    lc3_put_bits(bits, nf, 3);
}

/**
 * Get noise factor
 * bits            Bitstream context
 * return          Noise factor (0 to 7)
 */
static int get_noise_factor(lc3_bits_t *bits)
{
    return lc3_get_bits(bits, 3);
}


/* ----------------------------------------------------------------------------
 *  Encoding
 * -------------------------------------------------------------------------- */

/**
 * Bit consumption of the number of coded coefficients
 * dt, sr, nbytes  Duration, samplerate and size of the frame
 * return          Bit consumpution of the number of coded coefficients
 */
static int get_nbits_nq(enum lc3_dt dt, enum lc3_srate sr)
{
    int ne = lc3_ne(dt, sr);
    return 4 + (ne > 32) + (ne > 64) + (ne > 128) + (ne > 256) + (ne > 512);
}

/**
 * Bit consumption of the arithmetic coder
 * dt, sr, nbytes  Duration, samplerate and size of the frame
 * return          Bit consumption of bitstream data
 */
static int get_nbits_ac(enum lc3_dt dt, enum lc3_srate sr, int nbytes)
{
    return get_nbits_nq(dt, sr) +
        3 + lc3_hr(sr) + LC3_MIN((nbytes-1) / 160, 2);
}

/**
 * Spectrum analysis
 */
void lc3_spec_analyze(
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    bool pitch, const lc3_tns_data_t *tns,
    struct lc3_spec_analysis *spec,
    float *x, struct lc3_spec_side *side)
{
    bool reset_off;

    /* --- Bit budget --- */

    const int nbits_gain = 8;
    const int nbits_nf = 3;

    int nbits_budget = 8*nbytes - get_nbits_ac(dt, sr, nbytes) -
        lc3_bwdet_get_nbits(sr) - lc3_ltpf_get_nbits(pitch) -
        lc3_sns_get_nbits() - lc3_tns_get_nbits(tns) - nbits_gain - nbits_nf;

    /* --- Global gain --- */

    float nbits_off = spec->nbits_off + spec->nbits_spare;
    nbits_off = fminf(fmaxf(nbits_off, -40), 40);
    nbits_off = 0.8f * spec->nbits_off + 0.2f * nbits_off;

    int g_off = resolve_gain_offset(sr, nbytes);

    int g_min, g_int = estimate_gain(dt, sr,
        x, nbytes, nbits_budget, nbits_off, g_off, &reset_off, &g_min);

    /* --- Quantization --- */

    quantize(dt, sr, g_int, x, &side->nq);

    int nbits = compute_nbits(dt, sr, nbytes, x, &side->nq, 0, NULL);

    spec->nbits_off = reset_off ? 0 : nbits_off;
    spec->nbits_spare = reset_off ? 0 : nbits_budget - nbits;

    /* --- Adjust gain and requantize --- */

    int g_adj = adjust_gain(dt, sr,
        g_off + g_int, nbits, nbits_budget, g_off + g_min);

    if (g_adj)
        quantize(dt, sr, g_adj, x, &side->nq);

    side->g_idx = g_int + g_adj + g_off;
    nbits = compute_nbits(dt, sr, nbytes,
        x, &side->nq, nbits_budget, &side->lsb_mode);
}

/**
 * Put spectral quantization side data
 */
void lc3_spec_put_side(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr,
    const struct lc3_spec_side *side)
{
    int nbits_nq = get_nbits_nq(dt, sr);

    lc3_put_bits(bits, LC3_MAX(side->nq >> 1, 1) - 1, nbits_nq);
    lc3_put_bits(bits, side->lsb_mode, 1);
    lc3_put_bits(bits, side->g_idx, 8);
}

/**
 * Encode spectral coefficients
 */
void lc3_spec_encode(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw,
    int nbytes, const lc3_spec_side_t *side, float *x)
{
    bool lsb_mode = side->lsb_mode;
    int nq = side->nq;

    put_noise_factor(bits, estimate_noise(dt, bw, lc3_hr(sr), x, nq));

    put_quantized(bits, dt, sr, nbytes, x, nq, lsb_mode);

    int nbits_left = lc3_get_bits_left(bits);

    if (lsb_mode)
        put_lsb(bits, nbits_left, lc3_hr(sr), x, nq);
    else
        put_residual(bits, nbits_left, lc3_hr(sr), x, nq);
}


/* ----------------------------------------------------------------------------
 *  Decoding
 * -------------------------------------------------------------------------- */

/**
 * Get spectral quantization side data
 */
int lc3_spec_get_side(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, struct lc3_spec_side *side)
{
    int nbits_nq = get_nbits_nq(dt, sr);
    int ne = lc3_ne(dt, sr);

    side->nq = (lc3_get_bits(bits, nbits_nq) + 1) << 1;
    side->lsb_mode = lc3_get_bit(bits);
    side->g_idx = lc3_get_bits(bits, 8);

    return side->nq > ne ? (side->nq = ne), -1 : 0;
}

/**
 * Decode spectral coefficients
 */
int lc3_spec_decode(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw,
    int nbytes, const lc3_spec_side_t *side, float *x)
{
    bool lsb_mode = side->lsb_mode;
    int nq = side->nq;
    int ret = 0;

    int nf = get_noise_factor(bits);
    uint16_t nf_seed;

    if ((ret = get_quantized(bits, dt, sr, nbytes,
                    nq, lsb_mode, x, &nf_seed)) < 0)
        return ret;

    int nbits_left = lc3_get_bits_left(bits);

    if (lsb_mode)
        get_lsb(bits, nbits_left, x, nq, &nf_seed);
    else
        get_residual(bits, nbits_left, lc3_hr(sr), x, nq);

    int g_int = side->g_idx - resolve_gain_offset(sr, nbytes);
    float g = unquantize(dt, sr, g_int, x, nq);

    if (nq > 2 || x[0] || x[1] || side->g_idx > 0 || nf < 7)
        fill_noise(dt, bw, nf, nf_seed, g, x, nq);

    return 0;
}


/* ----------------------------------------------------------------------------
 *  Integer spectrum path (fast encoder, lc3_fast_encode 1)
 *
 *  The spectrum is an int32 array in Q4 (value x 16) from the MDCT to the spectral shaping, then in Q(4+h) with h
 *  chosen in each frame: no float on the per-coefficient path. Quantized values are Q4 (q = x * g_inv * 16), so 6/16
 *  and 10/16 of the float code are 6 and 10 here.
 * -------------------------------------------------------------------------- */

#include <math.h>
#if LC3_S3_VECTOR
#include "../../s3/enc_spec.h"
#endif

/* Gain tables, for g = FX_G_MIN .. FX_G_MAX. The gain index of the frame is g_idx = g + g_off with g_off from
 * resolve_gain_offset() in [110, 245] (up to 181 at 96 kHz) and g_idx in [0, 255], so g stays in [-245, 145]; the
 * bisection in estimate_gain_fx() reads g_min - i >= -g_off at the lowest. Generated by (double arithmetic):
 *
 *   step = pow(10, 1./28); ug = pow(10, -256./28);                       // ug = 10^(g/28), g = -256 ...
 *   for (g = -256; g < 256; g++, ug *= step) {
 *       m = frexp(1 / ug, &e);                                           // 1/ug = m 2^e, m in [0.5, 1)
 *       gm = (int32_t)(m * 2^30); gs = 30 - e;
 *       l = 32767 * ug; lim2 = (int64_t)(l * l * 256);                   // INT64_MAX if >= 9.2e18
 *       lim1 = smallest t with t * t >= lim2, saturated to 2^32 - 1;
 *   }
 *   (the entries for g outside FX_G_MIN .. FX_G_MAX are not kept)
 */
#define FX_G_MIN (-245)
#define FX_G_MAX 145

/* 10^(-g/28) as mantissa in [2^29, 2^30) ... */
static const int32_t fx_gm[FX_G_MAX - FX_G_MIN + 1] = {
    562341325, 1035894935, 954116539, 878794112, 809417990, 745518744, 686664003, 632455532,
    582526530, 1073078318, 988364491, 910338370, 838471996, 772279091, 711311764, 655157482,
    603436283, 555798197, 1023841771, 943014907, 868568895, 799999999, 736844254, 678674318,
    625096590, 575748538, 1060592505, 976864367, 899746120, 828715948, 763293231, 703035289,
    647534392, 596414995, 549331202, 1011928851, 932042449, 858462654, 790691592, 728270696,
    670777597, 617823273, 569049411, 1048251972, 965498053, 889277116, 819073416, 754411926,
    694855116, 639999999, 589475403, 542939454, 1000154544, 921197661, 848474004, 781491493,
    719796896, 662972758, 610634585, 562428231, 1036055027, 954263992, 878929924, 809543081,
    745633959, 686770123, 632553274, 582616557, 1073244156, 988517237, 910479057, 838601577,
    772398442, 711421693, 655258733, 603529541, 555884093, 1023999999, 943160645, 868703127,
    800123635, 736958129, 678779203, 625193195, 575837516, 1060756414, 977015336, 899885170,
    828844021, 763411193, 703143939, 647634464, 596507167, 549416098, 1012085238, 932186491,
    858595324, 790813789, 728383246, 670881262, 617918754, 569137354, 1048413973, 965647265,
    889414549, 819199999, 754528516, 694962502, 640098908, 589566503, 543023363, 1000309112,
    921340027, 848605131, 781612268, 719908136, 663075217, 610728955, 562515151, 1036215143,
    954411468, 879065758, 809668191, 745749193, 686876259, 632651031, 582706597, 1073410019,
    988670006, 910619767, 838731178, 772517812, 711531639, 655359999, 603622813, 555970001,
    1024158253, 943306405, 868837380, 800247289, 737072021, 678884105, 625289815, 575926509,
    1060920348, 977166328, 900024242, 828972114, 763529174, 703252606, 647734552, 596599354,
    549501007, 1012241650, 932330555, 858728015, 790936005, 728495813, 670984943, 618014249,
    569225311, 1048575999, 965796500, 889552002, 819326602, 754645124, 695069904, 640197831,
    589657617, 543107284, 1000463704, 921482414, 848736278, 781733062, 720019394, 663177691,
    610823339, 562602085, 1036375284, 954558967, 879201612, 809793320, 745864444, 686982412,
    632748804, 582796651, 1073575909, 988822799, 910760498, 838860799, 772637200, 711641602,
    655461282, 603716099, 556055923, 1024316530, 943452187, 868971654, 800370963, 737185931,
    678989022, 625386450, 576015515, 1061084307, 977317343, 900163336, 829100227, 763647173,
    703361290, 647834656, 596691555, 549585930, 1012398086, 932474641, 858860727, 791058239,
    728608398, 671088639, 618109760, 569313281, 1048738051, 965945759, 889689477, 819453224,
    754761750, 695177323, 640296770, 589748745, 543191218, 1000618320, 921624824, 848867445,
    781853874, 720130669, 663280182, 610917738, 562689032, 1036535450, 954706488, 879337488,
    809918469, 745979713, 687088581, 632846591, 582886718, 1073741823, 988975616, 910901250,
    838990441, 772756607, 711751582, 655562579, 603809400, 556141858, 1024474833, 943597992,
    869105949, 800494656, 737299859, 679093956, 625483099, 576104535, 1061248291, 977468382,
    900302451, 829228360, 763765190, 703469990, 647934775, 596783770, 549670865, 1012554547,
    932618750, 858993459, 791180493, 728721000, 671192352, 618205285, 569401265, 1048900127,
    966095040, 889826974, 819579866, 754878394, 695284759, 640395724, 589839887, 543275165,
    1000772959, 921767256, 848998633, 781974705, 720241961, 663382688, 611012152, 562775992,
    1036695641, 954854033, 879473384, 810043637, 746095000, 687194767, 632944394, 582976800,
    536953882, 989128457, 911042025, 839120102, 772876032, 711861579, 655663893, 603902715,
    556227807, 1024633159, 943743820, 869240264, 800618367, 737413805, 679198906, 625579764,
    576193568, 1061412301, 977619444, 900441587, 829356512, 763883226, 703578707, 648034910,
    596876000, 549755813, 1012711031, 932762880, 859126211, 791302765, 728833620, 671296081,
    618300825, 569489263, 1049062229, 966244344, 889964491, 819706527, 754995056, 695392211,
    640494694, 589931044, 543359125, 1000927623, 921909710, 849129841, 782095555, 720353270,
    663485210, 611106581, 562862966, 1036855856, 955001600, 879609302, 810168825, 746210304,
    687300969, 633042212, 583066896, 537036865, 989281321, 911182821, 839249783, 772995475,
    711971593, 655765222, 603996045, 556313769, 1024791510, 943889670, 869374600, 800742098,
    737527768, 679303872, 625676444, 576282616, 1061576336, 977770529, 900580745, 829484685,
    764001280, 703687441, 648135060, 596968243, 549840775, 1012867540, 932907034
};

/* ... times 2^-shift */
static const int8_t fx_gs[FX_G_MAX - FX_G_MIN + 1] = {
    0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4,
    4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8,
    8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 9, 9, 10, 10, 10,
    10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 11, 11, 11, 12, 12,
    12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13, 13, 13, 13, 13, 14,
    14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15, 16,
    16, 16, 16, 16, 16, 16, 16, 16, 17, 17, 17, 17, 17, 17, 17, 17,
    18, 18, 18, 18, 18, 18, 18, 18, 18, 19, 19, 19, 19, 19, 19, 19,
    19, 20, 20, 20, 20, 20, 20, 20, 20, 20, 21, 21, 21, 21, 21, 21,
    21, 21, 22, 22, 22, 22, 22, 22, 22, 22, 23, 23, 23, 23, 23, 23,
    23, 23, 23, 24, 24, 24, 24, 24, 24, 24, 24, 25, 25, 25, 25, 25,
    25, 25, 25, 25, 26, 26, 26, 26, 26, 26, 26, 26, 27, 27, 27, 27,
    27, 27, 27, 27, 27, 28, 28, 28, 28, 28, 28, 28, 28, 29, 29, 29,
    29, 29, 29, 29, 29, 30, 30, 30, 30, 30, 30, 30, 30, 30, 31, 31,
    31, 31, 31, 31, 31, 31, 32, 32, 32, 32, 32, 32, 32, 32, 32, 33,
    33, 33, 33, 33, 33, 33, 33, 34, 34, 34, 34, 34, 34, 34, 34, 34,
    35, 35, 35, 35, 35, 35, 35, 35, 36, 36, 36, 36, 36, 36, 36, 36,
    36, 37, 37, 37, 37, 37, 37, 37, 37, 38, 38, 38, 38, 38, 38, 38,
    38, 39, 39, 39, 39, 39, 39, 39, 39, 39, 40, 40, 40, 40, 40, 40,
    40, 40, 41, 41, 41, 41, 41, 41, 41, 41, 41, 42, 42, 42, 42, 42,
    42, 42, 42, 43, 43, 43, 43, 43, 43, 43, 43, 43, 44, 44, 44, 44,
    44, 44, 44, 44, 45, 45, 45, 45, 45, 45, 45, 45, 46, 46, 46, 46,
    46, 46, 46, 46, 46, 47, 47
};

/* smallest t with t^2 >= (32767 * 10^(g/28))^2 * 256, saturated to 2^32 - 1 */
static const uint32_t fx_lim1[FX_G_MAX - FX_G_MIN + 1] = {
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 1u, 1u, 1u,
    1u, 1u, 2u, 2u, 2u, 2u, 2u, 3u,
    3u, 3u, 3u, 4u, 4u, 4u, 4u, 5u,
    5u, 6u, 6u, 7u, 7u, 8u, 8u, 9u,
    10u, 11u, 11u, 12u, 13u, 15u, 16u, 17u,
    18u, 20u, 22u, 24u, 25u, 28u, 30u, 32u,
    35u, 38u, 41u, 45u, 49u, 53u, 57u, 62u,
    68u, 73u, 80u, 86u, 94u, 102u, 110u, 120u,
    130u, 141u, 153u, 166u, 180u, 196u, 213u, 231u,
    251u, 272u, 295u, 321u, 348u, 378u, 410u, 445u,
    483u, 525u, 570u, 618u, 671u, 729u, 791u, 859u,
    933u, 1013u, 1099u, 1194u, 1296u, 1407u, 1528u, 1658u,
    1800u, 1955u, 2122u, 2304u, 2502u, 2716u, 2949u, 3201u,
    3476u, 3774u, 4097u, 4448u, 4829u, 5243u, 5693u, 6180u,
    6710u, 7285u, 7910u, 8588u, 9324u, 10123u, 10990u, 11932u,
    12955u, 14065u, 15271u, 16579u, 18000u, 19543u, 21218u, 23037u,
    25011u, 27155u, 29482u, 32009u, 34753u, 37732u, 40966u, 44477u,
    48289u, 52428u, 56921u, 61800u, 67097u, 72848u, 79092u, 85871u,
    93231u, 101222u, 109897u, 119317u, 129543u, 140647u, 152702u, 165790u,
    180000u, 195428u, 212178u, 230364u, 250109u, 271546u, 294820u, 320090u,
    347525u, 377312u, 409651u, 444763u, 482884u, 524272u, 569208u, 617996u,
    670965u, 728474u, 790912u, 858702u, 932303u, 1012211u, 1098969u, 1193163u,
    1295430u, 1406463u, 1527012u, 1657894u, 1799994u, 1954274u, 2121776u, 2303636u,
    2501083u, 2715454u, 2948199u, 3200892u, 3475244u, 3773111u, 4096508u, 4447625u,
    4828836u, 5242720u, 5692080u, 6179954u, 6709645u, 7284736u, 7909119u, 8587019u,
    9323022u, 10122108u, 10989685u, 11931623u, 12954296u, 14064623u, 15270118u, 16578937u,
    17999936u, 19542731u, 21217760u, 23036358u, 25010830u, 27154536u, 29481982u, 32008915u,
    34752435u, 37731105u, 40965080u, 44476243u, 48288352u, 52427201u, 56920794u, 61799539u,
    67096447u, 72847359u, 79091187u, 85870181u, 93230211u, 101221076u, 109896848u, 119316230u,
    129542958u, 140646229u, 152701175u, 165789364u, 179999356u, 195427302u, 212177595u, 230363574u,
    250108294u, 271545355u, 294819812u, 320089148u, 347524347u, 377311048u, 409650800u, 444762428u,
    482883514u, 524272001u, 569207940u, 617995390u, 670964467u, 728473582u, 790911868u, 858701810u,
    932302103u, 1012210760u, 1098968478u, 1193162296u, 1295429572u, 1406462290u, 1527011748u, 1657893634u,
    1799993553u, 1954273015u, 2121775943u, 2303635734u, 2501082932u, 2715453550u, 2948198113u, 3037000500u,
    3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u,
    3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u,
    3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u,
    3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u,
    3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u, 3037000500u
};

static bool fx_ready;
static uint32_t fx_log2m[33];    /* log2(1 + n/32) in Q16 */

static void fx_init(void)
{
    for (int n = 0; n <= 32; n++)
        fx_log2m[n] = (uint32_t)lrint(log2(1.0 + n / 32.0) * 65536.0);

    fx_ready = true;
}

void lc3_spec_analyze_fx_ready(void)
{
    if (!fx_ready)
        fx_init();
}

/* 10 * log10(v / 256) in Q16 (v = sum of squares of Q4 values = 256 * the float sum); 0 gives -100 dB */
static int32_t fx_db_q16(uint64_t v)
{
    if (!v)
        return -100 * 65536;

    uint32_t hi = (uint32_t)(v >> 32);
    int l = hi ? 63 - __builtin_clz(hi) : 31 - __builtin_clz((uint32_t)v);
    uint32_t h = (uint32_t)((v << (63 - l)) >> 32);
    uint32_t n = (h >> 26) & 31, frac = (h >> 10) & 0xFFFF;
    int32_t lm = (int32_t)fx_log2m[n] +
        (int32_t)(((int64_t)((int32_t)fx_log2m[n+1] - (int32_t)fx_log2m[n]) * frac) >> 16);
    int64_t l2 = ((int64_t)l << 16) + lm;

    return (int32_t)((l2 * 197284) >> 16) - 1578276;
}

static inline int32_t fx_abs(int32_t v) { return v < 0 ? -v : v; }

/* high 32 bits of an unsigned 32 x 32 product (one mulhu on RV32IM) */
static inline uint32_t fx_mulhu(uint32_t a, uint32_t b) { return (uint32_t)(((uint64_t)a * b) >> 32); }

/* fx_db_q16() of a 32-bit value, in 32-bit arithmetic (the same result) */
static int32_t fx_db32_q16(uint32_t v)
{
    if (!v)
        return -100 * 65536;

    int l = 31 - __builtin_clz(v);
    uint32_t h = v << (31 - l);
    uint32_t n = (h >> 26) & 31, frac = (h >> 10) & 0xFFFF;
    int32_t lm = (int32_t)fx_log2m[n] + (((int32_t)fx_log2m[n+1] - (int32_t)fx_log2m[n]) * (int32_t)frac >> 16);

    return l * 197284 + (int32_t)fx_mulhu((uint32_t)lm << 16, 197284) - 1578276;
}

/**
 * Global gain estimation, integer (see estimate_gain), of the spectrum x in Q(4+h)
 */
static int estimate_gain_fx(enum lc3_dt dt, enum lc3_srate sr, const int32_t *x, int h,
    int nbytes, int nbits_budget, int32_t nbits_off, int g_off, bool *reset_off, int *g_min)
{
    (void)nbytes;
    int n4 = lc3_ne(dt, sr) / 4;
#if LC3_S3_VECTOR
    int32_t e[LC3_MAX_NE / 4 + 4] __attribute__((aligned(16))), e_sum;
    uint32_t x_max = lc3_s3_block_levels((int32_t *)x, 4 * n4, h, e, &e_sum);
#else
    int32_t e[LC3_MAX_NE / 4], e_sum = 0;
    uint32_t x_max = 0;

    /* sum of the squares of each block of 4 in 32 bits: the block is shifted right by s until its largest value fits
     * in 15 bits, and 2 (s - h) x 3.01 dB is added to the level */
    for (int i = 0; i < n4; i++) {
        uint32_t a0 = (uint32_t)fx_abs(x[4*i + 0]), a1 = (uint32_t)fx_abs(x[4*i + 1]);
        uint32_t a2 = (uint32_t)fx_abs(x[4*i + 2]), a3 = (uint32_t)fx_abs(x[4*i + 3]);
        uint32_t m01 = a0 > a1 ? a0 : a1, m23 = a2 > a3 ? a2 : a3, m = m01 > m23 ? m01 : m23;
        int s = m >> 15 ? 17 - __builtin_clz(m) : 0;

        if (m > x_max) x_max = m;

        a0 >>= s; a1 >>= s; a2 >>= s; a3 >>= s;
        e[i] = fx_db32_q16(a0*a0 + a1*a1 + a2*a2 + a3*a3) + (m ? s - h : 0) * 394566;
        e_sum += e[i] >> 4;
    }
#endif

    int nbits = nbits_budget + ((nbits_off + (1 << 23)) >> 24);
    int g_int = 255 - g_off;

    const int k_20_28 = 20.f/28 * 0x1p16f + 0.5f;
    const int k_2u7 = 2.7f * 0x1p16f + 0.5f;
    const int k_1u4 = 1.4f * 0x1p16f + 0.5f;

    const int v_max = nbits * k_1u4;

    /* The result is the smallest g_int in [-g_off, 255 - g_off] whose bit estimate v is within v_max (255 - g_off if
     * there is none). v does not increase with the gain, so any search finds it. The estimate is close to a line of
     * slope -k_20_28 per block (twice that for the loud ones): each step goes to where the line through the last
     * point crosses v_max, first the line of all blocks. Bisection when that has not converged after a few steps.
     * g_lo is above v_max (or below the range), g_int within; j0 is the last block that counts for gains above g_lo. */
    int g_lo = -g_off - 1;
    int g = (e_sum + n4 * (7 << 12) - (v_max >> 4)) / (n4 * (k_20_28 >> 4));

    for (int it = 0, j0 = n4-1; g_int - g_lo > 1; it++) {

        if (it >= 5)
            g = g_lo + (g_int - g_lo) / 2;
        else
            g = LC3_CLIP(g, g_lo + 1, g_int - 1);

        int gn = g * k_20_28;
#if LC3_S3_VECTOR
        struct lc3_s3_level_sum sum = { .j = j0 };
        int v = lc3_s3_level_sum(e, &sum, gn), slope = sum.slope * k_20_28, j1 = sum.j;
#else
        int j, v = 0, slope = 0;

        for (j = j0; j >= 0 && e[j] < gn; j--);

        int j1 = j;
        for ( ; j >= 0 && v < 1 << 30; j--) {
            int e_diff = e[j] - gn;

            if (e_diff < 0)
                v += k_2u7;
            else if (e_diff < 43 << 16)
                v += e_diff + ( 7 << 16), slope += k_20_28;
            else
                v += 2*e_diff - (36 << 16), slope += 2*k_20_28;
        }
#endif

        int d = v - v_max, up = d > 0;

        if (up)
            g_lo = g, j0 = j1;
        else
            g_int = g;

        g += slope ? (d + (up ? slope - 1 : 0)) / slope : up ? 1 : -1;
    }

    x_max = (x_max + (1u << h) - 1) >> h;   /* Q4, rounded up */

    *g_min = 255 - g_off;
    for (int i = 128 ; i > 0; i >>= 1)
        if (fx_lim1[*g_min - i - FX_G_MIN] > x_max)
            *g_min -= i;

    *reset_off = g_int < *g_min || x_max == 0;
    if (*reset_off)
        g_int = *g_min;

    return g_int;
}

#if !LC3_S3_VECTOR
/* one coefficient of quantize_nbits_fx(): returns the magnitude (Q4) and stores the signed value */
__attribute__((always_inline))
static inline uint32_t quantize1_fx(int32_t xi, uint32_t gm, int gs, bool wide, uint32_t hi_max, int32_t *q)
{
    int32_t s = xi >> 31;
    uint32_t a = (uint32_t)((xi ^ s) - s);
    uint32_t hi = fx_mulhu(a, gm);
    uint32_t v = wide ? hi >> gs : hi >= hi_max ? 0x3fffffff : hi << (32 - gs) | a * gm >> gs;

    *q = ((int32_t)v ^ s) - s;
    return v;
}

/**
 * Quantization and bit consumption (see quantize and compute_nbits), integer, in one pass over the spectrum.
 *
 * Quantization: q = x * 10^(-g/28), x in Q(4+h) and q in Q4, for the whole spectrum. q = (|x| * gm) >> gs, with the
 * product on 64 bits, limited to 0x3fffffff. gs is the shift of the table (0 or more) plus h. For gs >= 32 the product is
 * mulhu(|x|, gm) >> (gs - 32), below 2^29 (|x| < 2^31, gm < 2^30). Else, with the product hi:lo, the result is
 * hi << (32 - gs) | lo >> gs as long as hi < 2^(gs - 2); above, it is limited. That needs 2 <= gs <= 31: for 0 and 1,
 * gm and gs are both scaled up by 2 (gm < 2^30, so gm << 2 still fits 32 bits).
 *
 * Bit consumption: a pair is significant when it holds a value >= 10. The pairs of zeros after the last significant
 * pair are walked too: they change neither the end of the range in budget nor the LSB counts, and the bits of the
 * whole spectrum are taken after its last significant pair.
 *
 * n               Return the count of coefficients up to the last significant pair in budget (0 if there is none)
 * nbits_budget    Budget of the arithmetic coder
 * p_lsb_mode      Return True when LSB's are not AC coded
 * return          The bits of the whole spectrum including the LSB bits, whatever the budget
 */
static int quantize_nbits_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes, int g_int,
    const int32_t *x, int h, int32_t *q, int *n, int nbits_budget, bool *p_lsb_mode)
{
    uint32_t gm = fx_gm[g_int - FX_G_MIN];
    int gs = fx_gs[g_int - FX_G_MIN] + h;
    bool wide = gs >= 32;
    uint32_t hi_max = 0;

    if (wide)
        gs -= 32;
    else {
        if (gs < 2) {
            gm <<= 2;
            gs += 2;
        }
        hi_max = 1u << (gs - 2);
    }

    bool lsb_mode, high_rate = resolve_modes(sr, nbytes, &lsb_mode);
    int ne = lc3_ne(dt, sr);

    int nbits = 0, nbits_lsb = 0, nbits_sig = 0;
    uint8_t state = 0;

    int nbits_end = 0;
    int n_end = 0;
    int nbits_lsb_end = -1;
    int i = 0;

    nbits_budget *= 2048;

    for (int half = 0; half < 2; half++) {
        const uint8_t *index = lc3_spectrum_index_fx[high_rate][half];

        for ( ; i < LC3_MIN(ne, (ne + 2) >> (1 - half)); i += 2) {

            uint32_t a = (quantize1_fx(x[i+0], gm, gs, wide, hi_max, q + i+0) + 6) >> 4;
            uint32_t b = (quantize1_fx(x[i+1], gm, gs, wide, hi_max, q + i+1) + 6) >> 4;

            const uint8_t *lut = lc3_spectrum_rows_fx[index[state]];

            if (!(a | b)) {
                nbits += lc3_spectrum_bits[lut[0]][0];
                state = (state << 4) + 1;

                if (lsb_mode && nbits > nbits_budget && nbits_lsb_end < 0)
                    nbits_lsb_end = nbits_lsb;
                continue;
            }

            int s = (a != 0) + (b != 0);
            nbits += s * 2048;

            uint32_t m = (a | b) >> 2;
            unsigned k = 0;

            if (m) {

                if (lsb_mode) {
                    nbits += lc3_spectrum_bits[lut[k++]][16] - 2*2048;
                    nbits_lsb += 2 + (a == 1) + (b == 1);
                }

                for (m >>= lsb_mode; m; m >>= 1, k++)
                    nbits += lc3_spectrum_bits[lut[LC3_MIN(k, 3)]][16];

                nbits += k * 2*2048;
                a >>= k;
                b >>= k;

                k = LC3_MIN(k, 3);
            }

            nbits += lc3_spectrum_bits[lut[k]][a + 4*b];
            nbits_sig = nbits;

            if (nbits <= nbits_budget) {
                n_end = i + 2;
                nbits_end = nbits;
            } else if (nbits_lsb_end < 0) {
                nbits_lsb_end = nbits_lsb;
            }

            state = (state << 4) + (k > 1 ? 12 + k : 1 + (a + b) * (k + 1));
        }
    }

    if (nbits_lsb_end < 0)
        nbits_lsb_end = nbits_lsb;

    *n = n_end;

    *p_lsb_mode = lsb_mode &&
        nbits_end + nbits_lsb_end * 2048 > nbits_budget;

    return (nbits_sig + nbits_lsb * 2048 + 2047) / 2048;
}
#else
static int quantize_nbits_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes, int g_int,
    const int32_t *x, int h, int32_t *q, int *n, int nbits_budget, bool *p_lsb_mode)
{
    bool lsb_mode, high_rate = resolve_modes(sr, nbytes, &lsb_mode);

    return lc3_s3_quantize_nbits(x, q, lc3_ne(dt, sr), fx_gm[g_int - FX_G_MIN], fx_gs[g_int - FX_G_MIN] + h,
        high_rate, lsb_mode, nbits_budget, n, p_lsb_mode);
}
#endif

#if !LC3_S3_VECTOR
static void put_quantized_fx(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    const int32_t *x, int nq, bool lsb_mode)
{
    bool high_rate = resolve_modes(sr, nbytes, NULL);
    int ne = lc3_ne(dt, sr);

    struct lc3_wloc w;
    lc3_wloc_load(&w, bits);

    uint8_t state = 0;

    for (int i = 0, h = 0; h < 2; h++) {
        const uint8_t *index = lc3_spectrum_index_fx[high_rate][h];

        for ( ; i < LC3_MIN(nq, (ne + 2) >> (1 - h)); i += 2) {

            uint32_t a = (uint32_t)(fx_abs(x[i+0]) + 6) >> 4;
            uint32_t b = (uint32_t)(fx_abs(x[i+1]) + 6) >> 4;

            const uint8_t *lut = lc3_spectrum_rows_fx[index[state]];

            if (!(a | b)) {
                lc3_wloc_put_symbol0(bits, &w, lc3_spectrum_lows_fx[lut[0]]);
                state = (state << 4) + 1;
                continue;
            }

            uint32_t m = (a | b) >> 2;
            unsigned k = 0, shr = 0;

            if (m) {

                if (lsb_mode)
                    lc3_wloc_put_symbol(bits, &w,
                        lc3_spectrum_lows_fx[lut[k++]], 16);

                for (m >>= lsb_mode; m; m >>= 1, k++) {
                    lc3_wloc_put_bits(bits, &w, (a >> k) & 1, 1);
                    lc3_wloc_put_bits(bits, &w, (b >> k) & 1, 1);
                    lc3_wloc_put_symbol(bits, &w,
                        lc3_spectrum_lows_fx[lut[LC3_MIN(k, 3)]], 16);
                }

                a >>= lsb_mode;
                b >>= lsb_mode;

                shr = k - lsb_mode;
                k = LC3_MIN(k, 3);
            }

            if (a) lc3_wloc_put_bits(bits, &w, x[i+0] < 0, 1);
            if (b) lc3_wloc_put_bits(bits, &w, x[i+1] < 0, 1);

            a >>= shr;
            b >>= shr;

            lc3_wloc_put_symbol(bits, &w,
                lc3_spectrum_lows_fx[lut[k]], a + 4*b);

            state = (state << 4) + (k > 1 ? 12 + k : 1 + (a + b) * (k + 1));
        }
    }

    lc3_wloc_store(bits, &w);
}
#endif

static void put_residual_fx(lc3_bits_t *bits, int nbits, int32_t *x, int n)
{
    struct lc3_wloc w;
    lc3_wloc_load(&w, bits);

    for (int i = 0; i < n && nbits > 0; i++) {

        int32_t xi = x[i];
        if ((uint32_t)(xi + 9) <= 18)       /* |xi| < 10 */
            continue;

        bool b = ((fx_abs(xi) & 15) < 10) ^ (xi < 0);
        lc3_wloc_put_bits(bits, &w, b, 1);
        nbits--;

        x[i] = xi + (b ? -5 : 5);
    }

    lc3_wloc_store(bits, &w);
}

static void put_lsb_fx(lc3_bits_t *bits, int nbits, const int32_t *x, int n)
{
    for (int i = 0; i < n && nbits > 0; i += 2) {

        uint32_t a = (uint32_t)(fx_abs(x[i+0]) + 6) >> 4;
        uint32_t b = (uint32_t)(fx_abs(x[i+1]) + 6) >> 4;

        if ((a | b) >> 2 == 0)
            continue;

        if (nbits-- > 0)
            lc3_put_bit(bits, a & 1);

        if (a == 1 && nbits-- > 0)
            lc3_put_bit(bits, x[i+0] < 0);

        if (nbits-- > 0)
            lc3_put_bit(bits, b & 1);

        if (b == 1 && nbits-- > 0)
            lc3_put_bit(bits, x[i+1] < 0);
    }
}

/**
 * Noise level estimation, integer (see estimate_noise)
 *
 * q holds the quantized values in Q4, cut to that precision: enough to find the zero runs (below 10 in magnitude), not
 * for the mean level in them, which decides nf. The magnitudes are summed on the spectrum x in Q(4+h) instead, and the
 * sum is scaled by the inverse gain, gm / 2^gs with the gs of quantize_nbits_fx(). The second loop of the float version
 * counts the coefficients from n on as zero while it still reads the values at the centre of the window: it becomes a
 * sum over the tail.
 */
static int estimate_noise_fx(enum lc3_dt dt, enum lc3_bandwidth bw,
    const int32_t *x, int h, int g_int, const int32_t *q, int n)
{
    int bw_stop = lc3_ne(dt, (enum lc3_srate)LC3_MIN(bw, LC3_BANDWIDTH_FB));
    int w = 1 + (dt >= LC3_DT_7M5) + (dt>= LC3_DT_10M);

    uint64_t sum = 0;
    int i, ns = 0, z = 0, end = LC3_MIN(n, bw_stop);

#if LC3_S3_VECTOR
    ns = lc3_s3_noise(x, fx_gm[g_int - FX_G_MIN], fx_gs[g_int - FX_G_MIN] + h, 6 * (1 + dt), w, end, bw_stop, &sum);
    if (ns < 0) {   /* a very large spectrum */
        ns = 0;
        sum = 0;
#endif
    for (i = 6 * (1 + dt) - w; i < end; i++) {
        if ((uint32_t)(q[i] + 9) > 18)
            z = 0;
        else if (++z > 2*w)
            sum += (uint32_t)fx_abs(x[i - w]), ns++;
    }

    /* the coefficients i = i .. bw_stop + w - 1 count as zero: from the one that makes z > 2 w, each adds x[i - w] */
    i += LC3_MAX(2*w - z, 0);

    if (i < bw_stop + w) {
        ns += bw_stop + w - i;

        for (i -= w; i < bw_stop; i++)
            sum += (uint32_t)fx_abs(x[i]);
    }
#if LC3_S3_VECTOR
    }
#endif

    /* v = 16 * sum_float in Q8 and nf = 8 - (int)(v / ns + 0.5), 0 from v = 7.5 ns on. The sum is cut to its 32
     * highest bits; a product of over 32 bits that needs a left shift is above that limit too. */
    uint32_t hi = (uint32_t)(sum >> 32);
    int sh = hi ? 32 - __builtin_clz(hi) : 0;
    int r = fx_gs[g_int - FX_G_MIN] + h - sh - 8;
    uint64_t v = (uint64_t)(uint32_t)(sum >> sh) * fx_gm[g_int - FX_G_MIN];

    if (r < 0 && v >> 32)
        return 0;

    v = r < 0 ? v << -r : v >> r;
    if (v >= (uint32_t)ns * (15 << 7))
        return ns ? 0 : 7;

    return LC3_MIN(8 - (int)(((uint32_t)v + ((uint32_t)ns << 7)) / ((uint32_t)ns << 8)), 7);
}

void lc3_spec_analyze_fx(
    enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw, int nbytes,
    bool pitch, const lc3_tns_data_t *tns,
    struct lc3_spec_analysis *spec,
    const int32_t *x, int h, int32_t *q, struct lc3_spec_side *side)
{
    bool reset_off;

    if (!fx_ready)
        fx_init();

    const int nbits_gain = 8;
    const int nbits_nf = 3;

    int nbits_budget = 8*nbytes - get_nbits_ac(dt, sr, nbytes) -
        lc3_bwdet_get_nbits(sr) - lc3_ltpf_get_nbits(pitch) -
        lc3_sns_get_nbits() - lc3_tns_get_nbits(tns) - nbits_gain - nbits_nf;

    /* in Q24: off = 0.8 off0 + 0.2 clip(off0 + spare, -40, 40). |off0| <= 40, so a spare beyond 80 changes nothing */
    int32_t nbits_off0 = spec->nbits_off_fx;
    int32_t nbits_off = nbits_off0 + LC3_CLIP(spec->nbits_spare, -80, 80) * (1 << 24);
    nbits_off = LC3_CLIP(nbits_off, -40 * (1 << 24), 40 * (1 << 24));
    nbits_off = (int32_t)(((int64_t)nbits_off0 * 3435973837LL + (int64_t)nbits_off * 858993459LL) >> 32);

    int g_off = resolve_gain_offset(sr, nbytes);

    int g_min, g_int = estimate_gain_fx(dt, sr,
        x, h, nbytes, nbits_budget, nbits_off, g_off, &reset_off, &g_min);

    int nbits = quantize_nbits_fx(dt, sr, nbytes, g_int,
        x, h, q, &side->nq, nbits_budget, &side->lsb_mode);

    spec->nbits_off_fx = reset_off ? 0 : nbits_off;
    spec->nbits_spare = reset_off ? 0 : nbits_budget - nbits;

    int g_adj = adjust_gain(dt, sr,
        g_off + g_int, nbits, nbits_budget, g_off + g_min);

    if (g_adj)
        quantize_nbits_fx(dt, sr, nbytes, g_int + g_adj,
            x, h, q, &side->nq, nbits_budget, &side->lsb_mode);

    side->g_idx = g_int + g_adj + g_off;
    side->nf = estimate_noise_fx(dt, bw, x, h, g_int + g_adj, q, side->nq);
}

void lc3_spec_encode_fx(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, int nbytes, const lc3_spec_side_t *side, int32_t *q)
{
    bool lsb_mode = side->lsb_mode;
    int nq = side->nq;

    put_noise_factor(bits, side->nf);

#if LC3_S3_VECTOR
    lc3_s3_put_quantized(bits, q, lc3_ne(dt, sr), nq, resolve_modes(sr, nbytes, NULL), lsb_mode);
#else
    put_quantized_fx(bits, dt, sr, nbytes, q, nq, lsb_mode);
#endif

    int nbits_left = lc3_get_bits_left(bits);

    if (lsb_mode)
        put_lsb_fx(bits, nbits_left, q, nq);
    else
        put_residual_fx(bits, nbits_left, q, nq);
}


/* ----------------------------------------------------------------------------
 *  Integer spectrum decoding (fast decoder, lc3_fast_decode 1)
 *
 *  Same steps as lc3_spec_decode() on an int32 spectrum in Q4 of the quantized
 *  values, before the global gain: the residual offsets 5/16 and 3/16, the LSB
 *  refinement and the noise level (8 - nf) / 16 are exact there, so the result
 *  is the float spectrum divided by the global gain, without rounding.
 * -------------------------------------------------------------------------- */

static int get_quantized_dfx(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    int nq, bool lsb_mode, int32_t *x, uint16_t *nf_seed);
static void get_residual_dfx(lc3_bits_t *bits, int nbits, int32_t *x, int n);
static void get_lsb_dfx(lc3_bits_t *bits,
    int nbits, int32_t *x, int nq, uint16_t *nf_seed);
static void fill_noise_dfx(enum lc3_dt dt, enum lc3_bandwidth bw,
    int nf, uint16_t nf_seed, int32_t *x, int nq);

int lc3_spec_decode_fx(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw,
    int nbytes, const lc3_spec_side_t *side, int32_t *x)
{
    bool lsb_mode = side->lsb_mode;
    int nq = side->nq;
    int ne = lc3_ne(dt, sr);
    int ret = 0;

    int nf = get_noise_factor(bits);
    uint16_t nf_seed;

    if ((ret = get_quantized_dfx(bits, dt, sr, nbytes,
                    nq, lsb_mode, x, &nf_seed)) < 0)
        return ret;

    int nbits_left = lc3_get_bits_left(bits);

    if (lsb_mode)
        get_lsb_dfx(bits, nbits_left, x, nq, &nf_seed);
    else
        get_residual_dfx(bits, nbits_left, x, nq);

    for (int i = nq; i < ne; i++)
        x[i] = 0;

    if (nq > 2 || x[0] || x[1] || side->g_idx > 0 || nf < 7)
        fill_noise_dfx(dt, bw, nf, nf_seed, x, nq);

    return 0;
}

/**
 * Global gain of the frame in log2, Q19: (g_idx - offset) log2(10) / 28
 */
int32_t lc3_spec_gain_log2_fx(enum lc3_srate sr, int nbytes, int g_idx)
{
    const int64_t log2_10_28_q40 = 130446377392LL;   /* log2(10) / 28 in Q40 */
    int g_int = g_idx - resolve_gain_offset(sr, nbytes);

    return (int32_t)((g_int * log2_10_28_q40 + (1LL << 20)) >> 21);
}

/**
 * Local copy of the arithmetic coder and of the accumulator read state,
 * kept in registers while a decoding loop runs
 */
struct dfx_reader {
    unsigned low, range, error;
    const uint8_t *p_fw, *end;
    unsigned av;
    int an;
};

static inline void dfx_load(const lc3_bits_t *bits, struct dfx_reader *r)
{
    r->low = bits->ac.low;
    r->range = bits->ac.range;
    r->error = bits->ac.error;
    r->p_fw = bits->buffer.p_fw;
    r->end = bits->buffer.end;
    r->av = bits->accu.v;
    r->an = bits->accu.n;
}

static inline void dfx_store(lc3_bits_t *bits, const struct dfx_reader *r)
{
    bits->ac.low = r->low;
    bits->ac.range = r->range;
    bits->ac.error = r->error;
    bits->buffer.p_fw = (uint8_t *)r->p_fw;
    bits->accu.v = r->av;
    bits->accu.n = r->an;
}

/**
 * Get a bit, as lc3_get_bit()
 */
__attribute__((always_inline))
static inline int dfx_get_bit(lc3_bits_t *bits, struct dfx_reader *r)
{
    if (r->an < LC3_ACCU_BITS) {
        int v = (r->av >> r->an) & 1;
        r->an++;
        return v;
    }

    bits->accu.v = r->av;
    bits->accu.n = r->an;
    int v = lc3_get_bits_generic(bits, 1);
    r->av = bits->accu.v;
    r->an = bits->accu.n;
    return v;
}

/**
 * Get arithmetic coder symbol, as lc3_get_symbol()
 */
__attribute__((always_inline))
static inline unsigned dfx_get_symbol(
    struct dfx_reader *r, const uint16_t *lows)
{
    unsigned range = (r->range >> 10) & 0xffff;
    unsigned low = r->low;

    r->error |= (low >= (range << 10));
    if (r->error)
        low = 0;

    int s = 0;
    unsigned end = range * lows[1];     /* symbol 0 is [0, end) in every model */

    if (low >= end) {
        s = 16;
        if (low < range * lows[s]) {
            s >>= 1;
            s -= low < range * lows[s] ? 4 : -4;
            s -= low < range * lows[s] ? 2 : -2;
            s -= low < range * lows[s] ? 1 : -1;
            s -= low < range * lows[s];
        }

        unsigned start = range * lows[s];
        low -= start;
        end = range * lows[s+1] - start;
    }

    range = end;

    for ( ; range < 0x10000; range <<= 8)
        low = ((low << 8) | (r->p_fw < r->end ? *(r->p_fw++) : 0)) & 0xffffff;

    r->low = low;
    r->range = range;

    return s;
}

/**
 * Get quantized spectrum, as get_quantized(), values in Q4
 */
static int get_quantized_dfx(lc3_bits_t *bits,
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    int nq, bool lsb_mode, int32_t *x, uint16_t *nf_seed)
{
    bool high_rate = resolve_modes(sr, nbytes, NULL);
    int ne = lc3_ne(dt, sr);

#if LC3_S3_VECTOR
    int ret = lc3_s3_get_quantized(bits, high_rate, nq, ne, lsb_mode, x, nf_seed);
    if (ret <= 0)
        return ret;
#endif

    unsigned seed = 0;
    uint8_t state = 0;
    struct dfx_reader r;

    dfx_load(bits, &r);

    for (int i = 0, h = 0; h < 2; h++) {
        const uint8_t *index = lc3_spectrum_index_fx[high_rate][h];

        for ( ; i < LC3_MIN(nq, (ne + 2) >> (1 - h)); i += 2) {

            const uint8_t *lut = lc3_spectrum_rows_fx[index[state]];

            int u = 0, v = 0;
            int k = 0, shl = 0;

            unsigned s = dfx_get_symbol(&r, lc3_spectrum_lows_fx[lut[k]]);

            if (s == 0) {
                x[i+0] = x[i+1] = 0;
                state = (state << 4) + 1;
                continue;
            }

            if (lsb_mode && s >= 16) {
                s = dfx_get_symbol(&r, lc3_spectrum_lows_fx[lut[++k]]);
                shl++;
            }

            for ( ; s >= 16 && shl < 14; shl++) {
                u |= dfx_get_bit(bits, &r) << shl;
                v |= dfx_get_bit(bits, &r) << shl;

                k += (k < 3);
                s  = dfx_get_symbol(&r, lc3_spectrum_lows_fx[lut[k]]);
            }

            if (s >= 16) {
                dfx_store(bits, &r);
                *nf_seed = seed;
                return -1;
            }

            int a = s % 4;
            int b = s / 4;

            u |= a << shl;
            v |= b << shl;

            x[i+0] = (u && dfx_get_bit(bits, &r) ? -u : u) * 16;
            x[i+1] = (v && dfx_get_bit(bits, &r) ? -v : v) * 16;

            seed += (u & 0x7fff) * (i  ) + (v & 0x7fff) * (i+1);

            state = (state << 4) + (k > 1 ? 12 + k : 1 + (a + b) * (k + 1));
        }
    }

    dfx_store(bits, &r);
    *nf_seed = seed;

    return 0;
}

/**
 * Get residual bits of quantization, as get_residual() (not HR), in Q4
 */
static void get_residual_dfx(lc3_bits_t *bits, int nbits, int32_t *x, int n)
{
    struct dfx_reader r;

    dfx_load(bits, &r);

    for (int i = 0; i < n && nbits > 0; i++) {

        if (x[i] == 0)
            continue;

        if (dfx_get_bit(bits, &r) == 0)
            x[i] -= x[i] < 0 ? 5 : 3;
        else
            x[i] += x[i] > 0 ? 5 : 3;

        nbits--;
    }

    dfx_store(bits, &r);
}

/**
 * Get LSB values of quantized spectrum values, as get_lsb(), in Q4
 */
static void get_lsb_dfx(lc3_bits_t *bits,
    int nbits, int32_t *x, int nq, uint16_t *nf_seed)
{
    for (int i = 0; i < nq && nbits > 0; i += 2) {

        int32_t a = LC3_ABS(x[i]), b = LC3_ABS(x[i+1]);

        if (LC3_MAX(a, b) < 4 * 16)
            continue;

        if (nbits-- > 0 && lc3_get_bit(bits)) {
            if (a) {
                x[i] += x[i] < 0 ? -16 : 16;
                *nf_seed = (*nf_seed + i) & 0xffff;
            } else if (nbits-- > 0) {
                x[i] = lc3_get_bit(bits) ? -16 : 16;
                *nf_seed = (*nf_seed + i) & 0xffff;
            }
        }

        if (nbits-- > 0 && lc3_get_bit(bits)) {
            if (b) {
                x[i+1] += x[i+1] < 0 ? -16 : 16;
                *nf_seed = (*nf_seed + i+1) & 0xffff;
            } else if (nbits-- > 0) {
                x[i+1] = lc3_get_bit(bits) ? -16 : 16;
                *nf_seed = (*nf_seed + i+1) & 0xffff;
            }
        }
    }
}

/**
 * Noise filling, as fill_noise(), level (8 - nf) / 16 in Q4
 */
static void fill_noise_dfx(enum lc3_dt dt, enum lc3_bandwidth bw,
    int nf, uint16_t nf_seed, int32_t *x, int nq)
{
    int bw_stop = lc3_ne(dt, (enum lc3_srate)LC3_MIN(bw, LC3_BANDWIDTH_FB));
    int w = 1 + (dt >= LC3_DT_7M5) + (dt>= LC3_DT_10M);

    int32_t s = 8 - nf;
#if LC3_S3_VECTOR
    lc3_s3_fill_noise(x, 6 * (1 + dt) - w, LC3_MIN(nq, bw_stop), bw_stop, w, s, nf_seed);
    return;
#endif
    int i, z = 0;

    for (i = 6 * (1 + dt) - w; i < LC3_MIN(nq, bw_stop); i++) {
        if (x[i]) {
            z = 0;
        } else if (++z > 2*w) {
            nf_seed = (13849 + nf_seed*31821) & 0xffff;
            x[i - w] = nf_seed & 0x8000 ? -s : s;
        }
    }

    /* beyond nq all values are zero: noise from the sample that makes
     * the run longer than 2 w */

    for (i = LC3_MAX(i, i + 2*w - z); i < bw_stop + w; i++) {
        nf_seed = (13849 + nf_seed*31821) & 0xffff;
        x[i - w] = nf_seed & 0x8000 ? -s : s;
    }
}
