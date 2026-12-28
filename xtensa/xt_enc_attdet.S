/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Kernel of the attack detector. See xt_enc_attdet.h. */

#include "xt_asm.h"

/* int32_t lc3_xt_attdet_energy(const int16_t *x, int n8, const int16_t c[8]) */
FUNC lc3_xt_attdet_energy
    entry   a1, 32
    ee.vld.128.ip q7, a4, 0         /* 1, -4, 3, -1, 31 */
    addi    a4, a4, 8
    ee.vldbc.16 q6, a4
    addi    a4, a4, -2
    ee.vldbc.16 q5, a4
    movi    a8, 12
    movi    a9, 14
    movi    a10, 3
    addi    a2, a2, -16
    ee.zero.accx
    ee.vld.128.ip q0, a2, 16
    ssai    0
    loopgtz a3, 1f
    ee.vld.128.ip q1, a2, 16
    ee.zero.qacc
    wur.sar_byte a8
    ee.src.q q2, q0, q1
    wur.sar_byte a9
    ee.src.q q3, q0, q1
    ee.vsmulas.s16.qacc q2, q7, 0
    ee.vsmulas.s16.qacc q3, q7, 1
    ee.vsmulas.s16.qacc q1, q7, 2
    ee.orq  q0, q1, q1
    ee.srcmb.s16.qacc q2, a10, 0
    ee.vmul.s16 q3, q2, q2          /* the bits that each square loses in its shift by 5 */
    ee.vmulas.s16.accx q2, q2
    ee.andq q3, q3, q6
    ee.vmulas.s16.accx q3, q5
1:  movi    a8, 5
    ee.srs.accx a2, a8, 0
    retw
ENDFUNC lc3_xt_attdet_energy
