/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* What the kernels of xt_enc_spec.S know of the C code. The offsets and sizes are checked in xt_enc_spec.c. */
#ifndef LC3_XT_ENC_SPEC_ASM_H
#define LC3_XT_ENC_SPEC_ASM_H

/* one bit, in the unit of lc3_spectrum_bits */
#define BIT 2048

/* bytes of lc3_spectrum_index_fx for one half of the spectrum */
#define INDEX_HALF 256

/* the levels of estimate_gain_fx() in dB, Q16, with the roundings of spec.c: 10 log10(2) up, 20 log10(2) down, 10 log10(256),
 * and the least that a block counts for */
#define DB_PER_BIT    197284
#define DB_PER_BIT_X2 394566
#define DB_256        1578276
#define LEVEL_MIN     176947    /* 2.7 */

/* struct lc3_xt_level_sum */
#define LEVEL_J     0
#define LEVEL_SLOPE 4

/* struct lc3_xt_quant */
#define QUANT_X         0
#define QUANT_Q         4
#define QUANT_GM        8
#define QUANT_SHIFT     12
#define QUANT_THR       16
#define QUANT_PAIRS0    20
#define QUANT_PAIRS1    24
#define QUANT_INDEX     28
#define QUANT_ROWS      32
#define QUANT_BITS      36
#define QUANT_BUDGET    40
#define QUANT_LSB_MODE  44
#define QUANT_X_END     48
#define QUANT_NBITS_END 52
#define QUANT_LSB       56
#define QUANT_LSB_END   60

/* struct lc3_xt_put */
#define PUT_Q           0
#define PUT_PAIRS0      4
#define PUT_PAIRS1      8
#define PUT_INDEX       12
#define PUT_ROWS        16
#define PUT_LOWS        20
#define PUT_LSB_MODE    24

/* struct lc3_bits */
#define BITS_LOW         4
#define BITS_RANGE       8
#define BITS_CACHE       12
#define BITS_CARRY       16
#define BITS_CARRY_COUNT 20
#define BITS_ACCU_V      28
#define BITS_ACCU_N      32
#define BITS_END         44
#define BITS_P_FW        48
#define BITS_P_BW        52

#endif
