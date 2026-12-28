/* Modified by cataphract, 2026: lc3_attdet_run_fx() added at the end, with Xtensa vector code (LC3_XTENSA_SIMD) */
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

#include "attdet.h"
#if LC3_XTENSA_SIMD
#include "xt_enc_attdet.h"
#endif


/**
 * Time domain attack detector
 */
bool lc3_attdet_run(enum lc3_dt dt, enum lc3_srate sr,
    int nbytes, struct lc3_attdet_analysis *attdet, const int16_t *x)
{
    /* --- Check enabling --- */

    const int nbytes_ranges[][LC3_NUM_SRATE - LC3_SRATE_32K][2] = {
        [LC3_DT_7M5 - LC3_DT_7M5] = { { 61,     149 }, {  75,     149 } },
        [LC3_DT_10M - LC3_DT_7M5] = { { 81, INT_MAX }, { 100, INT_MAX } },
    };

    if (dt < LC3_DT_7M5 || sr < LC3_SRATE_32K || lc3_hr(sr) ||
            nbytes < nbytes_ranges[dt - LC3_DT_7M5][sr - LC3_SRATE_32K][0] ||
            nbytes > nbytes_ranges[dt - LC3_DT_7M5][sr - LC3_SRATE_32K][1]   )
        return 0;

    /* --- Filtering & Energy calculation --- */

    int nblk = 4 - (dt == LC3_DT_7M5);
    int32_t e[4];

    for (int i = 0; i < nblk; i++) {
        e[i] = 0;

        if (sr == LC3_SRATE_32K) {
            int16_t xn2 = (x[-4] + x[-3]) >> 1;
            int16_t xn1 = (x[-2] + x[-1]) >> 1;
            int16_t xn, xf;

            for (int j = 0; j < 40; j++, x += 2, xn2 = xn1, xn1 = xn) {
                xn = (x[0] + x[1]) >> 1;
                xf = (3 * xn - 4 * xn1 + 1 * xn2) >> 3;
                e[i] += (xf * xf) >> 5;
            }
        }

        else {
            int16_t xn2 = (x[-6] + x[-5] + x[-4]) >> 2;
            int16_t xn1 = (x[-3] + x[-2] + x[-1]) >> 2;
            int16_t xn, xf;

            for (int j = 0; j < 40; j++, x += 3, xn2 = xn1, xn1 = xn) {
                xn = (x[0] + x[1] + x[2]) >> 2;
                xf = (3 * xn - 4 * xn1 + 1 * xn2) >> 3;
                e[i] += (xf * xf) >> 5;
            }
        }
    }

    /* --- Attack detection ---
     * The attack block `p_att` is defined as the normative value + 1,
     * in such way, it will be initialized to 0 */

    int p_att = 0;
    int32_t a[4];

    for (int i = 0; i < nblk; i++) {
        a[i] = LC3_MAX(attdet->an1 >> 2, attdet->en1);
        attdet->en1 = e[i], attdet->an1 = a[i];

        if ((e[i] >> 3) > a[i] + (a[i] >> 4))
            p_att = i + 1;
    }

    int att = attdet->p_att >= 1 + (nblk >> 1) || p_att > 0;
    attdet->p_att = p_att;

    return att;
}

/**
 * Sum of n = 2 or 3 samples, halved for 2 and divided by 4 for 3. For 2 the
 * middle one is the last one too, and is masked out
 */
__attribute__((always_inline))
static inline int average_fx(int n, const int16_t *x, int stride)
{
    return (x[0] + (x[stride] & -(n & 1)) + x[(n - 1) * stride]) >> (n - 1);
}

/**
 * Filtering and energy of a block of 40 averages of n samples (n = 2 or 3)
 */
__attribute__((always_inline))
static inline int32_t block_energy_fx(int n, const int16_t **px, int stride, int *xn1, int *xn2)
{
    const int16_t *x = *px;
    int x1 = *xn1, x2 = *xn2;
    int32_t e = 0;

    for (int j = 0; j < 40; j++, x += n * stride) {
        int xn = average_fx(n, x, stride);
        int xf = (3 * xn - 4 * x1 + x2) >> 3;
        e += (xf * xf) >> 5;
        x2 = x1, x1 = xn;
    }

    *px = x, *xn1 = x1, *xn2 = x2;
    return e;
}

/**
 * As lc3_attdet_run() on samples `stride` apart, for 7.5 and 10 ms frames up to
 * 48 kHz. h: the 6 samples before x
 */
bool lc3_attdet_run_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    struct lc3_attdet_analysis *attdet, const int16_t *h, const int16_t *x, int stride)
{
    bool b48 = sr != LC3_SRATE_32K;
    bool d7m5 = dt == LC3_DT_7M5;
    int nbytes_min = d7m5 ? (b48 ? 75 : 61) : (b48 ? 100 : 81);

    if (sr < LC3_SRATE_32K || nbytes < nbytes_min || (d7m5 && nbytes > 149))
        return 0;

    int nblk = 4 - d7m5;
    int p_att = 0;

    int n = b48 ? 3 : 2;
    int xn2 = average_fx(n, h + 6 - 2*n, 1), xn1 = average_fx(n, h + 6 - n, 1);

#if LC3_XTENSA_SIMD
    static const int16_t xf_coef[8] LC3_SIMD_ALIGNED = { 1, -4, 3, -1, 31 };

    /* all the averages, those of the frame from xn[8] on; the loops differ in the constants for average_fx() */
    int16_t xn[8 + 4*40] LC3_SIMD_ALIGNED;
    xn[6] = xn2, xn[7] = xn1;
    if (n == 3 && stride == 2)
        for (int j = 0; j < nblk*40; j++, x += 3*2)
            xn[8+j] = average_fx(3, x, 2);
    else if (n == 3)
        for (int j = 0; j < nblk*40; j++, x += 3*stride)
            xn[8+j] = average_fx(3, x, stride);
    else
        for (int j = 0; j < nblk*40; j++, x += 2*stride)
            xn[8+j] = average_fx(2, x, stride);
#endif

    for (int i = 0; i < nblk; i++) {
#if LC3_XTENSA_SIMD
        int32_t e = lc3_xt_attdet_energy(xn + 8 + 40*i, 40 / 8, xf_coef);
#else
        int32_t e = block_energy_fx(n, &x, stride, &xn1, &xn2);
#endif

        int32_t a = LC3_MAX(attdet->an1 >> 2, attdet->en1);
        attdet->en1 = e, attdet->an1 = a;

        if ((e >> 3) > a + (a >> 4))
            p_att = i + 1;
    }

    int att = attdet->p_att >= 1 + (nblk >> 1) || p_att > 0;
    attdet->p_att = p_att;

    return att;
}
