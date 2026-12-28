/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* What the decoder kernels know of the C code: checked in xt_dec.c, but for the generator of the noise. */
#ifndef LC3_XT_DEC_ASM_H
#define LC3_XT_DEC_ASM_H

/* lc3_spectrum_lows_fx: bytes per row; the escape symbol. lc3_spectrum_rows_fx: bytes per row */
#define LOWS_ROW   36
#define ROWS_ROW   4
#define SYM_ESCAPE 16

/* seed = seed SEED_MUL + SEED_ADD: the noise filling of LC3, as in spec.c */
#define SEED_MUL 31821
#define SEED_ADD 13849

/* struct xt_spec */
#define R_LOW    0
#define R_RANGE  4
#define R_PFW    8
#define R_AV     12
#define R_PBW    16
#define R_X      20
#define R_I      24
#define R_STATE  28
#define R_SEED   32
#define R_N      36
#define R_INDEX  40
#define R_END    44
#define R_START  48
#define R_SKIP   52

/* struct xt_band */
#define B_L   0
#define B_T   4
#define B_NP  8
#define B_N   12
#define B_NX  16
#define B_SIZE 20
#define B_EMPTY -1024     /* t and np of an empty band, far below any other */

#endif
