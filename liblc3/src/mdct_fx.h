/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
#ifndef __LC3_MDCT_FX_H
#define __LC3_MDCT_FX_H

#include "common.h"

/* Integer forward MDCT of the fast encoder: x = current frame (ns int16, stride apart), d = delay line (nd int16, updated), y = ns
 * coefficients, int32 in Q4 (value x 16). 0 = done, -1 = out of memory for the tables. */
int lc3_mdct_forward_fx_q4(enum lc3_dt dt, enum lc3_srate sr,
    const int16_t *x, int stride, int16_t *d, int32_t *y);

/* Builds the tables of the forward transform and its window (the encoder setup checks it in fast mode); 0 = ready, -1 = out of
 * memory. */
int lc3_mdct_fx_forward_ready(enum lc3_dt dt, enum lc3_srate sr);

/* Integer inverse MDCT of the fast decoder (sample rate of the PCM equal to the coded one):
 * x = ns coefficients, below 2^22, equal to the float coefficients times 2^-e;
 * d = delay line (nd values, Q10, updated); y = ns output samples in Q10. x and y can be the same buffer.
 * lc3_mdct_fx_ready() builds the tables (shared with the forward transform but for the windows) and must have returned 0 before:
 * -1 = out of memory. */
int lc3_mdct_fx_ready(enum lc3_dt dt, enum lc3_srate sr);
void lc3_mdct_inverse_fx(enum lc3_dt dt, enum lc3_srate sr,
    const int32_t *x, int e, int32_t *d, int32_t *y);

#endif
