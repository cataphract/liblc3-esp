/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Offsets of the structures the kernels of enc_spec.S read (checked in enc_spec.c), and the macros around a function. */
#ifndef LC3_S3_SPEC_ASM_H
#define LC3_S3_SPEC_ASM_H

#include "sdkconfig.h"

/* struct lc3_s3_quant */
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

/* struct lc3_s3_put */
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

#ifdef __ASSEMBLER__
/* each function has its own section, in internal RAM with the rest of the fast encoder */
    /* a function after its constants: SECT opens the section, before them */
    .macro SECT name
#if CONFIG_LC3_ENCODER_HOT_IN_IRAM
    .section .iram1.\name, "ax"
#else
    .section .text.\name, "ax"
#endif
    .align  4
    .endm
    .macro FUNC2 name
    .align  4
    .global \name
    .type   \name, @function
\name:
    .endm
    .macro FUNC name
    SECT    \name
    FUNC2   \name
    .endm
    .macro ENDFUNC name
    .size   \name, . - \name
    .endm
#endif

#endif
