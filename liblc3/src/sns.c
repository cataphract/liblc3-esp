/* Modified by cataphract, 2026: integer SNS analysis for the fast encoder and integer SNS synthesis for the fast
 * decoder, appended. */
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

#include "sns.h"
#include "tables.h"
#if LC3_S3_VECTOR
#include "dec.h"
#endif


/* ----------------------------------------------------------------------------
 *  DCT-16
 * -------------------------------------------------------------------------- */

/**
 * Matrix of DCT-16 coefficients
 *
 * M[n][k] = 2f cos( Pi k (2n + 1) / 2N )
 *
 *   k = [0..N-1], n = [0..N-1], N = 16
 *   f = sqrt(1/4N) for k=0, sqrt(1/2N) otherwise
 */
static const float dct16_m[16][16] = {

    {  2.50000000e-01,  3.51850934e-01,  3.46759961e-01,  3.38329500e-01,
       3.26640741e-01,  3.11806253e-01,  2.93968901e-01,  2.73300467e-01,
       2.50000000e-01,  2.24291897e-01,  1.96423740e-01,  1.66663915e-01,
       1.35299025e-01,  1.02631132e-01,  6.89748448e-02,  3.46542923e-02 },

    {  2.50000000e-01,  3.38329500e-01,  2.93968901e-01,  2.24291897e-01,
       1.35299025e-01,  3.46542923e-02, -6.89748448e-02, -1.66663915e-01,
      -2.50000000e-01, -3.11806253e-01, -3.46759961e-01, -3.51850934e-01,
      -3.26640741e-01, -2.73300467e-01, -1.96423740e-01, -1.02631132e-01 },

     { 2.50000000e-01,  3.11806253e-01,  1.96423740e-01,  3.46542923e-02,
      -1.35299025e-01, -2.73300467e-01, -3.46759961e-01, -3.38329500e-01,
      -2.50000000e-01, -1.02631132e-01,  6.89748448e-02,  2.24291897e-01,
       3.26640741e-01,  3.51850934e-01,  2.93968901e-01,  1.66663915e-01 },

     { 2.50000000e-01,  2.73300467e-01,  6.89748448e-02, -1.66663915e-01,
      -3.26640741e-01, -3.38329500e-01, -1.96423740e-01,  3.46542923e-02,
       2.50000000e-01,  3.51850934e-01,  2.93968901e-01,  1.02631132e-01,
      -1.35299025e-01, -3.11806253e-01, -3.46759961e-01, -2.24291897e-01 },

    {  2.50000000e-01,  2.24291897e-01, -6.89748448e-02, -3.11806253e-01,
      -3.26640741e-01, -1.02631132e-01,  1.96423740e-01,  3.51850934e-01,
       2.50000000e-01, -3.46542923e-02, -2.93968901e-01, -3.38329500e-01,
      -1.35299025e-01,  1.66663915e-01,  3.46759961e-01,  2.73300467e-01 },

    {  2.50000000e-01,  1.66663915e-01, -1.96423740e-01, -3.51850934e-01,
      -1.35299025e-01,  2.24291897e-01,  3.46759961e-01,  1.02631132e-01,
      -2.50000000e-01, -3.38329500e-01, -6.89748448e-02,  2.73300467e-01,
       3.26640741e-01,  3.46542923e-02, -2.93968901e-01, -3.11806253e-01 },

    {  2.50000000e-01,  1.02631132e-01, -2.93968901e-01, -2.73300467e-01,
       1.35299025e-01,  3.51850934e-01,  6.89748448e-02, -3.11806253e-01,
      -2.50000000e-01,  1.66663915e-01,  3.46759961e-01,  3.46542923e-02,
      -3.26640741e-01, -2.24291897e-01,  1.96423740e-01,  3.38329500e-01 },

    {  2.50000000e-01,  3.46542923e-02, -3.46759961e-01, -1.02631132e-01,
       3.26640741e-01,  1.66663915e-01, -2.93968901e-01, -2.24291897e-01,
       2.50000000e-01,  2.73300467e-01, -1.96423740e-01, -3.11806253e-01,
       1.35299025e-01,  3.38329500e-01, -6.89748448e-02, -3.51850934e-01 },

    {  2.50000000e-01, -3.46542923e-02, -3.46759961e-01,  1.02631132e-01,
       3.26640741e-01, -1.66663915e-01, -2.93968901e-01,  2.24291897e-01,
       2.50000000e-01, -2.73300467e-01, -1.96423740e-01,  3.11806253e-01,
       1.35299025e-01, -3.38329500e-01, -6.89748448e-02,  3.51850934e-01 },

    {  2.50000000e-01, -1.02631132e-01, -2.93968901e-01,  2.73300467e-01,
       1.35299025e-01, -3.51850934e-01,  6.89748448e-02,  3.11806253e-01,
      -2.50000000e-01, -1.66663915e-01,  3.46759961e-01, -3.46542923e-02,
      -3.26640741e-01,  2.24291897e-01,  1.96423740e-01, -3.38329500e-01 },

    {  2.50000000e-01, -1.66663915e-01, -1.96423740e-01,  3.51850934e-01,
      -1.35299025e-01, -2.24291897e-01,  3.46759961e-01, -1.02631132e-01,
      -2.50000000e-01,  3.38329500e-01, -6.89748448e-02, -2.73300467e-01,
       3.26640741e-01, -3.46542923e-02, -2.93968901e-01,  3.11806253e-01 },

    {  2.50000000e-01, -2.24291897e-01, -6.89748448e-02,  3.11806253e-01,
      -3.26640741e-01,  1.02631132e-01,  1.96423740e-01, -3.51850934e-01,
       2.50000000e-01,  3.46542923e-02, -2.93968901e-01,  3.38329500e-01,
      -1.35299025e-01, -1.66663915e-01,  3.46759961e-01, -2.73300467e-01 },

    {  2.50000000e-01, -2.73300467e-01,  6.89748448e-02,  1.66663915e-01,
      -3.26640741e-01,  3.38329500e-01, -1.96423740e-01, -3.46542923e-02,
       2.50000000e-01, -3.51850934e-01,  2.93968901e-01, -1.02631132e-01,
      -1.35299025e-01,  3.11806253e-01, -3.46759961e-01,  2.24291897e-01 },

    {  2.50000000e-01, -3.11806253e-01,  1.96423740e-01, -3.46542923e-02,
      -1.35299025e-01,  2.73300467e-01, -3.46759961e-01,  3.38329500e-01,
      -2.50000000e-01,  1.02631132e-01,  6.89748448e-02, -2.24291897e-01,
       3.26640741e-01, -3.51850934e-01,  2.93968901e-01, -1.66663915e-01 },

    {  2.50000000e-01, -3.38329500e-01,  2.93968901e-01, -2.24291897e-01,
       1.35299025e-01, -3.46542923e-02, -6.89748448e-02,  1.66663915e-01,
      -2.50000000e-01,  3.11806253e-01, -3.46759961e-01,  3.51850934e-01,
      -3.26640741e-01,  2.73300467e-01, -1.96423740e-01,  1.02631132e-01 },

    {  2.50000000e-01, -3.51850934e-01,  3.46759961e-01, -3.38329500e-01,
       3.26640741e-01, -3.11806253e-01,  2.93968901e-01, -2.73300467e-01,
       2.50000000e-01, -2.24291897e-01,  1.96423740e-01, -1.66663915e-01,
       1.35299025e-01, -1.02631132e-01,  6.89748448e-02, -3.46542923e-02 },

};

/**
 * Forward DCT-16 transformation
 * x, y            Input and output 16 values
 */
LC3_HOT static void dct16_forward(const float *x, float *y)
{
    for (int i = 0, j; i < 16; i++)
        for (y[i] = 0, j = 0; j < 16; j++)
            y[i] += x[j] * dct16_m[j][i];
}

/**
 * Inverse DCT-16 transformation
 * x, y            Input and output 16 values
 */
LC3_HOT static void dct16_inverse(const float *x, float *y)
{
    for (int i = 0, j; i < 16; i++)
        for (y[i] = 0, j = 0; j < 16; j++)
            y[i] += x[j] * dct16_m[i][j];
}


/* ----------------------------------------------------------------------------
 *  Scale factors
 * -------------------------------------------------------------------------- */

/**
 * Scale factors
 * dt, sr          Duration and samplerate of the frame
 * nbytes          Size in bytes of the frame
 * eb              Energy estimation per bands
 * att             1: Attack detected  0: Otherwise
 * scf             Output 16 scale factors
 */
LC3_HOT static void compute_scale_factors(
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    const float *eb, bool att, float *scf)
{
    /* Pre-emphasis gain table :
     * Ge[b] = 10 ^ (b * g_tilt) / 630 , b = [0..63] */

    static const float ge_14[LC3_MAX_BANDS] = { /* g_tilt = 14 */
        1.00000000e+00, 1.05250029e+00, 1.10775685e+00, 1.16591440e+00,
        1.22712524e+00, 1.29154967e+00, 1.35935639e+00, 1.43072299e+00,
        1.50583635e+00, 1.58489319e+00, 1.66810054e+00, 1.75567629e+00,
        1.84784980e+00, 1.94486244e+00, 2.04696827e+00, 2.15443469e+00,
        2.26754313e+00, 2.38658979e+00, 2.51188643e+00, 2.64376119e+00,
        2.78255940e+00, 2.92864456e+00, 3.08239924e+00, 3.24422608e+00,
        3.41454887e+00, 3.59381366e+00, 3.78248991e+00, 3.98107171e+00,
        4.19007911e+00, 4.41005945e+00, 4.64158883e+00, 4.88527357e+00,
        5.14175183e+00, 5.41169527e+00, 5.69581081e+00, 5.99484250e+00,
        6.30957344e+00, 6.64082785e+00, 6.98947321e+00, 7.35642254e+00,
        7.74263683e+00, 8.14912747e+00, 8.57695899e+00, 9.02725178e+00,
        9.50118507e+00, 1.00000000e+01, 1.05250029e+01, 1.10775685e+01,
        1.16591440e+01, 1.22712524e+01, 1.29154967e+01, 1.35935639e+01,
        1.43072299e+01, 1.50583635e+01, 1.58489319e+01, 1.66810054e+01,
        1.75567629e+01, 1.84784980e+01, 1.94486244e+01, 2.04696827e+01,
        2.15443469e+01, 2.26754313e+01, 2.38658979e+01, 2.51188643e+01 };

    static const float ge_18[LC3_MAX_BANDS] = { /* g_tilt = 18 */
        1.00000000e+00, 1.06800043e+00, 1.14062492e+00, 1.21818791e+00,
        1.30102522e+00, 1.38949549e+00, 1.48398179e+00, 1.58489319e+00,
        1.69266662e+00, 1.80776868e+00, 1.93069773e+00, 2.06198601e+00,
        2.20220195e+00, 2.35195264e+00, 2.51188643e+00, 2.68269580e+00,
        2.86512027e+00, 3.05994969e+00, 3.26802759e+00, 3.49025488e+00,
        3.72759372e+00, 3.98107171e+00, 4.25178630e+00, 4.54090961e+00,
        4.84969343e+00, 5.17947468e+00, 5.53168120e+00, 5.90783791e+00,
        6.30957344e+00, 6.73862717e+00, 7.19685673e+00, 7.68624610e+00,
        8.20891416e+00, 8.76712387e+00, 9.36329209e+00, 1.00000000e+01,
        1.06800043e+01, 1.14062492e+01, 1.21818791e+01, 1.30102522e+01,
        1.38949549e+01, 1.48398179e+01, 1.58489319e+01, 1.69266662e+01,
        1.80776868e+01, 1.93069773e+01, 2.06198601e+01, 2.20220195e+01,
        2.35195264e+01, 2.51188643e+01, 2.68269580e+01, 2.86512027e+01,
        3.05994969e+01, 3.26802759e+01, 3.49025488e+01, 3.72759372e+01,
        3.98107171e+01, 4.25178630e+01, 4.54090961e+01, 4.84969343e+01,
        5.17947468e+01, 5.53168120e+01, 5.90783791e+01, 6.30957344e+01 };

    static const float ge_22[LC3_MAX_BANDS] = { /* g_tilt = 22 */
        1.00000000e+00, 1.08372885e+00, 1.17446822e+00, 1.27280509e+00,
        1.37937560e+00, 1.49486913e+00, 1.62003281e+00, 1.75567629e+00,
        1.90267705e+00, 2.06198601e+00, 2.23463373e+00, 2.42173704e+00,
        2.62450630e+00, 2.84425319e+00, 3.08239924e+00, 3.34048498e+00,
        3.62017995e+00, 3.92329345e+00, 4.25178630e+00, 4.60778348e+00,
        4.99358789e+00, 5.41169527e+00, 5.86481029e+00, 6.35586411e+00,
        6.88803330e+00, 7.46476041e+00, 8.08977621e+00, 8.76712387e+00,
        9.50118507e+00, 1.02967084e+01, 1.11588399e+01, 1.20931568e+01,
        1.31057029e+01, 1.42030283e+01, 1.53922315e+01, 1.66810054e+01,
        1.80776868e+01, 1.95913107e+01, 2.12316686e+01, 2.30093718e+01,
        2.49359200e+01, 2.70237760e+01, 2.92864456e+01, 3.17385661e+01,
        3.43959997e+01, 3.72759372e+01, 4.03970086e+01, 4.37794036e+01,
        4.74450028e+01, 5.14175183e+01, 5.57226480e+01, 6.03882412e+01,
        6.54444792e+01, 7.09240702e+01, 7.68624610e+01, 8.32980665e+01,
        9.02725178e+01, 9.78309319e+01, 1.06022203e+02, 1.14899320e+02,
        1.24519708e+02, 1.34945600e+02, 1.46244440e+02, 1.58489319e+02 };

    static const float ge_26[LC3_MAX_BANDS] = { /* g_tilt = 26 */
        1.00000000e+00, 1.09968890e+00, 1.20931568e+00, 1.32987103e+00,
        1.46244440e+00, 1.60823388e+00, 1.76855694e+00, 1.94486244e+00,
        2.13874364e+00, 2.35195264e+00, 2.58641621e+00, 2.84425319e+00,
        3.12779366e+00, 3.43959997e+00, 3.78248991e+00, 4.15956216e+00,
        4.57422434e+00, 5.03022373e+00, 5.53168120e+00, 6.08312841e+00,
        6.68954879e+00, 7.35642254e+00, 8.08977621e+00, 8.89623710e+00,
        9.78309319e+00, 1.07583590e+01, 1.18308480e+01, 1.30102522e+01,
        1.43072299e+01, 1.57335019e+01, 1.73019574e+01, 1.90267705e+01,
        2.09235283e+01, 2.30093718e+01, 2.53031508e+01, 2.78255940e+01,
        3.05994969e+01, 3.36499270e+01, 3.70044512e+01, 4.06933843e+01,
        4.47500630e+01, 4.92111475e+01, 5.41169527e+01, 5.95118121e+01,
        6.54444792e+01, 7.19685673e+01, 7.91430346e+01, 8.70327166e+01,
        9.57089124e+01, 1.05250029e+02, 1.15742288e+02, 1.27280509e+02,
        1.39968963e+02, 1.53922315e+02, 1.69266662e+02, 1.86140669e+02,
        2.04696827e+02, 2.25102829e+02, 2.47543082e+02, 2.72220379e+02,
        2.99357729e+02, 3.29200372e+02, 3.62017995e+02, 3.98107171e+02 };

    static const float ge_30[LC3_MAX_BANDS] = { /* g_tilt = 30 */
        1.00000000e+00, 1.11588399e+00, 1.24519708e+00, 1.38949549e+00,
        1.55051578e+00, 1.73019574e+00, 1.93069773e+00, 2.15443469e+00,
        2.40409918e+00, 2.68269580e+00, 2.99357729e+00, 3.34048498e+00,
        3.72759372e+00, 4.15956216e+00, 4.64158883e+00, 5.17947468e+00,
        5.77969288e+00, 6.44946677e+00, 7.19685673e+00, 8.03085722e+00,
        8.96150502e+00, 1.00000000e+01, 1.11588399e+01, 1.24519708e+01,
        1.38949549e+01, 1.55051578e+01, 1.73019574e+01, 1.93069773e+01,
        2.15443469e+01, 2.40409918e+01, 2.68269580e+01, 2.99357729e+01,
        3.34048498e+01, 3.72759372e+01, 4.15956216e+01, 4.64158883e+01,
        5.17947468e+01, 5.77969288e+01, 6.44946677e+01, 7.19685673e+01,
        8.03085722e+01, 8.96150502e+01, 1.00000000e+02, 1.11588399e+02,
        1.24519708e+02, 1.38949549e+02, 1.55051578e+02, 1.73019574e+02,
        1.93069773e+02, 2.15443469e+02, 2.40409918e+02, 2.68269580e+02,
        2.99357729e+02, 3.34048498e+02, 3.72759372e+02, 4.15956216e+02,
        4.64158883e+02, 5.17947468e+02, 5.77969288e+02, 6.44946677e+02,
        7.19685673e+02, 8.03085722e+02, 8.96150502e+02, 1.00000000e+03 };

#if LC3_PLUS_HR

    static const float ge_34[LC3_MAX_BANDS] = { /* g_tilt = 34 */
        1.00000000e+00, 1.13231759e+00, 1.28214312e+00, 1.45179321e+00,
        1.64389099e+00, 1.86140669e+00, 2.10770353e+00, 2.38658979e+00,
        2.70237760e+00, 3.05994969e+00, 3.46483486e+00, 3.92329345e+00,
        4.44241419e+00, 5.03022373e+00, 5.69581081e+00, 6.44946677e+00,
        7.30284467e+00, 8.26913948e+00, 9.36329209e+00, 1.06022203e+01,
        1.20050806e+01, 1.35935639e+01, 1.53922315e+01, 1.74288945e+01,
        1.97350438e+01, 2.23463373e+01, 2.53031508e+01, 2.86512027e+01,
        3.24422608e+01, 3.67349426e+01, 4.15956216e+01, 4.70994540e+01,
        5.33315403e+01, 6.03882412e+01, 6.83786677e+01, 7.74263683e+01,
        8.76712387e+01, 9.92716858e+01, 1.12407076e+02, 1.27280509e+02,
        1.44121960e+02, 1.63191830e+02, 1.84784980e+02, 2.09235283e+02,
        2.36920791e+02, 2.68269580e+02, 3.03766364e+02, 3.43959997e+02,
        3.89471955e+02, 4.41005945e+02, 4.99358789e+02, 5.65432741e+02,
        6.40249439e+02, 7.24965701e+02, 8.20891416e+02, 9.29509790e+02,
        1.05250029e+03, 1.19176459e+03, 1.34945600e+03, 1.52801277e+03,
        1.73019574e+03, 1.95913107e+03, 2.21835857e+03, 2.51188643e+03 };

#endif /* LC3_PLUS_HR */

    static const float *ge_table[LC3_NUM_SRATE] = {
        [LC3_SRATE_8K    ] = ge_14, [LC3_SRATE_16K   ] = ge_18,
        [LC3_SRATE_24K   ] = ge_22, [LC3_SRATE_32K   ] = ge_26,
        [LC3_SRATE_48K   ] = ge_30,

#if LC3_PLUS_HR
        [LC3_SRATE_48K_HR] = ge_30, [LC3_SRATE_96K_HR] = ge_34,
#endif /* LC3_PLUS_HR */

    };

    float e[LC3_MAX_BANDS];

    /* --- Copy and padding --- */

    int nb = lc3_num_bands[dt][sr];
    int n4 = nb < 32 ? 32 % nb : 0;
    int n2 = nb < 32 ? nb - n4 : LC3_MAX_BANDS - nb;

    for (int i4 = 0; i4 < n4; i4++)
        e[4*i4 + 0] = e[4*i4 + 1] =
        e[4*i4 + 2] = e[4*i4 + 3] = eb[i4];

    for (int i2 = n4; i2 < n4+n2; i2++)
        e[2*(n4+i2) + 0] = e[2*(n4+i2) + 1] = eb[i2];

    memcpy(e + 4*n4 + 2*n2, eb + n4 + n2, (nb - n4 - n2) * sizeof(float));

    /* --- Smoothing, pre-emphasis and logarithm --- */

    const float *ge = ge_table[sr];

    float e0 = e[0], e1 = e[0], e2;
    float e_sum = 0;

    for (int i = 0; i < LC3_MAX_BANDS-1; ) {
        e[i] = (e0 * 0.25f + e1 * 0.5f + (e2 = e[i+1]) * 0.25f) * ge[i];
        e_sum += e[i++];

        e[i] = (e1 * 0.25f + e2 * 0.5f + (e0 = e[i+1]) * 0.25f) * ge[i];
        e_sum += e[i++];

        e[i] = (e2 * 0.25f + e0 * 0.5f + (e1 = e[i+1]) * 0.25f) * ge[i];
        e_sum += e[i++];
    }

    e[LC3_MAX_BANDS-1] = (e0 * 0.25f + e1 * 0.75f) * ge[LC3_MAX_BANDS-1];
    e_sum += e[LC3_MAX_BANDS-1];

    float noise_floor = fmaxf(e_sum * (1e-4f / 64), 0x1p-32f);

    for (int i = 0; i < LC3_MAX_BANDS; i++)
        e[i] = lc3_log2f(fmaxf(e[i], noise_floor)) * 0.5f;

    /* --- Grouping & scaling --- */

    float scf_sum;

    scf[0] = (e[0] + e[4]) * 1.f/12 +
             (e[0] + e[3]) * 2.f/12 +
             (e[1] + e[2]) * 3.f/12  ;
    scf_sum = scf[0];

    for (int i = 1; i < 15; i++) {
        scf[i] = (e[4*i-1] + e[4*i+4]) * 1.f/12 +
                 (e[4*i  ] + e[4*i+3]) * 2.f/12 +
                 (e[4*i+1] + e[4*i+2]) * 3.f/12  ;
        scf_sum += scf[i];
    }

    scf[15] = (e[59] + e[63]) * 1.f/12 +
              (e[60] + e[63]) * 2.f/12 +
              (e[61] + e[62]) * 3.f/12  ;
    scf_sum += scf[15];

    float cf = lc3_hr(sr) ? 0.6f : 0.85f;
    if (lc3_hr(sr) && 8 * nbytes >
            (dt < LC3_DT_10M ? 1150 * (int)(1 + dt) : 4400))
        cf *= dt < LC3_DT_10M ? 0.25f : 0.35f;

    for (int i = 0; i < 16; i++)
        scf[i] = cf * (scf[i] - scf_sum * 1.f/16);

    /* --- Attack handling --- */

    if (!att)
        return;

    float s0, s1 = scf[0], s2 = scf[1], s3 = scf[2], s4 = scf[3];
    float sn = s1 + s2;

    scf[0] = (sn += s3) * 1.f/3;
    scf[1] = (sn += s4) * 1.f/4;
    scf_sum = scf[0] + scf[1];

    for (int i = 2; i < 14; i++, sn -= s0) {
        s0 = s1, s1 = s2, s2 = s3, s3 = s4, s4 = scf[i+2];
        scf[i] = (sn += s4) * 1.f/5;
        scf_sum += scf[i];
    }

    scf[14] = (sn      ) * 1.f/4;
    scf[15] = (sn -= s1) * 1.f/3;
    scf_sum += scf[14] + scf[15];

    for (int i = 0; i < 16; i++)
        scf[i] = (dt == LC3_DT_7M5 ? 0.3f : 0.5f) *
                 (scf[i] - scf_sum * 1.f/16);
}

/**
 * Codebooks
 * scf             Input 16 scale factors
 * lf/hfcb_idx     Output the low and high frequency codebooks index
 */
LC3_HOT static void resolve_codebooks(
    const float *scf, int *lfcb_idx, int *hfcb_idx)
{
    float dlfcb_max = 0, dhfcb_max = 0;
    *lfcb_idx = *hfcb_idx = 0;

    for (int icb = 0; icb < 32; icb++) {
        const float *lfcb = lc3_sns_lfcb[icb];
        const float *hfcb = lc3_sns_hfcb[icb];
        float dlfcb = 0, dhfcb = 0;

        for (int i = 0; i < 8; i++) {
            dlfcb += (scf[  i] - lfcb[i]) * (scf[  i] - lfcb[i]);
            dhfcb += (scf[8+i] - hfcb[i]) * (scf[8+i] - hfcb[i]);
        }

        if (icb == 0 || dlfcb < dlfcb_max)
            *lfcb_idx = icb, dlfcb_max = dlfcb;

        if (icb == 0 || dhfcb < dhfcb_max)
            *hfcb_idx = icb, dhfcb_max = dhfcb;
    }
}

/**
 * Unit energy normalize pulse configuration
 * c               Pulse configuration
 * cn              Normalized pulse configuration
 */
LC3_HOT static void normalize(const int *c, float *cn)
{
    int c2_sum = 0;
    for (int i = 0; i < 16; i++)
        c2_sum += c[i] * c[i];

    float c_norm = 1.f / sqrtf(c2_sum);

    for (int i = 0; i < 16; i++)
        cn[i] = c[i] * c_norm;
}

/**
 * Sub-procedure of `quantize()`, add unit pulse
 * x, y, n         Transformed residual, and vector of pulses with length
 * start, end      Current number of pulses, limit to reach
 * corr, energy    Correlation (x,y) and y energy, updated at output
 */
LC3_HOT static void add_pulse(const float *x, int *y, int n,
    int start, int end, float *corr, float *energy)
{
    for (int k = start; k < end; k++) {
        float best_c2 = (*corr + x[0]) * (*corr + x[0]);
        float best_e = *energy + 2*y[0] + 1;
        int nbest = 0;

        for (int i = 1; i < n; i++) {
            float c2 = (*corr + x[i]) * (*corr + x[i]);
            float e  = *energy + 2*y[i] + 1;

            if (c2 * best_e > e * best_c2)
                best_c2 = c2, best_e = e, nbest = i;
        }

        *corr += x[nbest];
        *energy += 2*y[nbest] + 1;
        y[nbest]++;
    }
}

/**
 * Quantization of codebooks residual
 * scf             Input 16 scale factors, output quantized version
 * lf/hfcb_idx     Codebooks index
 * c, cn           Output 4 pulse configurations candidates, normalized
 * shape/gain_idx  Output selected shape/gain indexes
 */
LC3_HOT static void quantize(const float *scf, int lfcb_idx, int hfcb_idx,
    int (*c)[16], float (*cn)[16], int *shape_idx, int *gain_idx)
{
    /* --- Residual --- */

    const float *lfcb = lc3_sns_lfcb[lfcb_idx];
    const float *hfcb = lc3_sns_hfcb[hfcb_idx];
    float r[16], x[16];

    for (int i = 0; i < 8; i++) {
        r[  i] = scf[  i] - lfcb[i];
        r[8+i] = scf[8+i] - hfcb[i];
    }

    dct16_forward(r, x);

    /* --- Shape 3 candidate ---
     * Project to or below pyramid N = 16, K = 6,
     * then add unit pulses until you reach K = 6, over N = 16 */

    float xm[16];
    float xm_sum = 0;

    for (int i = 0; i < 16; i++) {
        xm[i] = fabsf(x[i]);
        xm_sum += xm[i];
    }

    float proj_factor = (6 - 1) / fmaxf(xm_sum, 1e-31f);
    float corr = 0, energy = 0;
    int npulses = 0;

    for (int i = 0; i < 16; i++) {
        c[3][i] = floorf(xm[i] * proj_factor);
        npulses += c[3][i];
        corr    += c[3][i] * xm[i];
        energy  += c[3][i] * c[3][i];
    }

    add_pulse(xm, c[3], 16, npulses, 6, &corr, &energy);
    npulses = 6;

    /* --- Shape 2 candidate ---
     * Add unit pulses until you reach K = 8 on shape 3 */

    memcpy(c[2], c[3], sizeof(c[2]));

    add_pulse(xm, c[2], 16, npulses, 8, &corr, &energy);
    npulses = 8;

    /* --- Shape 1 candidate ---
     * Remove any unit pulses from shape 2 that are not part of 0 to 9
     * Update energy and correlation terms accordingly
     * Add unit pulses until you reach K = 10, over N = 10 */

    memcpy(c[1], c[2], sizeof(c[1]));

    for (int i = 10; i < 16; i++) {
        c[1][i] = 0;
        npulses -= c[2][i];
        corr    -= c[2][i] * xm[i];
        energy  -= c[2][i] * c[2][i];
    }

    add_pulse(xm, c[1], 10, npulses, 10, &corr, &energy);
    npulses = 10;

    /* --- Shape 0 candidate ---
     * Add unit pulses until you reach K = 1, on shape 1 */

    memcpy(c[0], c[1], sizeof(c[0]));

    add_pulse(xm + 10, c[0] + 10, 6, 0, 1, &corr, &energy);

    /* --- Add sign and unit energy normalize --- */

    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 4; i++)
            c[i][j] = x[j] < 0 ? -c[i][j] : c[i][j];

    for (int i = 0; i < 4; i++)
        normalize(c[i], cn[i]);

    /* --- Determe shape & gain index ---
     * Search the Mean Square Error, within (shape, gain) combinations */

    float mse_min = FLT_MAX;
    *shape_idx = *gain_idx = 0;

    for (int ic = 0; ic < 4; ic++) {
        const struct lc3_sns_vq_gains *cgains = lc3_sns_vq_gains + ic;
        float cmse_min = FLT_MAX;
        int cgain_idx = 0;

        for (int ig = 0; ig < cgains->count; ig++) {
            float g = cgains->v[ig];

            float mse = 0;
            for (int i = 0; i < 16; i++)
                mse += (x[i] - g * cn[ic][i]) * (x[i] - g * cn[ic][i]);

            if (mse < cmse_min) {
                cgain_idx = ig,
                cmse_min = mse;
            }
        }

        if (cmse_min < mse_min) {
            *shape_idx = ic, *gain_idx = cgain_idx;
            mse_min = cmse_min;
        }
    }
}

/**
 * Unquantization of codebooks residual
 * lf/hfcb_idx     Low and high frequency codebooks index
 * c               Table of normalized pulse configuration
 * shape/gain      Selected shape/gain indexes
 * scf             Return unquantized scale factors
 */
LC3_HOT static void unquantize(int lfcb_idx, int hfcb_idx,
    const float *c, int shape, int gain, float *scf)
{
    const float *lfcb = lc3_sns_lfcb[lfcb_idx];
    const float *hfcb = lc3_sns_hfcb[hfcb_idx];
    float g = lc3_sns_vq_gains[shape].v[gain];

    dct16_inverse(c, scf);

    for (int i = 0; i < 8; i++)
        scf[i] = lfcb[i] + g * scf[i];

    for (int i = 8; i < 16; i++)
        scf[i] = hfcb[i-8] + g * scf[i];
}

/**
 * Sub-procedure of `sns_enumerate()`, enumeration of a vector
 * c, n            Table of pulse configuration, and length
 * idx, ls         Return enumeration set
 */
static void enum_mvpq(const int *c, int n, int *idx, bool *ls)
{
    int ci, i;

    /* --- Scan for 1st significant coeff --- */

    for (i = 0, c += n; (ci = *(--c)) == 0 && i < 15; i++);

    *idx = 0;
    *ls = ci < 0;

    /* --- Scan remaining coefficients --- */

    unsigned j = LC3_ABS(ci);

    for (i++; i < n; i++, j += LC3_ABS(ci)) {

        if ((ci = *(--c)) != 0) {
            *idx = (*idx << 1) | *ls;
            *ls = ci < 0;
        }

        *idx += lc3_sns_mpvq_offsets[i][LC3_MIN(j, 10)];
    }
}

/**
 * Sub-procedure of `sns_deenumerate()`, deenumeration of a vector
 * idx, ls         Enumeration set
 * npulses         Number of pulses in the set
 * c, n            Table of pulses configuration, and length
 */
static void deenum_mvpq(int idx, bool ls, int npulses, int *c, int n)
{
    int i;

    /* --- Scan for coefficients --- */

    for (i = n-1; i >= 0 && idx; i--) {

        int ci = 0;

        for (ci = 0; idx < lc3_sns_mpvq_offsets[i][npulses - ci]; ci++);
        idx -= lc3_sns_mpvq_offsets[i][npulses - ci];

        *(c++) = ls ? -ci : ci;
        npulses -= ci;
        if (ci > 0) {
            ls = idx & 1;
            idx >>= 1;
        }
    }

    /* --- Set last significant --- */

    int ci = npulses;

    if (i-- >= 0)
        *(c++) = ls ? -ci : ci;

    while (i-- >= 0)
        *(c++) = 0;
}

/**
 * SNS Enumeration of PVQ configuration
 * shape           Selected shape index
 * c               Selected pulse configuration
 * idx_a, ls_a     Return enumeration set A
 * idx_b, ls_b     Return enumeration set B (shape = 0)
 */
static void enumerate(int shape, const int *c,
    int *idx_a, bool *ls_a, int *idx_b, bool *ls_b)
{
    enum_mvpq(c, shape < 2 ? 10 : 16, idx_a, ls_a);

    if (shape == 0)
        enum_mvpq(c + 10, 6, idx_b, ls_b);
}

/**
 * SNS Deenumeration of PVQ configuration
 * shape           Selected shape index
 * idx_a, ls_a     enumeration set A
 * idx_b, ls_b     enumeration set B (shape = 0)
 * c               Return pulse configuration
 */
static void deenumerate(int shape,
    int idx_a, bool ls_a, int idx_b, bool ls_b, int *c)
{
    int npulses_a = (const int []){ 10, 10, 8, 6 }[shape];

    deenum_mvpq(idx_a, ls_a, npulses_a, c, shape < 2 ? 10 : 16);

    if (shape == 0)
        deenum_mvpq(idx_b, ls_b, 1, c + 10, 6);
    else if (shape == 1)
        memset(c + 10, 0, 6 * sizeof(*c));
}


/* ----------------------------------------------------------------------------
 *  Filtering
 * -------------------------------------------------------------------------- */

/**
 * Spectral shaping
 * dt, sr          Duration and samplerate of the frame
 * scf_q           Quantized scale factors
 * inv             True on inverse shaping, False otherwise
 * x               Spectral coefficients
 * y               Return shapped coefficients
 *
 * `x` and `y` can be the same buffer
 */
LC3_HOT static void spectral_shaping(enum lc3_dt dt, enum lc3_srate sr,
    const float *scf_q, bool inv, const float *x, float *y)
{
    /* --- Interpolate scale factors --- */

    float scf[LC3_MAX_BANDS];
    float s0, s1 = inv ? -scf_q[0] : scf_q[0];

    scf[0] = scf[1] = s1;
    for (int i = 0; i < 15; i++) {
        s0 = s1, s1 = inv ? -scf_q[i+1] : scf_q[i+1];
        scf[4*i+2] = s0 + 0.125f * (s1 - s0);
        scf[4*i+3] = s0 + 0.375f * (s1 - s0);
        scf[4*i+4] = s0 + 0.625f * (s1 - s0);
        scf[4*i+5] = s0 + 0.875f * (s1 - s0);
    }
    scf[62] = s1 + 0.125f * (s1 - s0);
    scf[63] = s1 + 0.375f * (s1 - s0);

    int nb = lc3_num_bands[dt][sr];
    int n4 = nb < 32 ? 32 % nb : 0;
    int n2 = nb < 32 ? nb - n4 : LC3_MAX_BANDS - nb;

    for (int i4 = 0; i4 < n4; i4++)
        scf[i4] = 0.25f * (scf[4*i4+0] + scf[4*i4+1] +
                           scf[4*i4+2] + scf[4*i4+3]);

    for (int i2 = n4; i2 < n4+n2; i2++)
        scf[i2] = 0.5f * (scf[2*(n4+i2)] + scf[2*(n4+i2)+1]);

    memmove(scf + n4 + n2, scf + 4*n4 + 2*n2, (nb - n4 - n2) * sizeof(float));

    /* --- Spectral shaping --- */

    const int *lim = lc3_band_lim[dt][sr];

    for (int i = 0, ib = 0; ib < nb; ib++) {
        float g_sns = lc3_exp2f(-scf[ib]);

        for ( ; i < lim[ib+1]; i++)
            y[i] = x[i] * g_sns;
    }
}


/* ----------------------------------------------------------------------------
 *  Interface
 * -------------------------------------------------------------------------- */

/**
 * SNS analysis
 */
void lc3_sns_analyze(
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    const float *eb, bool att, struct lc3_sns_data *data,
    const float *x, float *y)
{
    /* Processing steps :
     * - Determine 16 scale factors from bands energy estimation
     * - Get codebooks indexes that match thoses scale factors
     * - Quantize the residual with the selected codebook
     * - The pulse configuration `c[]` is enumerated
     * - Finally shape the spectrum coefficients accordingly */

    float scf[16], cn[4][16];
    int c[4][16];

    compute_scale_factors(dt, sr, nbytes, eb, att, scf);

    resolve_codebooks(scf, &data->lfcb, &data->hfcb);

    quantize(scf, data->lfcb, data->hfcb,
        c, cn, &data->shape, &data->gain);

    unquantize(data->lfcb, data->hfcb,
        cn[data->shape], data->shape, data->gain, scf);

    enumerate(data->shape, c[data->shape],
        &data->idx_a, &data->ls_a, &data->idx_b, &data->ls_b);

    spectral_shaping(dt, sr, scf, false, x, y);
}

/**
 * SNS synthesis
 */
void lc3_sns_synthesize(
    enum lc3_dt dt, enum lc3_srate sr,
    const lc3_sns_data_t *data, const float *x, float *y)
{
    float scf[16], cn[16];
    int c[16];

    deenumerate(data->shape,
        data->idx_a, data->ls_a, data->idx_b, data->ls_b, c);

    normalize(c, cn);

    unquantize(data->lfcb, data->hfcb, cn, data->shape, data->gain, scf);

    spectral_shaping(dt, sr, scf, true, x, y);
}

/**
 * Return number of bits coding the bitstream data
 */
int lc3_sns_get_nbits(void)
{
    return 38;
}

/**
 * Put bitstream data
 */
void lc3_sns_put_data(lc3_bits_t *bits, const struct lc3_sns_data *data)
{
    /* --- Codebooks --- */

    lc3_put_bits(bits, data->lfcb, 5);
    lc3_put_bits(bits, data->hfcb, 5);

    /* --- Shape, gain and vectors --- *
     * Write MSB bit of shape index, next LSB bits of shape and gain,
     * and MVPQ vectors indexes are muxed */

    int shape_msb = data->shape >> 1;
    lc3_put_bit(bits, shape_msb);

    if (shape_msb == 0) {
        const int size_a = 2390004;
        int submode = data->shape & 1;

        int mux_high = submode == 0 ?
            2 * (data->idx_b + 1) + data->ls_b : data->gain & 1;
        int mux_code = mux_high * size_a + data->idx_a;

        lc3_put_bits(bits, data->gain >> submode, 1);
        lc3_put_bits(bits, data->ls_a, 1);
        lc3_put_bits(bits, mux_code, 25);

    } else {
        const int size_a = 15158272;
        int submode = data->shape & 1;

        int mux_code = submode == 0 ?
            data->idx_a : size_a + 2 * data->idx_a + (data->gain & 1);

        lc3_put_bits(bits, data->gain >> submode, 2);
        lc3_put_bits(bits, data->ls_a, 1);
        lc3_put_bits(bits, mux_code, 24);
    }
}

/**
 * Get bitstream data
 */
int lc3_sns_get_data(lc3_bits_t *bits, struct lc3_sns_data *data)
{
    /* --- Codebooks --- */

    *data = (struct lc3_sns_data){
        .lfcb = lc3_get_bits(bits, 5),
        .hfcb = lc3_get_bits(bits, 5)
    };

    /* --- Shape, gain and vectors --- */

    int shape_msb = lc3_get_bit(bits);
    data->gain = lc3_get_bits(bits, 1 + shape_msb);
    data->ls_a = lc3_get_bit(bits);

    int mux_code = lc3_get_bits(bits, 25 - shape_msb);

    if (shape_msb == 0) {
        const int size_a = 2390004;

        if (mux_code >= size_a * 14)
            return -1;

        data->idx_a = mux_code % size_a;
        mux_code = mux_code / size_a;

        data->shape = (mux_code < 2);

        if (data->shape == 0) {
            data->idx_b = (mux_code - 2) / 2;
            data->ls_b  = (mux_code - 2) % 2;
        } else {
            data->gain = (data->gain << 1) + (mux_code % 2);
        }

    } else {
        const int size_a = 15158272;

        if (mux_code >= size_a + 1549824)
            return -1;

        data->shape = 2 + (mux_code >= size_a);
        if (data->shape == 2) {
            data->idx_a = mux_code;
        } else {
            mux_code -= size_a;
            data->idx_a = mux_code / 2;
            data->gain = (data->gain << 1) + (mux_code % 2);
        }
    }

    return 0;
}

/* ----------------------------------------------------------------------------
 *  Integer analysis (fast encoder)
 * -------------------------------------------------------------------------- */

/* compute_scale_factors(), resolve_codebooks(), quantize(), unquantize() and the band gains of spectral_shaping() on
 * the integer band energies of the fast encoder (float e = eb / 256), with no float: scale factors in Q16, log2 and exp2 from 64-segment tables
 * with linear interpolation (errors below 5e-5), and the codebook, pulse and gain searches on the same criteria as the
 * float analysis, in integers. The bitstream data is the one of the float analysis unless two candidates are within
 * rounding of each other. */

#if LC3_S3_VECTOR
#include "../../s3/enc_bands.h"
#endif

static void scale_factors_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    const uint64_t *eb, bool att, int32_t *scf);
static void resolve_codebooks_fx(const int32_t *scf, int *lfcb_idx, int *hfcb_idx);
static int resolve_codebook_fx(const int32_t *scf, const int32_t (*cb)[8], bool lim);
static inline uint32_t resolve_term_fx(int32_t d);
static void quantize_fx(const int32_t *scf, int lfcb_idx, int hfcb_idx,
    int (*c)[16], int *shape_idx, int *gain_idx);
static void unquantize_fx(int lfcb_idx, int hfcb_idx,
    const int *c, int shape, int gain, int32_t *scf);
static void band_gains_fx(enum lc3_dt dt, enum lc3_srate sr, const int32_t *scf_q, int32_t *gq);
static void add_pulse_fx(const int32_t *x, int *y, int n,
    int start, int end, int32_t *corr, int32_t *energy);
static void dct16_fx(const int32_t *x, int32_t *y, bool inv);
static int32_t log2_fx(uint64_t v);
static inline int fx_bitlen64(uint64_t v);
static inline int32_t fx_mulh(int32_t a, int32_t b);
static inline uint32_t mulhu32(uint32_t a, uint32_t b);
static inline int32_t fx_rdiv(int32_t a, int32_t d);

void lc3_sns_analyze_fx(
    enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    const uint64_t *eb, bool att, struct lc3_sns_data *data, int32_t *gq)
{
    int32_t scf[16];
#if LC3_S3_VECTOR
    int c[4][16] __attribute__((aligned(16)));
#else
    int c[4][16];
#endif

    scale_factors_fx(dt, sr, nbytes, eb, att, scf);

    resolve_codebooks_fx(scf, &data->lfcb, &data->hfcb);

    quantize_fx(scf, data->lfcb, data->hfcb, c, &data->shape, &data->gain);

    unquantize_fx(data->lfcb, data->hfcb, c[data->shape], data->shape, data->gain, scf);

    enumerate(data->shape, c[data->shape],
        &data->idx_a, &data->ls_a, &data->idx_b, &data->ls_b);

    band_gains_fx(dt, sr, scf, gq);
}

/* lc3_sns_lfcb / lc3_sns_hfcb in Q16 */
static const int32_t sns_lfcb_q16[32][8] = {
    { 148297, 53301, -34747, -88909, -104826, -94437, -74961, -49493 },
    { 193014, 158036, 62944, -29047, -80553, -101967, -98100, -73197 },
    { -143269, -129206, -117125, -125741, -117571, -88958, -46232, -3134 },
    { 45462, 62627, 37698, -7511, -42340, -62413, -70389, -49682 },
    { -85034, -48521, -22634, -20531, -26410, -24381, -5134, 6360 },
    { 59943, 114225, 125113, 101193, 71660, 42433, 2371, -19470 },
    { -164776, -189514, -131367, -49212, 28915, 78768, 86994, 79986 },
    { -60437, 41451, 71262, 39887, 8597, -19408, -13567, 8842 },
    { 51795, 41183, 25763, 31458, 29348, 13745, 430, -5644 },
    { 94880, 178520, 151443, 61280, -18006, -59119, -61649, -41530 },
    { 51993, 943, -37214, -42910, -31422, -11396, 4458, 19341 },
    { 178537, 193952, 121211, 36915, 9170, 23569, 45185, 41929 },
    { -34788, -13939, 378, 27844, 31007, 56288, 78061, 65286 },
    { 110578, 159655, 152712, 116643, 94641, 99612, 96469, 64073 },
    { -193451, -104460, -7204, 25468, 33616, 41164, 53911, 57402 },
    { 6677, 38657, 40570, 83055, 158572, 147570, 34507, -25991 },
    { 175803, 86991, 8532, -22186, -24132, -12563, -10144, -15349 },
    { 316341, 204438, 91432, 16403, -25796, -42170, -42112, -47395 },
    { 5757, -37328, -75043, -109424, -120936, -102543, -73234, -34995 },
    { 91162, 129857, 72919, -14425, -50788, -38933, 8974, 53624 },
    { 25204, -10524, -35348, -34689, 12480, 167813, 184744, 43036 },
    { 126634, 197283, 200897, 163912, 126543, 37497, -53198, -77098 },
    { 11474, -49186, -68121, -74434, -68287, -997, 135691, 224755 },
    { -77868, 24038, 85825, 110317, 81986, 61760, 54149, 28833 },
    { 166017, 138461, 82764, 49907, 34218, 7778, -29645, -45898 },
    { 262072, 267322, 184999, 113120, 42411, -21702, -57937, -73857 },
    { 33286, 104096, 113311, 65990, 24715, 31219, 71274, 71275 },
    { 207655, 213551, 158748, 117602, 99731, 76806, 32073, -4082 },
    { 124135, 81991, 38696, 39869, 57552, 73343, 66753, 40662 },
    { 62186, 139749, 178484, 181526, 166650, 132413, 54398, -1806 },
    { -123225, -82858, 20410, 120370, 147872, 134230, 143869, 132815 },
    { 16146, 62628, 99645, 129530, 127169, 146392, 130309, 83383 },
};
static const int32_t sns_hfcb_q16[32][8] = {
    { 15206, -66119, -140394, -155670, -146173, -142604, -150121, -165994 },
    { -84872, -117919, -123668, -118615, -115566, -120205, -118280, -113823 },
    { 9128, -16920, -42651, -70003, -106122, -143368, -172856, -195230 },
    { -20743, -31310, -36121, -31771, -15623, -9373, 4477, 5787 },
    { 57640, 19552, -59991, -144603, -179662, -187524, -189295, -193451 },
    { -19445, -63898, -89036, -64469, -42792, -64880, -105819, -157753 },
    { 22347, 17623, 3692, 3271, -6253, -49818, -152540, -247173 },
    { -92556, -97335, -77728, -40960, 10086, 37774, 52107, 39096 },
    { -14997, -21871, -53040, -107209, -123526, -107805, -92088, -96119 },
    { -70221, -92908, -101510, -95221, -67622, -45262, -28105, -32438 },
    { -38731, -4664, 22657, 19697, -73312, -159966, -146050, -124197 },
    { -55603, -38222, 5901, 55380, 69843, 48338, 16816, -32241 },
    { 74756, 63178, 24999, -31644, -119035, -183684, -211934, -226695 },
    { -24660, 2790, 33852, 16497, -14168, -35001, -41995, -57000 },
    { 43582, 71952, 90664, 88033, 53935, 14148, -26537, -70140 },
    { -54150, -43987, -14975, 34012, 89602, 142884, 166197, 144259 },
    { 92411, 49443, -85558, -122640, -81270, -83043, -133478, -189848 },
    { 23684, -1442, -37970, -57634, -55750, -51079, -47984, -58219 },
    { 28670, 20017, -484, -32483, -52865, -80237, -111515, -147123 },
    { 42474, 44715, 16597, 4822, 20593, 15383, 9477, -4470 },
    { 73348, 80914, 38612, -89910, -155383, -131583, -109241, -126243 },
    { 9296, -7252, -18535, -432, 18739, 3018, -39492, -148484 },
    { 33033, 54197, 73388, 77276, 70771, 45714, -59805, -234412 },
    { -32839, -21344, 1840, 17174, 23632, 41656, 62850, 85685 },
    { 245741, 99839, -29997, -52344, -25351, -24635, -43112, -83994 },
    { -75536, -72614, -36872, -14455, -22927, -49377, -64789, -84404 },
    { 67389, 71939, 50374, 13506, -22466, -49476, -68286, -98524 },
    { 8443, 45183, 73628, 85809, 88809, 93265, 75829, 26629 },
    { 87840, 91093, 68464, 41669, -18005, -101531, -160065, -198219 },
    { 140144, 278339, 189880, 61127, -19190, -53111, -51699, -61299 },
    { 37017, 104323, 157137, 199031, 174604, 91295, 26466, -43009 },
    { -27686, 21375, 91207, 146241, 171167, 174680, 157354, 115291 },
};
/* DCT-16 matrix in Q32 split by symmetry: for n = 8, 4, 2 the rows j = 0..n-1 of the odd frequencies
 * k = (2j + 1) 8 / n against the n differences of the mirrored inputs, dct16_m[k][i] = c_k cos(pi k (2i + 1) / 32) */
static const int32_t dct16_q32[84] = {
    1511188256, 1453114139, 1339197660, 1173816567, 963326361, 715816063, 440797355, 148839052,
    1453114139, 963326361, 148839052, -715816063, -1339197660, -1511188256, -1173816567, -440797355,
    1339197660, 148839052, -1173816567, -1453114139, -440797355, 963326361, 1511188256, 715816063,
    1173816567, -715816063, -1453114139, 148839052, 1511188256, 440797355, -1339197660, -963326361,
    963326361, -1339197660, -440797355, 1511188256, -148839052, -1453114139, 715816063, 1173816567,
    715816063, -1511188256, 963326361, 440797355, -1453114139, 1173816567, 148839052, -1339197660,
    440797355, -1173816567, 1511188256, -1339197660, 715816063, 148839052, -963326361, 1453114139,
    148839052, -440797355, 715816063, -963326361, 1173816567, -1339197660, 1453114139, -1511188256,
    1489322693, 1262586814, 843633538, 296244703,
    1262586814, -296244703, -1489322693, -843633538,
    843633538, -1489322693, 296244703, 1262586814,
    296244703, -843633538, 1262586814, -1489322693,
    1402911301, 581104888,
    581104888, -1402911301,
};
/* log2(1 + k/64), k = 0..64, Q24 */
static const int32_t log2_q24[65] = {
    0, 375270, 744810, 1108793, 1467383, 1820738, 2169009, 2512340,
    2850868, 3184728, 3514044, 3838941, 4159533, 4475935, 4788255, 5096595,
    5401057, 5701737, 5998727, 6292118, 6581994, 6868440, 7151536, 7431359,
    7707984, 7981483, 8251926, 8519380, 8783912, 9045584, 9304457, 9560591,
    9814042, 10064867, 10313120, 10558852, 10802114, 11042956, 11281425, 11517568,
    11751428, 11983051, 12212479, 12439752, 12664911, 12887994, 13109041, 13328087,
    13545168, 13760320, 13973576, 14184969, 14394532, 14602297, 14808293, 15012551,
    15215099, 15415967, 15615181, 15812769, 16008758, 16203172, 16396036, 16587377,
    16777216,
};
/* 2^(k/64), k = 0..64, Q30 */
static const uint32_t exp2_q30[65] = {
    1073741824u, 1085434106u, 1097253708u, 1109202018u, 1121280436u, 1133490379u,
    1145833280u, 1158310587u, 1170923762u, 1183674286u, 1196563654u, 1209593378u,
    1222764986u, 1236080024u, 1249540052u, 1263146652u, 1276901417u, 1290805962u,
    1304861917u, 1319070932u, 1333434672u, 1347954824u, 1362633090u, 1377471191u,
    1392470869u, 1407633882u, 1422962010u, 1438457051u, 1454120821u, 1469955159u,
    1485961921u, 1502142985u, 1518500250u, 1535035634u, 1551751076u, 1568648537u,
    1585730000u, 1602997467u, 1620452965u, 1638098541u, 1655936265u, 1673968228u,
    1692196547u, 1710623359u, 1729250827u, 1748081133u, 1767116489u, 1786359126u,
    1805811301u, 1825475297u, 1845353420u, 1865448001u, 1885761398u, 1906295993u,
    1927054196u, 1948038440u, 1969251188u, 1990694927u, 2012372174u, 2034285470u,
    2056437387u, 2078830522u, 2101467502u, 2124350982u, 2147483648u,
};
/* 1/sqrt(n), n = 0..127 (0 for n = 0), Q30 */
static const int32_t rsqrt_q30[128] = {
    0, 1073741824, 759250125, 619925131, 536870912, 480191942, 438353264, 405836263,
    379625062, 357913941, 339546978, 323745341, 309962566, 297802400, 286969573, 277238947,
    268435456, 260420644, 253083375, 246333269, 240095971, 234309675, 228922526, 223890647,
    219176632, 214748365, 210578097, 206641710, 202918131, 199388851, 196037539, 192849725,
    189812531, 186914460, 184145204, 181495494, 178956971, 176522068, 174183925, 171936296,
    169773489, 167690300, 165681960, 163744093, 161872671, 160063981, 158314595, 156621342,
    154981283, 153391689, 151850025, 150353929, 148901200, 147489782, 146117755, 144783318,
    143484787, 142220579, 140989209, 139789279, 138619473, 137478553, 136365348, 135278754,
    134217728, 133181282, 132168482, 131178442, 130210322, 129263325, 128336695, 127429710,
    126541687, 125671975, 124819952, 123985026, 123166634, 122364237, 121577321, 120805393,
    120047985, 119304647, 118574948, 117858477, 117154838, 116463653, 115784559, 115117207,
    114461263, 113816406, 113182326, 112558727, 111945324, 111341840, 110748013, 110163587,
    109588316, 109021964, 108464304, 107915114, 107374182, 106841305, 106316283, 105798926,
    105289048, 104786472, 104291025, 103802540, 103320855, 102845814, 102377266, 101915064,
    101459066, 101009134, 100565136, 100126941, 99694426, 99267467, 98845947, 98429752,
    98018770, 97612893, 97212017, 96816040, 96424862, 96038388, 95656524, 95279180,
};

/* lc3_sns_vq_gains in Q12 */
static const int16_t sns_vq_gains_q12[4][8] = {
    {  8915, 12054 },
    {  6245, 15043, 17861, 21014 },
    {  7099,  9132, 11253, 14808 },
    {  4336,  5067,  5895,  8149, 10235, 12825, 16868, 19882 } };

/* g_tilt / 630 log2(10) in Q24, and the pre-emphasis ratio 10^(g_tilt / 630) of two bands in Q30 */
static const int32_t sns_tilt_q24[LC3_NUM_SRATE] = {
    [LC3_SRATE_8K ] = 1238505, [LC3_SRATE_16K] = 1592363,
    [LC3_SRATE_24K] = 1946221, [LC3_SRATE_32K] = 2300080,
    [LC3_SRATE_48K] = 2653938,
#if LC3_PLUS_HR
    [LC3_SRATE_48K_HR] = 2653938, [LC3_SRATE_96K_HR] = 3007797,
#endif
};
static const uint32_t sns_ratio_q30[LC3_NUM_SRATE] = {
    [LC3_SRATE_8K ] = 1130113576, [LC3_SRATE_16K] = 1146756732,
    [LC3_SRATE_24K] = 1163644992, [LC3_SRATE_32K] = 1180781965,
    [LC3_SRATE_48K] = 1198171313,
#if LC3_PLUS_HR
    [LC3_SRATE_48K_HR] = 1198171313, [LC3_SRATE_96K_HR] = 1215816755,
#endif
};

/**
 * Scale factors, as compute_scale_factors() (the output in Q16)
 * Per band, with s[i] = e[i-1] + 2 e[i] + e[i+1] (e[-1] = e[0], e[64] = e[63]), the smoothed and pre-emphasized
 * energy is s[i] / 4 ge[i] / 65536 and its log2 is log2(s[i]) - 18 + i g_tilt / 630 log2(10).
 */
static void scale_factors_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    const uint64_t *eb, bool att, int32_t *scf)
{
    uint64_t e[LC3_MAX_BANDS+1];

    /* --- Copy and padding --- */

    int nb = lc3_num_bands[dt][sr];
    int n4 = nb < 32 ? 32 % nb : 0;
    int n2 = nb < 32 ? nb - n4 : LC3_MAX_BANDS - nb;

#if LC3_S3_VECTOR
    if (nb < LC3_MAX_BANDS) {
#endif
    for (int i4 = 0; i4 < n4; i4++)
        e[4*i4 + 0] = e[4*i4 + 1] =
        e[4*i4 + 2] = e[4*i4 + 3] = eb[i4];

    for (int i2 = n4; i2 < n4+n2; i2++)
        e[2*(n4+i2) + 0] = e[2*(n4+i2) + 1] = eb[i2];

    memcpy(e + 4*n4 + 2*n2, eb + n4 + n2, (nb - n4 - n2) * sizeof(*e));
    e[LC3_MAX_BANDS] = e[LC3_MAX_BANDS-1];
#if LC3_S3_VECTOR
    }
#endif

    /* --- Smoothing, noise floor, pre-emphasis and logarithm --- */

#if LC3_S3_VECTOR
    uint64_t s[LC3_MAX_BANDS], e_sum;
    int32_t l[LC3_MAX_BANDS] __attribute__((aligned(16)));
    uint32_t s_hi = lc3_s3_sns_smooth(nb < LC3_MAX_BANDS ? e : eb, s);
    int sh = s_hi ? 32 - __builtin_clz(s_hi) : 0;
    lc3_s3_sns_levels(s, l, &(struct lc3_s3_sns_levels){ sh, sns_ratio_q30[sr], sns_tilt_q24[sr], log2_q24 }, &e_sum);
#else
    uint64_t s[LC3_MAX_BANDS], s_max = 0;

    /* the bit length of the maximum is the one of the bitwise or */
    for (int i = 0; i < LC3_MAX_BANDS; i++) {
        s[i] = e[i > 0 ? i-1 : 0] + 2 * e[i] + e[i+1];
        s_max |= s[i];
    }

    /* sum of the energies: sum(s[i] ge[i]) / 1024, on s[i] cut to 32 bits and ge[i] in Q12 (ge kept in Q20) */
    int sh = fx_bitlen64(s_max) > 32 ? fx_bitlen64(s_max) - 32 : 0;
    uint64_t e_sum = 0;

    uint32_t ge = 1 << 20;

    for (int i = 0; i < LC3_MAX_BANDS; i++) {
        e_sum += (uint64_t)(uint32_t)(s[i] >> sh) * (ge >> 8);
        ge = (uint32_t)(((uint64_t)ge * sns_ratio_q30[sr]) >> 30);
    }
#endif

    /* noise floor: log2(max(e_sum 1e-4 / 64, 2^-32)), log2(1e-4 / 64) = -1264040 in Q16 */
    int32_t l_floor = -32 * 65536;

    if (e_sum) {
        int32_t l = log2_fx(e_sum) + ((sh - 30) << 16) - 1264040;
        l_floor = l > l_floor ? l : l_floor;
    }

    /* l[i] = log2(max(energy, floor)): twice the e[i] of compute_scale_factors(), halved by the grouping below */
#if LC3_S3_VECTOR
    for (int i = 0; i < LC3_MAX_BANDS; i++)
        l[i] = l[i] > l_floor ? l[i] : l_floor;
#else
    int32_t l[LC3_MAX_BANDS];
    int32_t tilt = sns_tilt_q24[sr];

    for (int i = 0; i < LC3_MAX_BANDS; i++) {
        int32_t v = s[i] ? log2_fx(s[i]) - (18 << 16) + ((i * tilt + (1 << 7)) >> 8) : l_floor;
        l[i] = v > l_floor ? v : l_floor;
    }
#endif

    /* --- Grouping & scaling --- */

    int32_t scf_sum;

    scf[0] = fx_rdiv(    (l[0] + l[4]) + 2 * (l[0] + l[3]) + 3 * (l[1] + l[2]), 24);
    scf_sum = scf[0];

    for (int i = 1; i < 15; i++) {
        scf[i] = fx_rdiv(    (l[4*i-1] + l[4*i+4]) +
                         2 * (l[4*i  ] + l[4*i+3]) +
                         3 * (l[4*i+1] + l[4*i+2]), 24);
        scf_sum += scf[i];
    }

    scf[15] = fx_rdiv(    (l[59] + l[63]) + 2 * (l[60] + l[63]) + 3 * (l[61] + l[62]), 24);
    scf_sum += scf[15];

    /* cf in Q31: 0.85, or 0.6 (high resolution), times 0.25 or 0.35 at high rates */
    int32_t cf = lc3_hr(sr) ? 1288490189 : 1825361101;
    if (lc3_hr(sr) && 8 * nbytes >
            (dt < LC3_DT_10M ? 1150 * (int)(1 + dt) : 4400))
        cf = dt < LC3_DT_10M ? 322122547 : 450971566;

    /* cf (scf - mean): (16 scf - sum) in Q20, times cf in Q23, rounded to Q16 */
    for (int i = 0; i < 16; i++)
        scf[i] = (fx_mulh((16 * scf[i] - scf_sum) << 4, cf) + (1 << 6)) >> 7;

    /* --- Attack handling --- */

    if (!att)
        return;

    int32_t s0, s1 = scf[0], s2 = scf[1], s3 = scf[2], s4 = scf[3];
    int32_t sn = s1 + s2;

    scf[0] = fx_rdiv(sn += s3, 3);
    scf[1] = fx_rdiv(sn += s4, 4);
    scf_sum = scf[0] + scf[1];

    for (int i = 2; i < 14; i++, sn -= s0) {
        s0 = s1, s1 = s2, s2 = s3, s3 = s4, s4 = scf[i+2];
        scf[i] = fx_rdiv(sn += s4, 5);
        scf_sum += scf[i];
    }

    scf[14] = fx_rdiv(sn      , 4);
    scf[15] = fx_rdiv(sn -= s1, 3);
    scf_sum += scf[14] + scf[15];

    /* 0.5, or 0.3 at 7.5 ms, in Q31 */
    int32_t fa = dt == LC3_DT_7M5 ? 644245094 : 1073741824;

    for (int i = 0; i < 16; i++)
        scf[i] = (fx_mulh((16 * scf[i] - scf_sum) << 4, fa) + (1 << 6)) >> 7;
}

/**
 * Codebooks, as resolve_codebooks(); squared distances in Q16, on differences
 * limited to +/-64 (a sum of 8 squares stays below 2^31). The terms are not
 * negative, so a candidate is dropped as soon as a partial sum reaches the
 * best distance (the first of equal distances wins). The codebook values are
 * below 5, so differences of scale factors below 59 need no limit.
 */
static void resolve_codebooks_fx(const int32_t *scf, int *lfcb_idx, int *hfcb_idx)
{
    int32_t scf_max = 0;
    for (int i = 0; i < 16; i++) {
        int32_t a = scf[i] < 0 ? -scf[i] : scf[i];
        scf_max = a > scf_max ? a : scf_max;
    }

    bool lim = scf_max > 0x3fffff - 327680;

    *lfcb_idx = resolve_codebook_fx(scf, sns_lfcb_q16, lim);
    *hfcb_idx = resolve_codebook_fx(scf + 8, sns_hfcb_q16, lim);
}

static int resolve_codebook_fx(const int32_t *scf, const int32_t (*cb)[8], bool lim)
{
#if LC3_S3_VECTOR
    if (!lim)
        return lc3_s3_sns_codebook(scf, cb);
#endif

    uint32_t dmax = UINT32_MAX;
    int idx = 0;

    for (int icb = 0; icb < 32; icb++) {
        uint32_t d = 0;

        if (!lim) {
            d = resolve_term_fx(scf[0] - cb[icb][0]) +
                resolve_term_fx(scf[1] - cb[icb][1]) +
                resolve_term_fx(scf[2] - cb[icb][2]);

            if (d >= dmax)
                continue;

            for (int i = 3; i < 8; i++)
                d += resolve_term_fx(scf[i] - cb[icb][i]);

        } else {
            for (int i = 0; i < 8; i++) {
                int32_t di = scf[i] - cb[icb][i];
                di = di > 0x3fffff ? 0x3fffff : di < -0x3fffff ? -0x3fffff : di;
                d += resolve_term_fx(di);
            }
        }

        if (d < dmax)
            idx = icb, dmax = d;
    }

    return idx;
}

static inline uint32_t resolve_term_fx(int32_t d)
{
    d <<= 8;
    return (uint32_t)fx_mulh(d, d);
}

/**
 * Quantization of codebooks residual, as quantize(); returns the pulse
 * configurations c with their signs. The pulse search runs on the magnitudes
 * scaled to 12 bits, and the shape and gain choice minimizes the same mean
 * square error, as g^2 - 2 g (x . c) / |c| (the normalized shape has unit energy).
 */
static void quantize_fx(const int32_t *scf, int lfcb_idx, int hfcb_idx,
    int (*c)[16], int *shape_idx, int *gain_idx)
{
    /* --- Residual --- */

    const int32_t *lfcb = sns_lfcb_q16[lfcb_idx];
    const int32_t *hfcb = sns_hfcb_q16[hfcb_idx];
#if LC3_S3_VECTOR
    int32_t r[16], x[16] __attribute__((aligned(16)));
#else
    int32_t r[16], x[16];
#endif

    for (int i = 0; i < 8; i++) {
        r[  i] = scf[  i] - lfcb[i];
        r[8+i] = scf[8+i] - hfcb[i];
    }

    dct16_fx(r, x, false);

    /* --- Magnitudes, and their 12-bit form for the pulse search ---
     * with xs < 2^12 and at most 11 pulses, corr + xs < 2^16: squares fit 32 bits */

#if LC3_S3_VECTOR
    int32_t xm[16] __attribute__((aligned(16))), xs[16] __attribute__((aligned(16)));
    int32_t xs_sum = lc3_s3_sns_magnitudes(x, xm, xs);
    int32_t dots[4], c2s[4];    /* c2s: the energies of the configurations */
#else
    int32_t xm[16], xs[16];
    int32_t xm_max = 0;

    for (int i = 0; i < 16; i++) {
        xm[i] = x[i] < 0 ? -x[i] : x[i];
        xm_max = xm[i] > xm_max ? xm[i] : xm_max;
    }

    int sh = xm_max ? 20 - __builtin_clz((uint32_t)xm_max) : 0;
    int32_t xs_sum = 0;

    for (int i = 0; i < 16; i++) {
        xs[i] = sh >= 0 ? xm[i] >> sh : xm[i] << -sh;
        xs_sum += xs[i];
    }
#endif

    /* --- Shape 3 candidate ---
     * Project to or below pyramid N = 16, K = 6,
     * then add unit pulses until you reach K = 6, over N = 16 */

    int32_t corr = 0, energy = 0;
    int npulses = 0;

    /* xs[i] 5 / xs_sum as 2 xs[i] 5 times the reciprocal of 2 xs_sum rounded up: exact for xs[i] <= xs_sum, xs[i] < 2^12,
     * xs_sum < 2^16 (checked over the whole range) */
    uint32_t xs_rcp = xs_sum ? UINT32_MAX / (2 * (uint32_t)xs_sum) + 1 : 0;

    for (int i = 0; i < 16; i++) {
        c[3][i] = (int32_t)mulhu32((uint32_t)(xs[i] * 2 * (6 - 1)), xs_rcp);
        npulses += c[3][i];
        corr    += c[3][i] * xs[i];
        energy  += c[3][i] * c[3][i];
    }

    add_pulse_fx(xs, c[3], 16, npulses, 6, &corr, &energy);
#if LC3_S3_VECTOR
    c2s[3] = energy;
#endif
    npulses = 6;

    /* --- Shape 2 candidate ---
     * Add unit pulses until you reach K = 8 on shape 3 */

    memcpy(c[2], c[3], sizeof(c[2]));

    add_pulse_fx(xs, c[2], 16, npulses, 8, &corr, &energy);
#if LC3_S3_VECTOR
    c2s[2] = energy;
#endif
    npulses = 8;

    /* --- Shape 1 candidate ---
     * Remove any unit pulses from shape 2 that are not part of 0 to 9
     * Update energy and correlation terms accordingly
     * Add unit pulses until you reach K = 10, over N = 10 */

    memcpy(c[1], c[2], sizeof(c[1]));

    for (int i = 10; i < 16; i++) {
        c[1][i] = 0;
        npulses -= c[2][i];
        corr    -= c[2][i] * xs[i];
        energy  -= c[2][i] * c[2][i];
    }

    add_pulse_fx(xs, c[1], 10, npulses, 10, &corr, &energy);
#if LC3_S3_VECTOR
    c2s[1] = energy;
#endif
    npulses = 10;

    /* --- Shape 0 candidate ---
     * Add unit pulses until you reach K = 1, on shape 1 */

    memcpy(c[0], c[1], sizeof(c[0]));

    add_pulse_fx(xs + 10, c[0] + 10, 6, 0, 1, &corr, &energy);
#if LC3_S3_VECTOR
    c2s[0] = energy;
#endif

    /* --- Determine shape & gain index ---
     * mse = |x|^2 - 2 g (x . c) / |c| + g^2, in Q28 without the constant |x|^2,
     * the projection (x . c) / |c| in Q16 on the full precision magnitudes */

    int64_t mse_min = INT64_MAX;
    *shape_idx = *gain_idx = 0;
#if LC3_S3_VECTOR
    lc3_s3_sns_dots(c, xm, dots);
#endif

    for (int ic = 0; ic < 4; ic++) {
#if LC3_S3_VECTOR
        int32_t dot = dots[ic], c2 = c2s[ic];
#else
        int32_t dot = 0, c2 = 0;
        for (int i = 0; i < 16; i++) {
            dot += c[ic][i] * xm[i];
            c2  += c[ic][i] * c[ic][i];
        }
#endif

        int32_t proj = (int32_t)(((int64_t)dot * rsqrt_q30[c2] + (1 << 29)) >> 30);
        int64_t cmse_min = INT64_MAX;
        int cgain_idx = 0;

        for (int ig = 0; ig < lc3_sns_vq_gains[ic].count; ig++) {
            int32_t g = sns_vq_gains_q12[ic][ig];
            int64_t mse = ((int64_t)(g * g) << 4) - 2 * (int64_t)g * proj;

            if (mse < cmse_min) {
                cgain_idx = ig,
                cmse_min = mse;
            }
        }

        if (cmse_min < mse_min) {
            *shape_idx = ic, *gain_idx = cgain_idx;
            mse_min = cmse_min;
        }
    }

    /* --- Add sign --- */

#if LC3_S3_VECTOR
    lc3_s3_sns_signs(c, x);
#else
    for (int j = 0; j < 16; j++) {
        int32_t m = x[j] >> 31;
        for (int i = 0; i < 4; i++)
            c[i][j] = (c[i][j] ^ m) - m;
    }
#endif
}

/**
 * Unquantization of codebooks residual, as unquantize(), from the signed pulse
 * configuration c: scf = cb + g / |c| idct(c), in Q16
 */
static void unquantize_fx(int lfcb_idx, int hfcb_idx,
    const int *c, int shape, int gain, int32_t *scf)
{
    const int32_t *lfcb = sns_lfcb_q16[lfcb_idx];
    const int32_t *hfcb = sns_hfcb_q16[hfcb_idx];

    int32_t c2 = 0;
    for (int i = 0; i < 16; i++)
        c2 += c[i] * c[i];

    /* g / |c| in Q16 */
    int32_t k = (int32_t)(((int64_t)sns_vq_gains_q12[shape][gain] * rsqrt_q30[c2] + (1 << 25)) >> 26);

    int32_t u[16];
    for (int i = 0; i < 16; i++)
        u[i] = c[i] * k;

#if LC3_S3_VECTOR
    lc3_s3_idct16(u, scf, dct16_q32);
#else
    dct16_fx(u, scf, true);
#endif

    for (int i = 0; i < 8; i++)
        scf[i] += lfcb[i];

    for (int i = 8; i < 16; i++)
        scf[i] += hfcb[i-8];
}

/**
 * SNS gain of each band, as spectral_shaping() (not inverted), in Q20: the gains
 * 2^-scf times 2^20, limited to 2147483520 as in the float form; the
 * interpolated scale factors are kept in Q19 (times 8 in Q16)
 */
static void band_gains_fx(enum lc3_dt dt, enum lc3_srate sr, const int32_t *scf_q, int32_t *gq)
{
    /* --- Interpolate scale factors --- */

    int32_t scf[LC3_MAX_BANDS];
    int32_t s0, s1 = scf_q[0];

    scf[0] = scf[1] = 8 * s1;
    for (int i = 0; i < 15; i++) {
        s0 = s1, s1 = scf_q[i+1];
        int32_t d = s1 - s0;
        scf[4*i+2] = 8 * s0 + 1 * d;
        scf[4*i+3] = 8 * s0 + 3 * d;
        scf[4*i+4] = 8 * s0 + 5 * d;
        scf[4*i+5] = 8 * s0 + 7 * d;
    }
    scf[62] = 8 * s1 + 1 * (s1 - s0);
    scf[63] = 8 * s1 + 3 * (s1 - s0);

    int nb = lc3_num_bands[dt][sr];
    int n4 = nb < 32 ? 32 % nb : 0;
    int n2 = nb < 32 ? nb - n4 : LC3_MAX_BANDS - nb;

    for (int i4 = 0; i4 < n4; i4++)
        scf[i4] = (scf[4*i4+0] + scf[4*i4+1] +
                   scf[4*i4+2] + scf[4*i4+3] + 2) >> 2;

    for (int i2 = n4; i2 < n4+n2; i2++)
        scf[i2] = (scf[2*(n4+i2)] + scf[2*(n4+i2)+1] + 1) >> 1;

    if (n4 + n2)
        memmove(scf + n4 + n2, scf + 4*n4 + 2*n2, (nb - n4 - n2) * sizeof(*scf));

    /* --- Gains ---
     * t = 20 - scf in Q19: integer part n, 6 bits of segment and 13 bits of fraction;
     * 2^t = 2^n v / 2^30 with v = 2^frac in Q30, in [2^30, 2^31] */

#if LC3_S3_VECTOR
    lc3_s3_sns_exp2(scf, gq, nb, exp2_q30);
    return;
#endif

    for (int ib = 0; ib < nb; ib++) {
        int32_t t = (20 << 19) - scf[ib];
        int n = t >> 19;
        int k = (t >> 13) & 63;
        uint32_t f = (uint32_t)t & 0x1fff;
        uint32_t v = exp2_q30[k] + mulhu32((exp2_q30[k+1] - exp2_q30[k]) << 6, f << 13);

        if (n >= 31 || (n == 30 && v > 2147483520u))
            gq[ib] = 2147483520;
        else if (n <= -2)
            gq[ib] = 0;
        else if (n == 30)
            gq[ib] = (int32_t)v;
        else
            gq[ib] = (int32_t)(((v >> (29 - n)) + 1) >> 1);
    }
}

/**
 * Sub-procedure of `quantize_fx()`, add unit pulse, as add_pulse()
 * x values below 2^12 and corr + x below 2^16: the compares of
 * (corr + x)^2 / energy are exact in 64 bits
 */
static void add_pulse_fx(const int32_t *x, int *y, int n,
    int start, int end, int32_t *corr, int32_t *energy)
{
#if LC3_S3_VECTOR
    int32_t ce[2] = { *corr, *energy };
    lc3_s3_sns_pulses(x, y, n, end - start, ce);
    *corr = ce[0], *energy = ce[1];
    return;
#endif

    for (int k = start; k < end; k++) {
        uint32_t best_c2 = (uint32_t)((*corr + x[0]) * (*corr + x[0]));
        uint32_t best_e = (uint32_t)(*energy + 2*y[0] + 1);
        int nbest = 0;

        for (int i = 1; i < n; i++) {
            uint32_t c2 = (uint32_t)((*corr + x[i]) * (*corr + x[i]));
            uint32_t e  = (uint32_t)(*energy + 2*y[i] + 1);

            if ((uint64_t)c2 * best_e > (uint64_t)e * best_c2)
                best_c2 = c2, best_e = e, nbest = i;
        }

        *corr += x[nbest];
        *energy += 2*y[nbest] + 1;
        y[nbest]++;
    }
}

/**
 * DCT-16 of dct16_forward() (inv false) or dct16_inverse() (inv true) in Q16,
 * on values below 256 (results below 512): the mirrored inputs are split into
 * sums and differences, level by level; each level multiplies its differences
 * by the odd rows of dct16_q32 (Q32, so the products keep the scale of the
 * inputs, shifted to Q22 down to Q20 for the headroom of the differences).
 * The last level, of two sums, has the factors 1/4 (inverse: the same steps in
 * reverse).
 */
static void dct16_fx(const int32_t *x, int32_t *y, bool inv)
{
#if LC3_S3_VECTOR
    (inv ? lc3_s3_idct16 : lc3_s3_dct16)(x, y, dct16_q32);
    return;
#endif

    int32_t a[16];

    if (!inv) {
        int32_t v[8];
        const int32_t *t = dct16_q32;

        memcpy(a, x, sizeof(a));

        for (int n = 8, lev = 0; n > 1; n >>= 1, lev++) {
            int sc = 6 - lev;

            for (int i = 0; i < n; i++) {
                int32_t p = a[i], q = a[2*n-1-i];
                a[i] = p + q;
                v[i] = (p - q) << sc;
            }

            for (int j = 0; j < n; j++, t += n) {
                uint32_t acc = 0;

                for (int i = 0; i < n; i++)
                    acc += (uint32_t)fx_mulh(v[i], t[i]);

                y[(2*j+1) << lev] = ((int32_t)acc + (1 << (sc-1))) >> sc;
            }
        }

        y[0] = (a[0] + a[1] + 2) >> 2;
        y[8] = (a[0] - a[1] + 2) >> 2;

    } else {
        int32_t w[14];
        const int32_t *t = dct16_q32 + 84;

        /* the odd frequencies of each level, in order */
        for (int n = 2, lev = 2; n <= 8; n <<= 1, lev--)
            for (int j = 0; j < n; j++)
                w[n-2 + j] = x[(2*j+1) << lev] << 6;

        a[0] = (x[0] + x[8]) << 4;
        a[1] = (x[0] - x[8]) << 4;

        for (int n = 2; n <= 8; n <<= 1) {
            t -= n*n;

            for (int i = 0; i < n; i++) {
                uint32_t acc = 0;

                for (int j = 0; j < n; j++)
                    acc += (uint32_t)fx_mulh(w[n-2 + j], t[j*n + i]);

                int32_t p = a[i];
                a[i] = p + (int32_t)acc;
                a[2*n-1-i] = p - (int32_t)acc;
            }
        }

        for (int i = 0; i < 16; i++)
            y[i] = (a[i] + (1 << 5)) >> 6;
    }
}

/**
 * log2(v) in Q16 for v > 0: the bit length and a 64-segment table with
 * linear interpolation over the next 12 bits
 */
static int32_t log2_fx(uint64_t v)
{
    int bl = fx_bitlen64(v);
    uint32_t m = bl > 32 ? (uint32_t)(v >> (bl - 32)) : (uint32_t)v << (32 - bl);
    int k = (m >> 25) & 63;
    uint32_t f = (m >> 13) & 0xfff;
    int32_t l = log2_q24[k] + (int32_t)(((uint32_t)(log2_q24[k+1] - log2_q24[k]) * f) >> 12);

    return ((bl - 1) << 16) + ((l + (1 << 7)) >> 8);
}

/* bit length of v (0 for 0) */
static inline int fx_bitlen64(uint64_t v)
{
    uint32_t hi = (uint32_t)(v >> 32);
    return hi ? 64 - __builtin_clz(hi) : (uint32_t)v ? 32 - __builtin_clz((uint32_t)v) : 0;
}

/* high 32 bits of a signed 32 x 32 product (one mulh on RV32IM) */
static inline int32_t fx_mulh(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b) >> 32);
}

/* high 32 bits of an unsigned 32 x 32 product (one mulhu on RV32IM) */
static inline uint32_t mulhu32(uint32_t a, uint32_t b)
{
    return (uint32_t)(((uint64_t)a * b) >> 32);
}

/* a / d rounded to nearest, d > 0 */
static inline int32_t fx_rdiv(int32_t a, int32_t d)
{
    return (a >= 0 ? a + d / 2 : a - d / 2) / d;
}


/* ----------------------------------------------------------------------------
 *  Integer synthesis (fast decoder, lc3_fast_decode 1)
 * -------------------------------------------------------------------------- */

/**
 * SNS synthesis gains with no float: the scale factors decoded as in
 * lc3_sns_synthesize() (unquantize_fx(), Q16) and interpolated per band as
 * spectral_shaping() does for the inverse shaping, plus the global gain g_log2
 * (log2, Q19). The gain of band b is 2^n[b] m[b] / 2^29, m[b] in [2^29, 2^30].
 */
void lc3_sns_synthesize_fx(enum lc3_dt dt, enum lc3_srate sr,
    const lc3_sns_data_t *data, int32_t g_log2, int8_t *n, int32_t *m)
{
    int c[16];
    int32_t scf_q[16], scf[LC3_MAX_BANDS];

    deenumerate(data->shape,
        data->idx_a, data->ls_a, data->idx_b, data->ls_b, c);

    unquantize_fx(data->lfcb, data->hfcb, c, data->shape, data->gain, scf_q);

    /* --- Interpolate scale factors, Q19 --- */

    int32_t s0, s1 = scf_q[0];

    scf[0] = scf[1] = 8 * s1;
    for (int i = 0; i < 15; i++) {
        s0 = s1, s1 = scf_q[i+1];
        int32_t d = s1 - s0;
        scf[4*i+2] = 8 * s0 + 1 * d;
        scf[4*i+3] = 8 * s0 + 3 * d;
        scf[4*i+4] = 8 * s0 + 5 * d;
        scf[4*i+5] = 8 * s0 + 7 * d;
    }
    scf[62] = 8 * s1 + 1 * (s1 - s0);
    scf[63] = 8 * s1 + 3 * (s1 - s0);

    int nb = lc3_num_bands[dt][sr];
    int n4 = nb < 32 ? 32 % nb : 0;
    int n2 = nb < 32 ? nb - n4 : LC3_MAX_BANDS - nb;

    for (int i4 = 0; i4 < n4; i4++)
        scf[i4] = (scf[4*i4+0] + scf[4*i4+1] +
                   scf[4*i4+2] + scf[4*i4+3] + 2) >> 2;

    for (int i2 = n4; i2 < n4+n2; i2++)
        scf[i2] = (scf[2*(n4+i2)] + scf[2*(n4+i2)+1] + 1) >> 1;

    if (n4 + n2)
        memmove(scf + n4 + n2, scf + 4*n4 + 2*n2, (nb - n4 - n2) * sizeof(*scf));

    /* --- Gains: t = scf + g_log2 in Q19, integer part n,
     *     6 bits of segment and 13 bits of fraction --- */

#if LC3_S3_VECTOR
    lc3_s3_sns_gains(scf, nb, g_log2, exp2_q30, n, m);
    return;
#endif

    for (int ib = 0; ib < nb; ib++) {
        int32_t t = scf[ib] + g_log2;
        int k = (t >> 13) & 63;
        uint32_t f = (uint32_t)t & 0x1fff;
        uint32_t v = exp2_q30[k] + (uint32_t)(((uint64_t)(exp2_q30[k+1] - exp2_q30[k]) * f) >> 13);

        n[ib] = (int8_t)LC3_CLIP(t >> 19, -128, 127);
        m[ib] = (int32_t)((v + 1) >> 1);
    }
}
