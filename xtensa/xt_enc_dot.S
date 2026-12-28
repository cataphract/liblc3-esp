/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Kernels that the TNS and the LTPF analysis share: correlation and magnitude. See xt_enc_dot.h. */

#include "xt_asm.h"

/* void lc3_xt_correlate(const int16_t *a, const int16_t *b, int n32, int32_t *y, int nc, int step) */
FUNC lc3_xt_correlate
    entry   a1, 32
    slli    a8, a4, 6
    addi    a9, a8, 48
    sub     a9, a7, a9              /* from the end of b to the next lag */
    addi    a8, a8, 32              /* bytes read of a */
1:  ee.zero.accx
    MAC32_START a2, a3
    loopgtz a4, 2f
    MAC32   a2, a3
2:  add     a3, a3, a9
    sub     a2, a2, a8
    rur.accx_0 a10
    addi    a6, a6, -1
    s32i    a10, a5, 0
    addi    a5, a5, 4
    bnez    a6, 1b
    retw
ENDFUNC lc3_xt_correlate

/* The largest of v and ~v over the n values of x: a2 = x, a3 = its bytes. The first and the last vector are read
 * unaligned, the blocks between them aligned. Leaves the 4 words ored in a2 */
    .macro  SCAN type
    add     a4, a2, a3
    addi    a5, a4, -16
    ee.ld.128.usar.ip q0, a2, 16
    ee.vld.128.ip q1, a2, -16
    ee.src.q q2, q0, q1
    ee.ld.128.usar.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 0
    ee.src.q q4, q0, q1
    ee.vmin.\type q3, q2, q4
    ee.vmax.\type q2, q2, q4
    movi    a6, -16
    and     a2, a2, a6              /* the block of the first value was read, the next one follows */
    addi    a2, a2, 16
    sub     a4, a4, a2
    srli    a4, a4, 4
    ee.vld.128.ip q0, a2, 16
    loopgtz a4, 1f
    ee.vmin.\type q3, q3, q0
    ee.vmax.\type\().ld.incp q0, a2, q2, q2, q0
1:  ee.notq q3, q3
    ee.vmax.\type q2, q2, q3
    OR_LANES a2, q2, a2, a3, a4, a5
    .endm

/* uint32_t lc3_xt_magnitude_s16(const int16_t *x, int n) */
FUNC lc3_xt_magnitude_s16
    entry   a1, 32
    slli    a3, a3, 1
    SCAN    s16
    srli    a3, a2, 16
    or      a2, a2, a3
    extui   a2, a2, 0, 16
    retw
ENDFUNC lc3_xt_magnitude_s16

/* uint32_t lc3_xt_magnitude_s32(const int32_t *x, int n) */
FUNC lc3_xt_magnitude_s32
    entry   a1, 32
    slli    a3, a3, 2
    SCAN    s32
    retw
ENDFUNC lc3_xt_magnitude_s32
