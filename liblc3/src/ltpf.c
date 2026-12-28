/* Modified by cataphract, 2026: integer LTPF synthesis with Q31 filter tables for the fast decoder; integer LTPF analysis for the fast encoder; Xtensa vector code (LC3_XTENSA_SIMD) */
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

#include "ltpf.h"
#include "tables.h"

#include "ltpf_neon.h"
#include "ltpf_arm.h"
#if LC3_XTENSA_SIMD
#include "xt_enc_dot.h"
#include "xt_enc_ltpf.h"
#include "xt_dec.h"
#endif


/* ----------------------------------------------------------------------------
 *  Resampling
 * -------------------------------------------------------------------------- */

/**
 * Resampling coefficients
 * The coefficients, in fixed Q15, are reordered by phase for each source
 * samplerate (coefficient matrix transposed)
 */

#ifndef resample_8k_12k8
static const int16_t h_8k_12k8_q15[8*10] = {
      214,   417, -1052, -4529, 26233, -4529, -1052,   417,   214,     0,
      180,     0, -1522, -2427, 24506, -5289,     0,   763,   156,   -28,
       92,  -323, -1361,     0, 19741, -3885,  1317,   861,     0,   -61,
        0,  -457,  -752,  1873, 13068,     0,  2389,   598,  -213,   -79,
      -61,  -398,     0,  2686,  5997,  5997,  2686,     0,  -398,   -61,
      -79,  -213,   598,  2389,     0, 13068,  1873,  -752,  -457,     0,
      -61,     0,   861,  1317, -3885, 19741,     0, -1361,  -323,    92,
      -28,   156,   763,     0, -5289, 24506, -2427, -1522,     0,   180,
};
#endif /* resample_8k_12k8 */

#ifndef resample_16k_12k8
static const int16_t h_16k_12k8_q15[4*20] = {
      -61,   214,  -398,   417,     0, -1052,  2686, -4529,  5997, 26233,
     5997, -4529,  2686, -1052,     0,   417,  -398,   214,   -61,     0,

      -79,   180,  -213,     0,   598, -1522,  2389, -2427,     0, 24506,
    13068, -5289,  1873,     0,  -752,   763,  -457,   156,     0,   -28,

      -61,    92,     0,  -323,   861, -1361,  1317,     0, -3885, 19741,
    19741, -3885,     0,  1317, -1361,   861,  -323,     0,    92,   -61,

      -28,     0,   156,  -457,   763,  -752,     0,  1873, -5289, 13068,
    24506,     0, -2427,  2389, -1522,   598,     0,  -213,   180,   -79,
};
#endif /* resample_16k_12k8 */

#ifndef resample_32k_12k8
static const int16_t h_32k_12k8_q15[2*40] = {
      -30,   -31,    46,   107,     0,  -199,  -162,   209,   430,     0,
     -681,  -526,   658,  1343,     0, -2264, -1943,  2999,  9871, 13116,
     9871,  2999, -1943, -2264,     0,  1343,   658,  -526,  -681,     0,
      430,   209,  -162,  -199,     0,   107,    46,   -31,   -30,     0,

      -14,   -39,     0,    90,    78,  -106,  -229,     0,   382,   299,
     -376,  -761,     0,  1194,   937, -1214, -2644,     0,  6534, 12253,
    12253,  6534,     0, -2644, -1214,   937,  1194,     0,  -761,  -376,
      299,   382,     0,  -229,  -106,    78,    90,     0,   -39,   -14,
};
#endif /* resample_32k_12k8 */

#ifndef resample_24k_12k8
static const int16_t h_24k_12k8_q15[8*30] = {
      -50,    19,   143,   -93,  -290,   278,   485,  -658,  -701,  1396,
      901, -3019, -1042, 10276, 17488, 10276, -1042, -3019,   901,  1396,
     -701,  -658,   485,   278,  -290,   -93,   143,    19,   -50,     0,

      -46,     0,   141,   -45,  -305,   185,   543,  -501,  -854,  1153,
     1249, -2619, -1908,  8712, 17358, 11772,     0, -3319,   480,  1593,
     -504,  -796,   399,   367,  -261,  -142,   138,    40,   -52,    -5,

      -41,   -17,   133,     0,  -304,    91,   574,  -334,  -959,   878,
     1516, -2143, -2590,  7118, 16971, 13161,  1202, -3495,     0,  1731,
     -267,  -908,   287,   445,  -215,  -188,   125,    62,   -52,   -12,

      -34,   -30,   120,    41,  -291,     0,   577,  -164, -1015,   585,
     1697, -1618, -3084,  5534, 16337, 14406,  2544, -3526,  -523,  1800,
        0,  -985,   152,   509,  -156,  -230,   104,    83,   -48,   -19,

      -26,   -41,   103,    76,  -265,   -83,   554,     0, -1023,   288,
     1791, -1070, -3393,  3998, 15474, 15474,  3998, -3393, -1070,  1791,
      288, -1023,     0,   554,   -83,  -265,    76,   103,   -41,   -26,

      -19,   -48,    83,   104,  -230,  -156,   509,   152,  -985,     0,
     1800,  -523, -3526,  2544, 14406, 16337,  5534, -3084, -1618,  1697,
      585, -1015,  -164,   577,     0,  -291,    41,   120,   -30,   -34,

      -12,   -52,    62,   125,  -188,  -215,   445,   287,  -908,  -267,
     1731,     0, -3495,  1202, 13161, 16971,  7118, -2590, -2143,  1516,
      878,  -959,  -334,   574,    91,  -304,     0,   133,   -17,   -41,

       -5,   -52,    40,   138,  -142,  -261,   367,   399,  -796,  -504,
     1593,   480, -3319,     0, 11772, 17358,  8712, -1908, -2619,  1249,
     1153,  -854,  -501,   543,   185,  -305,   -45,   141,     0,   -46,
};
#endif /* resample_24k_12k8 */

#ifndef resample_48k_12k8
static const int16_t h_48k_12k8_q15[4*60] = {
      -13,   -25,   -20,    10,    51,    71,    38,   -47,  -133,  -145,
      -42,   139,   277,   242,     0,  -329,  -511,  -351,   144,   698,
      895,   450,  -535, -1510, -1697,  -521,  1999,  5138,  7737,  8744,
     7737,  5138,  1999,  -521, -1697, -1510,  -535,   450,   895,   698,
      144,  -351,  -511,  -329,     0,   242,   277,   139,   -42,  -145,
     -133,   -47,    38,    71,    51,    10,   -20,   -25,   -13,     0,

       -9,   -23,   -24,     0,    41,    71,    52,   -23,  -115,  -152,
      -78,    92,   254,   272,    76,  -251,  -493,  -427,     0,   576,
      900,   624,  -262, -1309, -1763,  -954,  1272,  4356,  7203,  8679,
     8169,  5886,  2767,     0, -1542, -1660,  -809,   240,   848,   796,
      292,  -252,  -507,  -398,   -82,   199,   288,   183,     0,  -130,
     -145,   -71,    20,    69,    60,    20,   -15,   -26,   -17,    -3,

       -6,   -20,   -26,    -8,    31,    67,    62,     0,   -94,  -152,
     -108,    45,   223,   287,   143,  -167,  -454,  -480,  -134,   439,
      866,   758,     0, -1071, -1748, -1295,   601,  3559,  6580,  8485,
     8485,  6580,  3559,   601, -1295, -1748, -1071,     0,   758,   866,
      439,  -134,  -480,  -454,  -167,   143,   287,   223,    45,  -108,
     -152,   -94,     0,    62,    67,    31,    -8,   -26,   -20,    -6,

       -3,   -17,   -26,   -15,    20,    60,    69,    20,   -71,  -145,
     -130,     0,   183,   288,   199,   -82,  -398,  -507,  -252,   292,
      796,   848,   240,  -809, -1660, -1542,     0,  2767,  5886,  8169,
     8679,  7203,  4356,  1272,  -954, -1763, -1309,  -262,   624,   900,
      576,     0,  -427,  -493,  -251,    76,   272,   254,    92,   -78,
     -152,  -115,   -23,    52,    71,    41,     0,   -24,   -23,    -9,
};
#endif /* resample_48k_12k8 */

#ifndef resample_96k_12k8
static const int16_t h_96k_12k8_q15[2*120] = {
       -3,    -7,   -10,   -13,   -13,   -10,    -4,     5,    15,    26,
       33,    36,    31,    19,     0,   -23,   -47,   -66,   -76,   -73,
      -54,   -21,    23,    70,   111,   139,   143,   121,    72,     0,
      -84,  -165,  -227,  -256,  -240,  -175,   -67,    72,   219,   349,
      433,   448,   379,   225,     0,  -268,  -536,  -755,  -874,  -848,
     -648,  -260,   301,  1000,  1780,  2569,  3290,  3869,  4243,  4372,
     4243,  3869,  3290,  2569,  1780,  1000,   301,  -260,  -648,  -848,
     -874,  -755,  -536,  -268,     0,   225,   379,   448,   433,   349,
      219,    72,   -67,  -175,  -240,  -256,  -227,  -165,   -84,     0,
       72,   121,   143,   139,   111,    70,    23,   -21,   -54,   -73,
      -76,   -66,   -47,   -23,     0,    19,    31,    36,    33,    26,
       15,     5,    -4,   -10,   -13,   -13,   -10,    -7,    -3,     0,

       -1,    -5,    -8,   -12,   -13,   -12,    -8,     0,    10,    21,
       30,    35,    34,    26,    10,   -11,   -35,   -58,   -73,   -76,
      -65,   -39,     0,    46,    92,   127,   144,   136,   100,    38,
      -41,  -125,  -199,  -246,  -254,  -214,  -126,     0,   146,   288,
      398,   450,   424,   312,   120,  -131,  -405,  -655,  -830,  -881,
     -771,  -477,     0,   636,  1384,  2178,  2943,  3601,  4084,  4340,
     4340,  4084,  3601,  2943,  2178,  1384,   636,     0,  -477,  -771,
     -881,  -830,  -655,  -405,  -131,   120,   312,   424,   450,   398,
      288,   146,     0,  -126,  -214,  -254,  -246,  -199,  -125,   -41,
       38,   100,   136,   144,   127,    92,    46,     0,   -39,   -65,
      -76,   -73,   -58,   -35,   -11,    10,    26,    34,    35,    30,
       21,    10,     0,    -8,   -12,   -13,   -12,    -8,    -5,    -1,
};
#endif /* resample_96k_12k8 */


/* Coefficients of the high-pass filter, Q30 */
enum { HP50_A1 = -2110217691, HP50_A2 = 1037111617, HP50_B1 = -2110535566, HP50_B2 = 1055267782 };

/**
 * High-pass 50Hz filtering, at 12.8 KHz samplerate
 * hp50            Biquad filter state
 * xn              Input sample, in fixed Q30
 * return          Filtered sample, in fixed Q30
 */
LC3_HOT static inline int32_t filter_hp50(
    struct lc3_ltpf_hp50_state *hp50, int32_t xn)
{
    int32_t yn;

    const int32_t a1 = HP50_A1, a2 = HP50_A2;
    const int32_t b1 = HP50_B1, b2 = HP50_B2;

    yn       = (hp50->s1 + (int64_t)xn * b2) >> 30;
    hp50->s1 = (hp50->s2 + (int64_t)xn * b1 - (int64_t)yn * a1);
    hp50->s2 = (           (int64_t)xn * b2 - (int64_t)yn * a2);

    return yn;
}

/**
 * Resample from 8 / 16 / 32 KHz to 12.8 KHz Template
 * p               Resampling factor with compared to 192 KHz (8, 4 or 2)
 * h               Arrange by phase coefficients table
 * hp50            High-Pass biquad filter state
 * x               [-d..-1] Previous, [0..ns-1] Current samples, Q15
 * y, n            [0..n-1] Output `n` processed samples, Q14
 *
 * The `x` vector is aligned on 32 bits
 * The number of previous samples `d` accessed on `x` is :
 *   d: { 10, 20, 40 } - 1 for resampling factors 8, 4 and 2.
 */
#if !defined(resample_8k_12k8) || !defined(resample_16k_12k8) \
    || !defined(resample_32k_12k8)
LC3_HOT static inline void resample_x64k_12k8(const int p, const int16_t *h,
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n)
{
    const int w = 2*(40 / p);

    x -= w - 1;

    for (int i = 0; i < 5*n; i += 5) {
        const int16_t *hn = h + (i % p) * w;
        const int16_t *xn = x + (i / p);
        int32_t un = 0;

        for (int k = 0; k < w; k += 10) {
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
        }

        int32_t yn = filter_hp50(hp50, un);
        *(y++) = (yn + (1 << 15)) >> 16;
    }
}
#endif

/**
 * Resample from 24 / 48 KHz to 12.8 KHz Template
 * p               Resampling factor with compared to 192 KHz (8 or 4)
 * h               Arrange by phase coefficients table
 * hp50            High-Pass biquad filter state
 * x               [-d..-1] Previous, [0..ns-1] Current samples, Q15
 * y, n            [0..n-1] Output `n` processed samples, Q14
 *
 * The `x` vector is aligned on 32 bits
 * The number of previous samples `d` accessed on `x` is :
 *   d: { 30, 60 } - 1 for resampling factors 8 and 4.
 */
#if !defined(resample_24k_12k8) || !defined(resample_48k_12k8) \
    || !defined(resample_96k_12k8)
LC3_HOT static inline void resample_x192k_12k8(const int p, const int16_t *h,
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n)
{
    const int w = 2*(120 / p);

    x -= w - 1;

    for (int i = 0; i < 15*n; i += 15) {
        const int16_t *hn = h + (i % p) * w;
        const int16_t *xn = x + (i / p);
        int32_t un = 0;

        for (int k = 0; k < w; k += 15) {
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
            un += *(xn++) * *(hn++);
        }

        int32_t yn = filter_hp50(hp50, un);
        *(y++) = (yn + (1 << 15)) >> 16;
    }
}
#endif

/**
 * Resample from 8 Khz to 12.8 KHz
 * hp50            High-Pass biquad filter state
 * x               [-10..-1] Previous, [0..ns-1] Current samples, Q15
 * y, n            [0..n-1] Output `n` processed samples, Q14
 *
 * The `x` vector is aligned on 32 bits
 */
#ifndef resample_8k_12k8
LC3_HOT static void resample_8k_12k8(
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n)
{
    resample_x64k_12k8(8, h_8k_12k8_q15, hp50, x, y, n);
}
#endif /* resample_8k_12k8 */

/**
 * Resample from 16 Khz to 12.8 KHz
 * hp50            High-Pass biquad filter state
 * x               [-20..-1] Previous, [0..ns-1] Current samples, in fixed Q15
 * y, n            [0..n-1] Output `n` processed samples, in fixed Q14
 *
 * The `x` vector is aligned on 32 bits
 */
#ifndef resample_16k_12k8
LC3_HOT static void resample_16k_12k8(
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n)
{
    resample_x64k_12k8(4, h_16k_12k8_q15, hp50, x, y, n);
}
#endif /* resample_16k_12k8 */

/**
 * Resample from 32 Khz to 12.8 KHz
 * hp50            High-Pass biquad filter state
 * x               [-30..-1] Previous, [0..ns-1] Current samples, in fixed Q15
 * y, n            [0..n-1] Output `n` processed samples, in fixed Q14
 *
 * The `x` vector is aligned on 32 bits
 */
#ifndef resample_32k_12k8
LC3_HOT static void resample_32k_12k8(
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n)
{
    resample_x64k_12k8(2, h_32k_12k8_q15, hp50, x, y, n);
}
#endif /* resample_32k_12k8 */

/**
 * Resample from 24 Khz to 12.8 KHz
 * hp50            High-Pass biquad filter state
 * x               [-30..-1] Previous, [0..ns-1] Current samples, in fixed Q15
 * y, n            [0..n-1] Output `n` processed samples, in fixed Q14
 *
 * The `x` vector is aligned on 32 bits
 */
#ifndef resample_24k_12k8
LC3_HOT static void resample_24k_12k8(
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n)
{
    resample_x192k_12k8(8, h_24k_12k8_q15, hp50, x, y, n);
}
#endif /* resample_24k_12k8 */

/**
 * Resample from 48 Khz to 12.8 KHz
 * hp50            High-Pass biquad filter state
 * x               [-60..-1] Previous, [0..ns-1] Current samples, in fixed Q15
 * y, n            [0..n-1] Output `n` processed samples, in fixed Q14
 *
* The `x` vector is aligned on 32 bits
*/
#ifndef resample_48k_12k8
LC3_HOT static void resample_48k_12k8(
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n)
{
    resample_x192k_12k8(4, h_48k_12k8_q15, hp50, x, y, n);
}
#endif /* resample_48k_12k8 */

/**
 * Resample from 96 Khz to 12.8 KHz
 * hp50            High-Pass biquad filter state
 * x               [-120..-1] Previous, [0..ns-1] Current samples, in fixed Q15
 * y, n            [0..n-1] Output `n` processed samples, in fixed Q14
 *
* The `x` vector is aligned on 32 bits
*/
#ifndef resample_96k_12k8
LC3_HOT static void resample_96k_12k8(
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n)
{
    resample_x192k_12k8(2, h_96k_12k8_q15, hp50, x, y, n);
}
#endif /* resample_96k_12k8 */

/**
* Resample to 6.4 KHz
* x               [-3..-1] Previous, [0..n-1] Current samples
* y, n            [0..n-1] Output `n` processed samples
*
* The `x` vector is aligned on 32 bits
 */
#ifndef resample_6k4
LC3_HOT static void resample_6k4(const int16_t *x, int16_t *y, int n)
{
    static const int16_t h[] = { 18477, 15424, 8105 };
    const int16_t *ye = y + n;

    for (x--; y < ye; x += 2)
        *(y++) = (x[0] * h[0] + (x[-1] + x[1]) * h[1]
                              + (x[-2] + x[2]) * h[2]) >> 16;
}
#endif /* resample_6k4 */

/**
 * LTPF Resample to 12.8 KHz implementations for each samplerates
 */

static void (* const resample_12k8[])
    (struct lc3_ltpf_hp50_state *, const int16_t *, int16_t *, int ) =
{
    [LC3_SRATE_8K    ] = resample_8k_12k8,
    [LC3_SRATE_16K   ] = resample_16k_12k8,
    [LC3_SRATE_24K   ] = resample_24k_12k8,
    [LC3_SRATE_32K   ] = resample_32k_12k8,
    [LC3_SRATE_48K   ] = resample_48k_12k8,
    [LC3_SRATE_48K_HR] = resample_48k_12k8,
    [LC3_SRATE_96K_HR] = resample_96k_12k8,
};


/* ----------------------------------------------------------------------------
 *  Analysis
 * -------------------------------------------------------------------------- */

/**
 * Return dot product of 2 vectors
 * a, b, n         The 2 vectors of size `n` (> 0 and <= 128)
 * return          sum( a[i] * b[i] ), i = [0..n-1]
 *
 * The size `n` of vectors must be multiple of 16, and less or equal to 128
*/
#ifndef dot
LC3_HOT static inline float dot(const int16_t *a, const int16_t *b, int n)
{
    int64_t v = 0;

    for (int i = 0; i < (n >> 4); i++)
        for (int j = 0; j < 16; j++)
            v += *(a++) * *(b++);

    int32_t v32 = (v + (1 << 5)) >> 6;
    return (float)v32;
}
#endif /* dot */

/**
 * Return vector of correlations
 * a, b, n         The 2 vector of size `n` (> 0 and <= 128)
 * y, nc           Output the correlation vector of size `nc`
 *
 * The first vector `a` is aligned of 32 bits
 * The size `n` of vectors is multiple of 16, and less or equal to 128
 */
#ifndef correlate
LC3_HOT static void correlate(
    const int16_t *a, const int16_t *b, int n, float *y, int nc)
{
    for (const float *ye = y + nc; y < ye; )
        *(y++) = dot(a, b--, n);
}
#endif /* correlate */

/**
 * Search the maximum value and returns its argument
 * x, n            The input vector of size `n`
 * x_max           Return the maximum value
 * return          Return the argument of the maximum
 */
LC3_HOT static int argmax(const float *x, int n, float *x_max)
{
    int arg = 0;

    *x_max = x[arg = 0];
    for (int i = 1; i < n; i++)
        if (*x_max < x[i])
            *x_max = x[arg = i];

    return arg;
}

/**
 * Search the maximum weithed value and returns its argument
 * x, n            The input vector of size `n`
 * w_incr          Increment of the weight
 * x_max, xw_max   Return the maximum not weighted value
 * return          Return the argument of the weigthed maximum
 */
LC3_HOT static int argmax_weighted(
    const float *x, int n, float w_incr, float *x_max)
{
    int arg;

    float xw_max = (*x_max = x[arg = 0]);
    float w = 1 + w_incr;

    for (int i = 1; i < n; i++, w += w_incr)
        if (xw_max < x[i] * w)
            xw_max = (*x_max = x[arg = i]) * w;

    return arg;
}

/* Phases of the interpolation filter */
static const int16_t h4_q15[][4] __attribute__((aligned(8))) = {
    { 6877, 19121,  6877,     0 }, { 3506, 18025, 11000,   220 },
    { 1300, 15048, 15048,  1300 }, {  220, 11000, 18025,  3506 } };

/**
 * Interpolate from pitch detected value
 * x, n            [-2..-1] Previous, [0..n] Current input
 * d               The phase of interpolation (0 to 3)
 * return          The interpolated vector
 *
 * The size `n` of vectors must be multiple of 4
 */
LC3_HOT static void interpolate(const int16_t *x, int n, int d, int16_t *y)
{
    const int16_t *h = h4_q15[d];
    int16_t x3 = x[-2], x2 = x[-1], x1, x0;

    x1 = (*x++);
    for (const int16_t *ye = y + n; y < ye; ) {
        int32_t yn;

        yn = (x0 = *(x++)) * h[0] + x1 * h[1] + x2 * h[2] + x3 * h[3];
        *(y++) = yn >> 15;

        yn = (x3 = *(x++)) * h[0] + x0 * h[1] + x1 * h[2] + x2 * h[3];
        *(y++) = yn >> 15;

        yn = (x2 = *(x++)) * h[0] + x3 * h[1] + x0 * h[2] + x1 * h[3];
        *(y++) = yn >> 15;

        yn = (x1 = *(x++)) * h[0] + x2 * h[1] + x3 * h[2] + x0 * h[3];
        *(y++) = yn >> 15;
    }
}

/**
 * Interpolate autocorrelation
 * x               [-4..-1] Previous, [0..4] Current input
 * d               The phase of interpolation (-3 to 3)
 * return          The interpolated value
 */
LC3_HOT static float interpolate_corr(const float *x, int d)
{
    static const float h4[][8] = {
        {  1.53572770e-02, -4.72963246e-02,  8.35788573e-02,  8.98638285e-01,
           8.35788573e-02, -4.72963246e-02,  1.53572770e-02,                 },
        {  2.74547165e-03,  4.59833449e-03, -7.54404636e-02,  8.17488686e-01,
           3.30182571e-01, -1.05835916e-01,  2.86823405e-02, -2.87456116e-03 },
        { -3.00125103e-03,  2.95038503e-02, -1.30305021e-01,  6.03297008e-01,
           6.03297008e-01, -1.30305021e-01,  2.95038503e-02, -3.00125103e-03 },
        { -2.87456116e-03,  2.86823405e-02, -1.05835916e-01,  3.30182571e-01,
           8.17488686e-01, -7.54404636e-02,  4.59833449e-03,  2.74547165e-03 },
    };

    const float *h = h4[(4+d) % 4];

    float y = d < 0 ? x[-4] * *(h++) :
              d > 0 ? x[ 4] * *(h+7) : 0;

    y += x[-3] * h[0] + x[-2] * h[1] + x[-1] * h[2] + x[0] * h[3] +
         x[ 1] * h[4] + x[ 2] * h[5] + x[ 3] * h[6];

    return y;
}

/**
 * Pitch detection algorithm
 * ltpf            Context of analysis
 * x, n            [-114..-17] Previous, [0..n-1] Current 6.4KHz samples
 * tc              Return the pitch-lag estimation
 * return          True when pitch present
 *
 * The `x` vector is aligned on 32 bits
 */
static bool detect_pitch(struct lc3_ltpf_analysis *ltpf,
    const int16_t *x, int n, int *tc)
{
    float rm1, rm2;
    float r[98];

    const int r0 = 17, nr = 98;
    int k0 = LC3_MAX(   0, ltpf->tc-4);
    int nk = LC3_MIN(nr-1, ltpf->tc+4) - k0 + 1;

    correlate(x, x - r0, n, r, nr);

    int t1 = argmax_weighted(r, nr, -.5f/(nr-1), &rm1);
    int t2 = k0 + argmax(r + k0, nk, &rm2);

    const int16_t *x1 = x - (r0 + t1);
    const int16_t *x2 = x - (r0 + t2);

    float nc1 = rm1 <= 0 ? 0 :
        rm1 / sqrtf(dot(x, x, n) * dot(x1, x1, n));

    float nc2 = rm2 <= 0 ? 0 :
        rm2 / sqrtf(dot(x, x, n) * dot(x2, x2, n));

    int t1sel = nc2 <= 0.85f * nc1;
    ltpf->tc = (t1sel ? t1 : t2);

    *tc = r0 + ltpf->tc;
    return (t1sel ? nc1 : nc2) > 0.6f;
}

/**
 * Pitch-lag parameter
 * x, n            [-232..-28] Previous, [0..n-1] Current 12.8KHz samples, Q14
 * tc              Pitch-lag estimation
 * pitch           The pitch value, in fixed .4
 * return          The bitstream pitch index value
 *
 * The `x` vector is aligned on 32 bits
 */
static int refine_pitch(const int16_t *x, int n, int tc, int *pitch)
{
    float r[17], rm;
    int e, f;

    int r0 = LC3_MAX( 32, 2*tc - 4);
    int nr = LC3_MIN(228, 2*tc + 4) - r0 + 1;

    correlate(x, x - (r0 - 4), n, r, nr + 8);

    e = r0 + argmax(r + 4, nr, &rm);
    const float *re = r + (e - (r0 - 4));

    float dm = interpolate_corr(re, f = 0);
    for (int i = 1; i <= 3; i++) {
        float d;

        if (e >= 127 && ((i & 1) | (e >= 157)))
            continue;

        if ((d = interpolate_corr(re, i)) > dm)
            dm = d, f = i;

        if (e > 32 && (d = interpolate_corr(re, -i)) > dm)
            dm = d, f = -i;
    }

    e -=   (f < 0);
    f += 4*(f < 0);

    *pitch = 4*e + f;
    return e < 127 ? 4*e +  f       - 128 :
           e < 157 ? 2*e + (f >> 1) + 126 : e + 283;
}

/**
 * LTPF Analysis
 */
bool lc3_ltpf_analyse(
    enum lc3_dt dt, enum lc3_srate sr, struct lc3_ltpf_analysis *ltpf,
    const int16_t *x, struct lc3_ltpf_data *data)
{
    /* --- Resampling to 12.8 KHz --- */

    int z_12k8 = sizeof(ltpf->x_12k8) / sizeof(*ltpf->x_12k8);
    int n_12k8 = (1 + dt) * 32;

    memmove(ltpf->x_12k8, ltpf->x_12k8 + n_12k8,
        (z_12k8 - n_12k8) * sizeof(*ltpf->x_12k8));

    int16_t *x_12k8 = ltpf->x_12k8 + (z_12k8 - n_12k8);

    resample_12k8[sr](&ltpf->hp50, x, x_12k8, n_12k8);

    x_12k8 -= (dt == LC3_DT_7M5 ? 44 : 24);

    /* --- Resampling to 6.4 KHz --- */

    int z_6k4 = sizeof(ltpf->x_6k4) / sizeof(*ltpf->x_6k4);
    int n_6k4 = n_12k8 >> 1;

    memmove(ltpf->x_6k4, ltpf->x_6k4 + n_6k4,
        (z_6k4 - n_6k4) * sizeof(*ltpf->x_6k4));

    int16_t *x_6k4 = ltpf->x_6k4 + (z_6k4 - n_6k4);

    resample_6k4(x_12k8, x_6k4, n_6k4);

    /* --- Enlarge for small frame size --- */

    if (dt == LC3_DT_2M5) {
        x_12k8 -= n_12k8, x_6k4 -= n_6k4;
        n_12k8 += n_12k8; n_6k4 += n_6k4;
    }

    /* --- Pitch detection --- */

    int tc, pitch = 0;
    float nc = 0;

    bool pitch_present = detect_pitch(ltpf, x_6k4, n_6k4, &tc);

    if (pitch_present) {
        int16_t u[128], v[128];

        data->pitch_index = refine_pitch(x_12k8, n_12k8, tc, &pitch);

        interpolate(x_12k8, n_12k8, 0, u);
        interpolate(x_12k8 - (pitch >> 2), n_12k8, pitch & 3, v);

        nc = dot(u, v, n_12k8) / sqrtf(dot(u, u, n_12k8) * dot(v, v, n_12k8));
    }

    /* --- Activation --- */

     if (ltpf->active) {
        int pitch_diff =
            LC3_MAX(pitch, ltpf->pitch) - LC3_MIN(pitch, ltpf->pitch);
        float nc_diff = nc - ltpf->nc[0];

        data->active = !lc3_hr(sr) && pitch_present &&
            ((nc > 0.9f) || (nc > 0.84f && pitch_diff < 8 && nc_diff > -0.1f));

     } else {
         data->active = !lc3_hr(sr) && pitch_present &&
            ( (dt == LC3_DT_10M || ltpf->nc[1] > 0.94f) &&
              (ltpf->nc[0] > 0.94f && nc > 0.94f) );
     }

     ltpf->active = data->active;
     ltpf->pitch = pitch;
     ltpf->nc[1] = ltpf->nc[0];
     ltpf->nc[0] = nc;

     return pitch_present;
}


/* ----------------------------------------------------------------------------
 *  Synthesis
 * -------------------------------------------------------------------------- */

/**
 * Width of synthesis filter
 */

#define MAX_FILTER_WIDTH \
    (LC3_MAX_SRATE_HZ / 4000)


/**
 * Synthesis filter template
 * xh, nh          History ring buffer of filtered samples
 * lag             Lag parameter in the ring buffer
 * x0              w-1 previous input samples
 * x, n            Current samples as input, filtered as output
 * c, w            Coefficients `den` then `num`, and width of filter
 * fade            Fading mode of filter  -1: Out  1: In  0: None
 */
LC3_HOT static inline void synthesize_template(
    const float *xh, int nh, int lag,
    const float *x0, float *x, int n,
    const float *c, const int w, int fade)
{
    float g = (float)(fade <= 0);
    float g_incr = (float)((fade > 0) - (fade < 0)) / n;
    float u[MAX_FILTER_WIDTH];

    /* --- Load previous samples --- */

    lag += (w >> 1);

    const float *y = x - xh < lag ? x + (nh - lag) : x - lag;
    const float *y_end = xh + nh - 1;

    for (int j = 0; j < w-1; j++) {

        u[j] = 0;

        float yi = *y, xi = *(x0++);
        y = y < y_end ? y + 1 : xh;

        for (int k = 0; k <= j; k++)
            u[j-k] -= yi * c[k];

        for (int k = 0; k <= j; k++)
            u[j-k] += xi * c[w+k];
    }

    u[w-1] = 0;

    /* --- Process by filter length --- */

    for (int i = 0; i < n; i += w)
        for (int j = 0; j < w; j++, g += g_incr) {

            float yi = *y, xi = *x;
            y = y < y_end ? y + 1 : xh;

            for (int k = 0; k < w; k++)
                u[(j+(w-1)-k)%w] -= yi * c[k];

            for (int k = 0; k < w; k++)
                u[(j+(w-1)-k)%w] += xi * c[w+k];

            *(x++) = xi - g * u[j];
            u[j] = 0;
        }
}

/**
 * Synthesis filter for each samplerates (width of filter)
 */


LC3_HOT static void synthesize_4(const float *xh, int nh, int lag,
    const float *x0, float *x, int n, const float *c, int fade)
{
    synthesize_template(xh, nh, lag, x0, x, n, c, 4, fade);
}

LC3_HOT static void synthesize_6(const float *xh, int nh, int lag,
    const float *x0, float *x, int n, const float *c, int fade)
{
    synthesize_template(xh, nh, lag, x0, x, n, c, 6, fade);
}

LC3_HOT static void synthesize_8(const float *xh, int nh, int lag,
    const float *x0, float *x, int n, const float *c, int fade)
{
    synthesize_template(xh, nh, lag, x0, x, n, c, 8, fade);
}

LC3_HOT static void synthesize_12(const float *xh, int nh, int lag,
    const float *x0, float *x, int n, const float *c, int fade)
{
    synthesize_template(xh, nh, lag, x0, x, n, c, 12, fade);
}

static void (* const synthesize[])(const float *, int, int,
    const float *, float *, int, const float *, int) =
{
    [LC3_SRATE_8K ] = synthesize_4,
    [LC3_SRATE_16K] = synthesize_4,
    [LC3_SRATE_24K] = synthesize_6,
    [LC3_SRATE_32K] = synthesize_8,
    [LC3_SRATE_48K] = synthesize_12,
};


/**
 * LTPF Synthesis
 */
void lc3_ltpf_synthesize(enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    lc3_ltpf_synthesis_t *ltpf, const lc3_ltpf_data_t *data,
    const float *xh, float *x)
{
    int nh = lc3_ns(dt, sr) + lc3_nh(dt, sr);

    /* --- Filter parameters --- */

    int p_idx = data ? data->pitch_index : 0;
    int pitch =
        p_idx >= 440 ? (((p_idx     ) - 283) << 2)  :
        p_idx >= 380 ? (((p_idx >> 1) -  63) << 2) + (((p_idx & 1)) << 1) :
                       (((p_idx >> 2) +  32) << 2) + (((p_idx & 3)) << 0)  ;

    pitch = (pitch * lc3_ns(LC3_DT_10M, sr) + 64) / 128;

    int nbits = (nbytes*8 * (1 + LC3_DT_10M)) / (1 + dt);
    if (dt == LC3_DT_2M5)
      nbits = (6 * nbits + 5) / 10;
    if (dt == LC3_DT_5M)
      nbits -= 160;

    int g_idx = LC3_MAX(nbits / 80, (int)(3 + sr)) - (3 + sr);
    bool active = data && data->active && g_idx < 4;

    int w = LC3_MAX(4, lc3_ns_4m[sr] >> 4);
    float c[2 * MAX_FILTER_WIDTH];

    for (int i = 0; i < w; i++) {
        float g = active ? 0.4f - 0.05f * g_idx : 0;
        c[  i] = g * lc3_ltpf_cden[sr][pitch & 3][(w-1)-i];
        c[w+i] = 0.85f * g * lc3_ltpf_cnum[sr][LC3_MIN(g_idx, 3)][(w-1)-i];
    }

    /* --- Transition handling --- */

    int ns = lc3_ns(dt, sr);
    int nt = ns / (1 + dt);
    float x0[2][MAX_FILTER_WIDTH];

    memcpy(x0[0], ltpf->x, (w-1) * sizeof(float));
    memcpy(ltpf->x, x + ns - (w-1), (w-1) * sizeof(float));

    if (active)
        memcpy(x0[1], x + nt-(w-1), (w-1) * sizeof(float));

    if (!ltpf->active && active)
        synthesize[sr](xh, nh, pitch/4, x0[0], x, nt, c, 1);
    else if (ltpf->active && !active)
        synthesize[sr](xh, nh, ltpf->pitch/4, x0[0], x, nt, ltpf->c, -1);
    else if (ltpf->active && active && ltpf->pitch == pitch)
        synthesize[sr](xh, nh, pitch/4, x0[0], x, nt, c, 0);
    else if (ltpf->active && active) {
        synthesize[sr](xh, nh, ltpf->pitch/4, x0[0], x, nt, ltpf->c, -1);
        synthesize[sr](xh, nh, pitch/4,
            (x <= xh ? x + nh : x) - (w-1), x, nt, c, 1);
    }

    /* --- Remainder --- */

    if (active && ns > nt)
        synthesize[sr](xh, nh, pitch/4, x0[1], x + nt, ns-nt, c, 0);

    /* --- Update state --- */

    ltpf->active = active;
    ltpf->pitch = pitch;
    memcpy(ltpf->c, c, 2*w * sizeof(*ltpf->c));
}


/* ----------------------------------------------------------------------------
 *  Bitstream data
 * -------------------------------------------------------------------------- */

/**
 * LTPF disable
 */
void lc3_ltpf_disable(struct lc3_ltpf_data *data)
{
    data->active = false;
}

/**
 * Return number of bits coding the bitstream data
 */
int lc3_ltpf_get_nbits(bool pitch)
{
    return 1 + 10 * pitch;
}

/**
 * Put bitstream data
 */
void lc3_ltpf_put_data(lc3_bits_t *bits,
    const struct lc3_ltpf_data *data)
{
    lc3_put_bit(bits, data->active);
    lc3_put_bits(bits, data->pitch_index, 9);
}

/**
 * Get bitstream data
 */
void lc3_ltpf_get_data(lc3_bits_t *bits,
    struct lc3_ltpf_data *data)
{
    data->active = lc3_get_bit(bits);
    data->pitch_index = lc3_get_bits(bits, 9);
}


/* ----------------------------------------------------------------------------
 *  Integer synthesis (fast decoder, lc3_fast_decode 1)
 *
 *  The same filter as lc3_ltpf_synthesize() on samples in Q10 (int32), with
 *  the coefficient tables in Q31 (the float tables of tables.c times 2^31,
 *  exact) and one mulh per product. The context keeps its coefficients and
 *  last input samples in the float arrays of lc3_ltpf_synthesis_t, as int32.
 * -------------------------------------------------------------------------- */

static const int32_t ltpf_cden_8k_q31[4][4] = {
    { 450714848, 1253115904, 450714848, 0, },
    { 229779008, 1181277056, 720890112, 14385689, },
    { 85193144, 986169408, 986169408, 85193144, },
    { 14385689, 720890112, 1181277056, 229779008, },
};
static const int32_t ltpf_cnum_8k_q31[4][4] = {
    { 1293562112, 901429696, -40446232, 0, },
    { 1287366784, 901429696, -34250824, 0, },
    { 1281567744, 901429696, -28451776, 0, },
    { 1276122880, 901429696, -23006930, 0, },
};
static const int32_t ltpf_cden_16k_q31[4][4] = {
    { 450714848, 1253115904, 450714848, 0, },
    { 229779008, 1181277056, 720890112, 14385689, },
    { 85193144, 986169408, 986169408, 85193144, },
    { 14385689, 720890112, 1181277056, 229779008, },
};
static const int32_t ltpf_cnum_16k_q31[4][4] = {
    { 1293562112, 901429696, -40446232, 0, },
    { 1287366784, 901429696, -34250824, 0, },
    { 1281567744, 901429696, -28451776, 0, },
    { 1276122880, 901429696, -23006930, 0, },
};
static const int32_t ltpf_cden_24k_q31[4][6] = {
    { 135768896, 538440640, 797555968, 538440640, 135768896, 0, },
    { 74287304, 426600992, 778766016, 641399808, 217560032, 9155890, },
    { 32979910, 316613152, 724616704, 724616704, 316613152, 32979910, },
    { 9155890, 217560032, 641399808, 778766016, 426600992, 74287304, },
};
static const int32_t ltpf_cnum_24k_q31[4][6] = {
    { 856780608, 1104345344, 215689600, -27464038, -3376446, 0, },
    { 847962880, 1100331776, 224024400, -23450520, -2893537, 0, },
    { 839632704, 1096516608, 231892272, -19635368, -2431219, 0, },
    { 831740608, 1092880640, 239340784, -15999370, -1987606, 0, },
};
static const int32_t ltpf_cden_32k_q31[4][8] = {
    { 62285656, 242635040, 475028544, 584955136, 475028544, 242635040, 62285656, 0, },
    { 36574940, 187314336, 421209120, 577509440, 520764576, 301887520, 96097256, 6715246, },
    { 18390350, 138002080, 362425824, 555649792, 555649792, 362425824, 138002080, 18390350, },
    { 6715246, 96097256, 301887520, 520764576, 577509440, 421209120, 187314336, 36574940, },
};
static const int32_t ltpf_cnum_32k_q31[4][8] = {
    { 640461120, 999183168, 452259520, 80890992, -21811908, -5445763, -683532, 0, },
    { 632183552, 991985856, 457299296, 87320440, -18668660, -4677879, -589031, 0, },
    { 624367808, 985149952, 462021856, 93417792, -15666957, -3939335, -497555, 0, },
    { 616966848, 978640256, 466460704, 99215656, -12793556, -3227527, -408849, 0, },
};
static const int32_t ltpf_cden_48k_q31[4][12] = {
    { 23243490, 77502024, 164849472, 266616656, 349523680, 381558752, 349523680, 266616656, 164849472, 77502024, 23243490, 0, },
    { 15121302, 60552648, 140596720, 241516320, 332520448, 379486656, 363248416, 290533408, 190082912, 96622888, 33449500, 4380270, },
    { 8905611, 45865040, 117740848, 215815968, 312686592, 373327104, 373327104, 312686592, 215815968, 117740848, 45865040, 8905611, },
    { 4380270, 33449500, 96622888, 190082912, 290533408, 363248416, 379486656, 332520448, 241516320, 140596720, 60552648, 15121302, },
};
static const int32_t ltpf_cnum_48k_q31[4][12] = {
    { 425494624, 756879488, 539811968, 305833088, 122508168, 19957352, -15517771, -6813278, -2409124, -623405, -91715, 0, },
    { 418911648, 748325120, 539015936, 309488352, 127323176, 23813958, -13299169, -5855556, -2076000, -538611, -79456, 0, },
    { 412705568, 740225920, 538206656, 312910368, 131879808, 27486532, -11174906, -4933467, -1753551, -456095, -67458, 0, },
    { 406837632, 732536576, 537387776, 316123680, 136203664, 30992558, -9136360, -4043887, -1440880, -375673, -55703, 0, },
};

#define LTPF_TAB_Q31(t, s) { t##_##s##_q31[0], t##_##s##_q31[1], t##_##s##_q31[2], t##_##s##_q31[3] }

static const int32_t *const ltpf_cden_q31[LC3_NUM_SRATE][4] = {
    [LC3_SRATE_8K ] = LTPF_TAB_Q31(ltpf_cden, 8k),
    [LC3_SRATE_16K] = LTPF_TAB_Q31(ltpf_cden, 16k),
    [LC3_SRATE_24K] = LTPF_TAB_Q31(ltpf_cden, 24k),
    [LC3_SRATE_32K] = LTPF_TAB_Q31(ltpf_cden, 32k),
    [LC3_SRATE_48K] = LTPF_TAB_Q31(ltpf_cden, 48k),
};

static const int32_t *const ltpf_cnum_q31[LC3_NUM_SRATE][4] = {
    [LC3_SRATE_8K ] = LTPF_TAB_Q31(ltpf_cnum, 8k),
    [LC3_SRATE_16K] = LTPF_TAB_Q31(ltpf_cnum, 16k),
    [LC3_SRATE_24K] = LTPF_TAB_Q31(ltpf_cnum, 24k),
    [LC3_SRATE_32K] = LTPF_TAB_Q31(ltpf_cnum, 32k),
    [LC3_SRATE_48K] = LTPF_TAB_Q31(ltpf_cnum, 48k),
};

/**
 * Synthesis filter template, as synthesize_template(), samples in Q10,
 * coefficients in Q31, the fading gain in Q30.
 * Direct form: output i is the sum of mulh(y[i-m] << 1, -c[w-1-m]) and
 * mulh(x[i-m] << 1, c[2w-1-m]) over the last w samples. The last numerator
 * tap c[w] is always 0 and is skipped. The samples are shifted into history
 * buffers, a block of w at a time, the lagged input being read ahead of
 * its use (the lag is larger than w and the lagged samples are final).
 */
static inline void synthesize_fx_template(
    const int32_t *xh, int nh, int lag,
    const int32_t *x0, int32_t *x, int n,
    const int32_t *c, const int w, int fade)
{
#if LC3_XTENSA_SIMD
    lc3_xt_ltpf_synthesize(xh, nh, lag, x0, x, n, c, w, fade);
#else
    int32_t g = fade <= 0 ? 1 << 30 : 0;
    int32_t g_incr = fade ? ((fade > 0 ? 1 : -1) * ((1 << 30) + n/2) / n) : 0;
    int32_t yb[2*MAX_FILTER_WIDTH], xb[2*MAX_FILTER_WIDTH];

    lag += (w >> 1);

    const int32_t *y = x - xh < lag ? x + (nh - lag) : x - lag;
    const int32_t *y_end = xh + nh - 1;

    /* --- Load previous samples --- */

    for (int j = 0; j < w-1; j++) {
        yb[j] = *y << 1;
        xb[j] = x0[j] << 1;
        y = y < y_end ? y + 1 : xh;
    }

    /* --- Process by filter length --- */

    for (int i = 0; i < n; i += w) {

        int a = y_end - y + 1;
        a = a < w ? a : w;

        for (int j = 0; j < a; j++)
            yb[w-1+j] = y[j] << 1;
        for (int j = a; j < w; j++)
            yb[w-1+j] = xh[j-a] << 1;
        y = a < w ? xh + (w-a) : (y + w > y_end ? xh : y + w);

        for (int j = 0; j < w; j++)
            xb[w-1+j] = x[j] << 1;

        for (int j = 0; j < w; j++, g += g_incr) {

            int32_t u = 0;

#pragma GCC unroll 12
            for (int m = 0; m < w; m++)
                u -= lc3_mulh(yb[w-1+j-m], c[w-1-m]);

#pragma GCC unroll 12
            for (int m = 0; m < w-1; m++)
                u += lc3_mulh(xb[w-1+j-m], c[2*w-1-m]);

            int32_t xi = x[j];
            x[j] = fade ? xi - lc3_mulh(u << 2, g) : xi - u;
        }

        x += w;

        for (int j = 0; j < w-1; j++) {
            yb[j] = yb[w+j];
            xb[j] = xb[w+j];
        }
    }
#endif
}

static void synthesize_fx_4(const int32_t *xh, int nh, int lag,
    const int32_t *x0, int32_t *x, int n, const int32_t *c, int fade)
{
    synthesize_fx_template(xh, nh, lag, x0, x, n, c, 4, fade);
}

static void synthesize_fx_6(const int32_t *xh, int nh, int lag,
    const int32_t *x0, int32_t *x, int n, const int32_t *c, int fade)
{
    synthesize_fx_template(xh, nh, lag, x0, x, n, c, 6, fade);
}

static void synthesize_fx_8(const int32_t *xh, int nh, int lag,
    const int32_t *x0, int32_t *x, int n, const int32_t *c, int fade)
{
    synthesize_fx_template(xh, nh, lag, x0, x, n, c, 8, fade);
}

static void synthesize_fx_12(const int32_t *xh, int nh, int lag,
    const int32_t *x0, int32_t *x, int n, const int32_t *c, int fade)
{
    synthesize_fx_template(xh, nh, lag, x0, x, n, c, 12, fade);
}

static void (* const synthesize_fx[])(const int32_t *, int, int,
    const int32_t *, int32_t *, int, const int32_t *, int) =
{
    [LC3_SRATE_8K ] = synthesize_fx_4,
    [LC3_SRATE_16K] = synthesize_fx_4,
    [LC3_SRATE_24K] = synthesize_fx_6,
    [LC3_SRATE_32K] = synthesize_fx_8,
    [LC3_SRATE_48K] = synthesize_fx_12,
};

/**
 * LTPF synthesis on int32 samples (Q10), as lc3_ltpf_synthesize()
 */
void lc3_ltpf_synthesize_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    lc3_ltpf_synthesis_t *ltpf, const lc3_ltpf_data_t *data,
    const int32_t *xh, int32_t *x)
{
    /* g = 0.4 - 0.05 g_idx, and 0.85 g, in Q31 */
    static const int32_t gden_q31[4] = { 858993459, 751619277, 644245094, 536870912 };
    static const int32_t gnum_q31[4] = { 730144440, 638876385, 547608330, 456340275 };

    lc3_i32a *ltpf_c = (lc3_i32a *)ltpf->c, *ltpf_x = (lc3_i32a *)ltpf->x;
    int nh = lc3_ns(dt, sr) + lc3_nh(dt, sr);

    /* --- Filter parameters --- */

    int p_idx = data ? data->pitch_index : 0;
    int pitch =
        p_idx >= 440 ? (((p_idx     ) - 283) << 2)  :
        p_idx >= 380 ? (((p_idx >> 1) -  63) << 2) + (((p_idx & 1)) << 1) :
                       (((p_idx >> 2) +  32) << 2) + (((p_idx & 3)) << 0)  ;

    pitch = (pitch * lc3_ns(LC3_DT_10M, sr) + 64) / 128;

    int nbits = (nbytes*8 * (1 + LC3_DT_10M)) / (1 + dt);
    if (dt == LC3_DT_2M5)
      nbits = (6 * nbits + 5) / 10;
    if (dt == LC3_DT_5M)
      nbits -= 160;

    int g_idx = LC3_MAX(nbits / 80, (int)(3 + sr)) - (3 + sr);
    bool active = data && data->active && g_idx < 4;

    int w = LC3_MAX(4, lc3_ns_4m[sr] >> 4);
    int32_t c[2 * MAX_FILTER_WIDTH];

    for (int i = 0; i < w; i++) {
        c[  i] = active ? (int32_t)(((int64_t)gden_q31[g_idx] *
            ltpf_cden_q31[sr][pitch & 3][(w-1)-i] + (1 << 30)) >> 31) : 0;
        c[w+i] = active ? (int32_t)(((int64_t)gnum_q31[g_idx] *
            ltpf_cnum_q31[sr][LC3_MIN(g_idx, 3)][(w-1)-i] + (1 << 30)) >> 31) : 0;
    }

    /* --- Transition handling --- */

    int ns = lc3_ns(dt, sr);
    int nt = ns / (1 + dt);
    int32_t x0[2][MAX_FILTER_WIDTH];

    memcpy(x0[0], ltpf_x, (w-1) * sizeof(int32_t));
    memcpy(ltpf_x, x + ns - (w-1), (w-1) * sizeof(int32_t));

    if (active)
        memcpy(x0[1], x + nt-(w-1), (w-1) * sizeof(int32_t));

    if (!ltpf->active && active)
        synthesize_fx[sr](xh, nh, pitch/4, x0[0], x, nt, c, 1);
    else if (ltpf->active && !active)
        synthesize_fx[sr](xh, nh, ltpf->pitch/4, x0[0], x, nt, ltpf_c, -1);
    else if (ltpf->active && active && ltpf->pitch == pitch)
        synthesize_fx[sr](xh, nh, pitch/4, x0[0], x, nt, c, 0);
    else if (ltpf->active && active) {
        synthesize_fx[sr](xh, nh, ltpf->pitch/4, x0[0], x, nt, ltpf_c, -1);
        synthesize_fx[sr](xh, nh, pitch/4,
            (x <= xh ? x + nh : x) - (w-1), x, nt, c, 1);
    }

    /* --- Remainder --- */

    if (active && ns > nt)
        synthesize_fx[sr](xh, nh, pitch/4, x0[1], x + nt, ns-nt, c, 0);

    /* --- Update state --- */

    ltpf->active = active;
    ltpf->pitch = pitch;
    memcpy(ltpf_c, c, 2*w * sizeof(int32_t));
}


/* ----------------------------------------------------------------------------
 *  Integer analysis (fast encoder, lc3_fast_encode 1)
 * -------------------------------------------------------------------------- */

static void resample_12k8_fx(enum lc3_srate sr,
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n);
static void scale_down_fx(int16_t *x, int n, int nbits);
static void shift_down_fx(int16_t *x, int n, uint32_t t, int nbits);
static uint32_t resample_6k4_fx(const int16_t *x, int16_t *y, int n);
static void dot3_fx(const int16_t *a, const int16_t *b, int n, int32_t y[3]);
static bool detect_pitch_fx(struct lc3_ltpf_analysis_fx *ltpf, const int16_t *x, int n, int *tc);
static int refine_pitch_fx(const int16_t *x, int n, int tc, int *pitch);
static int32_t dot_fx(const int16_t *a, const int16_t *b, int n);
static int normalize_fx(int32_t r, int32_t e0, int32_t e1);

/**
 * LTPF analysis, see lc3_ltpf_analyse()
 */
bool lc3_ltpf_analyse_fx(
    enum lc3_dt dt, enum lc3_srate sr, struct lc3_ltpf_analysis_fx *ltpf,
    const int16_t *x, struct lc3_ltpf_data *data, int16_t *work)
{
    const int nh = sizeof(ltpf->x_12k8) / sizeof(*ltpf->x_12k8);
    int n = (1 + dt) * 32;

    /* --- Resampling to 12.8 KHz, then 6.4 KHz with the 114 previous samples --- */

    /* w: the 12.8 KHz signal, nh + 128 values. After it the 6.4 KHz one, 114 + 64 values from x_6k4 - 114 on, and the
     * interpolated vectors u and v. w, x_6k4 - 114, u and v are aligned for the vector kernels */
    int16_t *w = (int16_t *)LC3_SIMD_ALIGN(work) + 8;
    int16_t *x_6k4 = w + nh + 128 + 4 + 114;
    int16_t *u = x_6k4 - 114 + 192, *v = u + 128;

    w[-4] = w[-3] = w[-2] = w[-1] = 0;  /* the correlations go by 4 lags, past the last one */
    memcpy(w, ltpf->x_12k8, sizeof(ltpf->x_12k8));
    resample_12k8_fx(sr, &ltpf->hp50, x, w + nh, n);
    memcpy(ltpf->x_12k8, w + n, sizeof(ltpf->x_12k8));

    int16_t *x_12k8 = w + nh - (dt == LC3_DT_7M5 ? 44 : 24);

    uint32_t t_6k4 = resample_6k4_fx(x_12k8 - 2*114, x_6k4 - 114, 114 + n/2);
    x_6k4[-116] = x_6k4[-115] = 0;

    /* --- Pitch detection --- */

    int tc, pitch = 0, nc = 0;

    shift_down_fx(x_6k4 - 114, 114 + n/2, t_6k4, 12);
    bool pitch_present = detect_pitch_fx(ltpf, x_6k4, n/2, &tc);

    if (pitch_present) {
        scale_down_fx(x_12k8 - 232, 232 + n + 1, 11);     /* interpolate() reads x[n] */
        data->pitch_index = refine_pitch_fx(x_12k8, n, tc, &pitch);

#if LC3_XTENSA_SIMD
        lc3_xt_interpolate(x_12k8 - 2, u, n >> 3, h4_q15[0]);
        lc3_xt_interpolate(x_12k8 - (pitch >> 2) - 2, v, n >> 3, h4_q15[pitch & 3]);
#else
        interpolate(x_12k8, n, 0, u);
        interpolate(x_12k8 - (pitch >> 2), n, pitch & 3, v);
#endif

        int32_t d[3];
        dot3_fx(u, v, n, d);
        nc = normalize_fx(d[0], d[1], d[2]);
    }

    /* --- Activation: 0.94, 0.9, 0.84 and 0.1 in Q15 --- */

    if (ltpf->active)
        data->active = pitch_present && (nc > 29491 ||
            (nc > 27525 && LC3_ABS(pitch - ltpf->pitch) < 8 && nc - ltpf->nc[0] > -3277));
    else
        data->active = pitch_present && (dt == LC3_DT_10M || ltpf->nc[1] > 30802) &&
            ltpf->nc[0] > 30802 && nc > 30802;

    ltpf->active = data->active;
    ltpf->pitch = pitch;
    ltpf->nc[1] = ltpf->nc[0];
    ltpf->nc[0] = nc;

    return pitch_present;
}

/**
 * Null gain of the synthesis filter, see lc3_ltpf_synthesize()
 */
bool lc3_ltpf_null_gain(enum lc3_dt dt, enum lc3_srate sr, int nbytes)
{
    int nbits = (nbytes*8 * (1 + LC3_DT_10M)) / (1 + dt);

    return nbits / 80 >= 4 + (int)(3 + sr);
}

/**
 * Resampling to 12.8 KHz, as resample_12k8[], in one function for all the rates
 */
static void resample_12k8_fx(enum lc3_srate sr,
    struct lc3_ltpf_hp50_state *hp50, const int16_t *x, int16_t *y, int n)
{
#if defined(resample_8k_12k8) || defined(resample_16k_12k8)
    resample_12k8[sr](hp50, x, y, n);
#else
    /* h: `p` phases of `w` coefficients, a multiple of 10; `step` phases between two outputs */
    static const struct { const int16_t *h; uint8_t w, log2_p, step; } r[] = {
        [LC3_SRATE_8K ] = { h_8k_12k8_q15,  10, 3,  5 },
        [LC3_SRATE_16K] = { h_16k_12k8_q15, 20, 2,  5 },
        [LC3_SRATE_24K] = { h_24k_12k8_q15, 30, 3, 15 },
        [LC3_SRATE_32K] = { h_32k_12k8_q15, 40, 1,  5 },
        [LC3_SRATE_48K] = { h_48k_12k8_q15, 60, 2, 15 },
    };

    const int16_t *h = r[sr].h;
    int w = r[sr].w, log2_p = r[sr].log2_p, step = r[sr].step;

    x -= w - 1;

#if LC3_XTENSA_SIMD
    static const int32_t hp50_coef[4] = { HP50_B2, HP50_B1, HP50_A1, HP50_A2 };

    /* the phases, aligned and padded to multiples of 32 coefficients (at most 256 in all), and the output of the
     * filter: the work buffer has room for both after y */
    int n32 = (w + 31) >> 5;
    int16_t *hp = LC3_SIMD_ALIGN(y + n);
    int32_t *u = (int32_t *)(hp + 256);

    for (int k = 0; k < 1 << log2_p; k++) {
        memcpy(hp + k * 32*n32, h + k * w, w * sizeof(*hp));
        memset(hp + k * 32*n32 + w, 0, (32*n32 - w) * sizeof(*hp));
    }

    lc3_xt_resample(hp, x, n32, u, n, (const int[2]){ step, log2_p });
    lc3_xt_hp50((int64_t *)hp50, u, y, n, hp50_coef);
#else
    int hp = 1 << (log2_p - 1), w2 = w >> 1;

    for (int i = 0; n > 0; n--, i += step) {
        int ph = i & ((1 << log2_p) - 1);
        const int16_t *hn = h + ph * w, *he = hn + w;
        const int16_t *xn = x + (i >> log2_p);
        int32_t un = 0;

        /* the phases 0 and p/2 are symmetric: the first about the tap w/2 - 1, with a null last tap */
        if (!(ph & (hp - 1))) {
            const int16_t *xe = xn + w - 1 - !ph;
            uint32_t us = ph ? 0 : -(uint32_t)(xn[w2 - 1] * hn[w2 - 1]);
            for (he = hn + w2; hn < he; hn += 5, xn += 5, xe -= 5) {
                us += (uint32_t)((xn[0] + xe[ 0]) * hn[0]);
                us += (uint32_t)((xn[1] + xe[-1]) * hn[1]);
                us += (uint32_t)((xn[2] + xe[-2]) * hn[2]);
                us += (uint32_t)((xn[3] + xe[-3]) * hn[3]);
                us += (uint32_t)((xn[4] + xe[-4]) * hn[4]);
            }
            un = (int32_t)us;
        } else
        for ( ; hn < he; hn += 10, xn += 10) {
            un += xn[0] * hn[0]; un += xn[1] * hn[1];
            un += xn[2] * hn[2]; un += xn[3] * hn[3];
            un += xn[4] * hn[4]; un += xn[5] * hn[5];
            un += xn[6] * hn[6]; un += xn[7] * hn[7];
            un += xn[8] * hn[8]; un += xn[9] * hn[9];
        }

        *(y++) = (filter_hp50(hp50, un) + (1 << 15)) >> 16;
    }
#endif
#endif
}

/**
 * Shift of the samples right, rounded, until they are within 2^nbits
 */
static void scale_down_fx(int16_t *x, int n, int nbits)
{
#if LC3_XTENSA_SIMD
    shift_down_fx(x, n, lc3_xt_magnitude_s16(x, n), nbits);
#else
    typedef uint32_t __attribute__((may_alias)) u32a_t;
    uint32_t t = 0;
    int i = 0;

    /* x ^ 2x has its highest bit one above that of the magnitude; two samples a word */
    if ((uintptr_t)x & 2)
        t = (uint32_t)(x[0] ^ (x[0] << 1)), i = 1;
    for ( ; i + 4 <= n; i += 4) {
        uint32_t a = *(const u32a_t *)(x + i), b = *(const u32a_t *)(x + i + 2);
        t |= (a ^ (a << 1)) | (b ^ (b << 1));
    }
    for ( ; i < n; i++)
        t |= (uint32_t)(x[i] ^ (x[i] << 1));

    shift_down_fx(x, n, ((t | t >> 16) & 0xfffe) >> 1, nbits);
#endif
}

/**
 * The same, from a value t that has the highest bit of the largest magnitude
 */
static void shift_down_fx(int16_t *x, int n, uint32_t t, int nbits)
{
    int sh = t >> nbits ? 32 - nbits - __builtin_clz(t) : 0;
    if (!sh)
        return;

#if LC3_XTENSA_SIMD
    /* on the aligned blocks that hold x: up to 7 values are shifted on each side */
    int i0 = ((uintptr_t)x & 15) >> 1;
    lc3_xt_shift_down_s16(x - i0, (i0 + n + 7) >> 3, sh, (const int16_t[2]){ 1 << (sh - 1), 1 });
#else
    for (int i = 0; i < n; i++)
        x[i] = (x[i] + (1 << (sh - 1))) >> sh;
#endif
}

/**
 * Resampling to 6.4 KHz, as resample_6k4(), with the taps H6K4_0 (middle), H6K4_1 and H6K4_2
 * return          A value with the highest bit of the largest magnitude
 */
static uint32_t resample_6k4_fx(const int16_t *x, int16_t *y, int n)
{
    enum { H6K4_0 = 18477, H6K4_1 = 15424, H6K4_2 = 8105 };

#if LC3_XTENSA_SIMD
    static const int16_t c[4] __attribute__((aligned(8))) = { H6K4_2, H6K4_1, H6K4_0 };
    lc3_xt_resample_6k4(x - 3, y, (n + 7) >> 3, c);
    return lc3_xt_magnitude_s16(y, n);
#else
    const int16_t *ye = y + n;
    uint32_t t = 0;

    for (x--; y < ye; x += 2) {
        int32_t v = (x[0] * H6K4_0 + (x[-1] + x[1]) * H6K4_1 + (x[-2] + x[2]) * H6K4_2) >> 16;
        *(y++) = v;
        t |= (uint32_t)(v ^ (v << 1));
    }

    return (t & 0xfffe) >> 1;
#endif
}

/**
 * Dot products a.b, a.a and b.b
 */
static void dot3_fx(const int16_t *a, const int16_t *b, int n, int32_t y[3])
{
#if LC3_XTENSA_SIMD
    lc3_xt_correlate(a, b, n >> 5, y, 1, 0);
    y[1] = lc3_xt_energy(a, n >> 3), y[2] = lc3_xt_energy(b, n >> 3);
#else
    int32_t ab = 0, aa = 0, bb = 0;
    for (const int16_t *ae = a + n; a < ae; a++, b++) {
        int32_t u = *a, v = *b;
        ab += u * v, aa += u * u, bb += v * v;
    }
    y[0] = ab, y[1] = aa, y[2] = bb;
#endif
}

/**
 * Correlations of n samples (a multiple of 4) of a at 4 lags:
 * y[k] = sum( a[i] * b[i-k] )
 */
static inline void correlate_4_fx(const int16_t *a, const int16_t *b, int n, int32_t y[4])
{
    int32_t y0 = 0, y1 = 0, y2 = 0, y3 = 0, v;
    int32_t b1 = b[-1], b2 = b[-2], b3 = b[-3], b0;

    for (const int16_t *ae = a + n; a < ae; a += 4, b += 4) {
        v = a[0], b0 = b[0];
        y0 += v * b0, y1 += v * b1, y2 += v * b2, y3 += v * b3;
        v = a[1], b3 = b[1];
        y0 += v * b3, y1 += v * b0, y2 += v * b1, y3 += v * b2;
        v = a[2], b2 = b[2];
        y0 += v * b2, y1 += v * b3, y2 += v * b0, y3 += v * b1;
        v = a[3], b1 = b[3];
        y0 += v * b1, y1 += v * b2, y2 += v * b3, y3 += v * b0;
    }

    y[0] = y0, y[1] = y1, y[2] = y2, y[3] = y3;
}

/**
 * Correlations of a and b at nc lags, rounded up to a multiple of 4
 */
static __attribute__((noinline)) void correlate_fx(
    const int16_t *a, const int16_t *b, int n, int32_t *y, int nc)
{
#if LC3_XTENSA_SIMD
    /* a aligned, with zeros up to a multiple of 32 */
    int16_t aa[128 + 16] LC3_SIMD_ALIGNED;
    memcpy(aa, a, n * sizeof(*a));
    memset(aa + n, 0, (-n & 31) * sizeof(*a));
    lc3_xt_correlate(aa, b, (n + 31) >> 5, y, nc, -2);
#else
    for ( ; nc > 0; nc -= 4, b -= 4, y += 4)
        correlate_4_fx(a, b, n, y);
#endif
}

static int32_t dot_fx(const int16_t *a, const int16_t *b, int n)
{
#if LC3_XTENSA_SIMD
    (void)b;    /* only called with a = b */
    return lc3_xt_energy(a, n >> 3);
#else
    int32_t v = 0;
    for (const int16_t *ae = a + n; a < ae; a += 4, b += 4)
        v += a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    return v;
#endif
}

/**
 * Normalized correlation r / sqrt(e0 e1) in Q15, 0 when negative or when an
 * energy is null
 */
static int normalize_fx(int32_t r, int32_t e0, int32_t e1)
{
    if (r <= 0 || e0 <= 0 || e1 <= 0)
        return 0;

    /* p = e0 e1 / 2^(2 k) in [2^30, 2^32) when it is large, and its square root */
    uint64_t e = (uint64_t)(uint32_t)e0 * (uint32_t)e1;
    int k = (uint32_t)(e >> 32) ? (33 - __builtin_clz((uint32_t)(e >> 32))) >> 1 : 0;
    uint32_t p = (uint32_t)(e >> (2*k)), d = 0;

    for (uint32_t b = 1u << 15; b; b >>= 1)
        if ((d + b) * (d + b) <= p)
            d += b;

    uint32_t q = (uint32_t)(((uint64_t)(uint32_t)r << 15) >> k) / d;
    return LC3_MIN(q, 32767);
}

/**
 * Pitch detection, see detect_pitch()
 */
static bool detect_pitch_fx(struct lc3_ltpf_analysis_fx *ltpf,
    const int16_t *x, int n, int *tc)
{
    const int r0 = 17, nr = 98;
    int32_t r[100];

    correlate_fx(x, x - r0, n, r, nr);

    /* weights 1 - 0.5 i / (nr-1), in Q32 / 2 */
    int t1 = 0;
    int32_t rw_max = r[0] >> 1, w = INT32_MAX;
    for (int i = 1; i < nr; i++) {
        w -= 11069503;      /* 2^31 / 194 */
        int32_t rw = (int32_t)(((int64_t)r[i] * w) >> 32);
        if (rw_max < rw)
            rw_max = rw, t1 = i;
    }

    int t2 = LC3_MAX(0, ltpf->tc - 4);
    for (int i = t2 + 1; i <= LC3_MIN(nr-1, ltpf->tc + 4); i++)
        if (r[t2] < r[i])
            t2 = i;

    const int16_t *x1 = x - (r0 + t1), *x2 = x - (r0 + t2);
    int32_t e = dot_fx(x, x, n);
    int nc1 = normalize_fx(r[t1], e, dot_fx(x1, x1, n));
    int nc2 = t2 == t1 ? nc1 : normalize_fx(r[t2], e, dot_fx(x2, x2, n));

    bool t1sel = nc2 * 20 <= nc1 * 17;
    ltpf->tc = t1sel ? t1 : t2;

    *tc = r0 + ltpf->tc;
    return (t1sel ? nc1 : nc2) > 19661;
}

/**
 * Interpolated correlation, see interpolate_corr()
 */
static int32_t interpolate_corr_fx(const int32_t *x, int d)
{
    static const int32_t h4[][8] = {        /* Q31 */
        {   32979513, -101567946,  179484729, 1929811018,
           179484729, -101567946,   32979513,          0 },
        {    5895855,    9874848, -162007161, 1755543543,
           709061672, -227280900,   61594859,   -6173072 },
        {   -6445137,   63359036, -279827891, 1295570458,
          1295570458, -279827891,   63359036,   -6445137 },
        {   -6173072,   61594859, -227280900,  709061672,
          1755543543, -162007161,    9874848,    5895855 },
    };

    const int32_t *h = h4[d & 3];
    x -= d < 0 ? 4 : 3;

    int32_t y = 0;
    for (int i = 0; i < 7 + (d != 0); i++)
        y += (int32_t)(((int64_t)x[i] * h[i]) >> 32);
    return y;
}

/**
 * Pitch-lag parameter, see refine_pitch()
 */
static int refine_pitch_fx(const int16_t *x, int n, int tc, int *pitch)
{
    int32_t r[20];

    int r0 = LC3_MAX( 32, 2*tc - 4);
    int nr = LC3_MIN(228, 2*tc + 4) - r0 + 1;

#if LC3_XTENSA_SIMD
    correlate_fx(x, x - (r0 - 4), n, r, nr + 8);
#else
    correlate_fx(x, x - (r0 - 4), n, r, (nr + 8) & ~3);
    if ((nr + 8) & 3)
        for (int i = (nr + 8) & ~3; i < nr + 8; i++)
            r[i] = dot_fx(x, x - (r0 - 4) - i, n);
#endif

    uint32_t t = 1;
    for (int i = 0; i < nr + 8; i++)
        t |= (uint32_t)(r[i] ^ (r[i] >> 31));
    int sh = LC3_MAX(__builtin_clz(t) - 2, 0);
    for (int i = 0; i < nr + 8; i++)
        r[i] = (int32_t)((uint32_t)r[i] << sh);

    int e = 0, f = 0;
    for (int i = 1; i < nr; i++)
        if (r[4+e] < r[4+i])
            e = i;

    const int32_t *re = r + 4 + e;
    e += r0;

    int32_t dm = interpolate_corr_fx(re, 0), d;
    for (int i = 1; i <= 3; i++) {
        if (e >= 127 && ((i & 1) | (e >= 157)))
            continue;

        if ((d = interpolate_corr_fx(re, i)) > dm)
            dm = d, f = i;

        if (e > 32 && (d = interpolate_corr_fx(re, -i)) > dm)
            dm = d, f = -i;
    }

    e -=   (f < 0);
    f += 4*(f < 0);

    *pitch = 4*e + f;
    return e < 127 ? 4*e +  f       - 128 :
           e < 157 ? 2*e + (f >> 1) + 126 : e + 283;
}
