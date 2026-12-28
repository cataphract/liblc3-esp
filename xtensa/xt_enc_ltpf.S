/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Kernels of the LTPF analysis. See xt_enc_ltpf.h. */

#include "xt_asm.h"

/* int32_t lc3_xt_energy(const int16_t *x, int n8) */
FUNC lc3_xt_energy
    entry   a1, 32
    ee.zero.accx
    ee.zero.q q3
    ee.ld.128.usar.ip q0, a2, 16
    loopgtz a3, 1f
    ee.vmulas.s16.accx.ld.ip q1, a2, 16, q3, q3
    ee.src.q.qup q3, q0, q1
1:  ee.vmulas.s16.accx q3, q3
    rur.accx_0 a2
    retw
ENDFUNC lc3_xt_energy

/* void lc3_xt_resample(const int16_t *h, const int16_t *x, int n32, int32_t *y, int n, const int step_log2p[2]) */
FUNC lc3_xt_resample
    entry   a1, 32
    l32i    a8, a7, 0               /* step */
    l32i    a7, a7, 4
    ssr     a7
    movi    a9, 1
    ssl     a7
    sll     a9, a9
    addi    a9, a9, -1              /* phases - 1 */
    ssr     a7
    slli    a10, a4, 6              /* bytes of a phase of h */
    movi    a11, 0                  /* phase */
1:  mull    a12, a11, a10
    mov     a13, a3
    add     a11, a11, a8
    add     a12, a12, a2
    ee.zero.accx
    MAC32_START a12, a13
    loopgtz a4, 2f
    MAC32   a12, a13
2:  srl     a14, a11
    and     a11, a11, a9
    rur.accx_0 a15
    addx2   a3, a14, a3
    addi    a6, a6, -1
    s32i    a15, a5, 0
    addi    a5, a5, 4
    bnez    a6, 1b
    retw
ENDFUNC lc3_xt_resample

/* void lc3_xt_hp50(int64_t s[2], const int32_t *x, int16_t *y, int n, const int32_t c[4])
 * c: b2, b1, a1, a2. a0 holds data in the loop */
FUNC lc3_xt_hp50
    entry   a1, 48
    s32i    a0, a1, 0
    s32i    a2, a1, 4
    mov     a7, a5
    l32i    a12, a6, 0              /* b2 */
    l32i    a13, a6, 4              /* b1 */
    l32i    a14, a6, 8              /* a1 */
    l32i    a15, a6, 12             /* a2 */
    l32i    a8, a2, 0               /* s1 in a9:a8 */
    l32i    a9, a2, 4
    l32i    a10, a2, 8              /* s2 in a11:a10 */
    l32i    a11, a2, 12
    ssai    30
    loopgtz a7, 1f
    l32i    a0, a3, 0
    addi    a3, a3, 4
    mull    a5, a0, a12             /* x b2 in a6:a5 */
    mulsh   a6, a0, a12
    add     a8, a8, a5
    saltu   a7, a8, a5
    add     a9, a9, a6
    add     a9, a9, a7
    src     a2, a9, a8              /* y = (s1 + x b2) >> 30 */
    mull    a8, a0, a13             /* s1 = s2 + x b1 - y a1 */
    mulsh   a9, a0, a13
    add     a10, a10, a8
    saltu   a7, a10, a8
    add     a11, a11, a9
    add     a11, a11, a7
    mull    a8, a2, a14
    mulsh   a9, a2, a14
    saltu   a7, a10, a8
    sub     a8, a10, a8
    sub     a9, a11, a9
    sub     a9, a9, a7
    mull    a10, a2, a15            /* s2 = x b2 - y a2 */
    mulsh   a11, a2, a15
    saltu   a7, a5, a10
    sub     a10, a5, a10
    sub     a11, a6, a11
    sub     a11, a11, a7
    srai    a2, a2, 15
    addi    a2, a2, 1
    srai    a2, a2, 1
    s16i    a2, a4, 0
    addi    a4, a4, 2
1:  l32i    a2, a1, 4
    l32i    a0, a1, 0
    s32i    a8, a2, 0
    s32i    a9, a2, 4
    s32i    a10, a2, 8
    s32i    a11, a2, 12
    retw
ENDFUNC lc3_xt_hp50

/* void lc3_xt_resample_6k4(const int16_t *x, int16_t *y, int n8, const int16_t c[4]) */
FUNC lc3_xt_resample_6k4
    entry   a1, 32
    ee.vld.l.64.ip q7, a5, 0        /* outer, inner and middle taps */
    ee.ld.128.usar.ip q4, a2, 16
    rur.sar_byte a8
    movi    a9, 2
    movi    a10, 4
    movi    a11, 16
    ee.vld.128.ip q5, a2, 16
    ee.vld.128.ip q6, a2, 16
    ee.src.q q0, q4, q5             /* q0: even samples, q1: odd samples */
    ee.src.q q1, q5, q6
    ee.vunzip.16 q0, q1
    loopgtz a4, 1f
    wur.sar_byte a8
    ee.vld.128.ip q4, a2, 16
    ee.vld.128.ip q5, a2, 16
    ee.src.q q2, q6, q4             /* q2, q3: the next 8 of each */
    ee.src.q q3, q4, q5
    ee.orq  q6, q5, q5
    ee.vunzip.16 q2, q3
    wur.sar_byte a9
    ee.zero.qacc
    ee.vsmulas.s16.qacc q0, q7, 0
    ee.vsmulas.s16.qacc q1, q7, 1
    ee.src.q q4, q0, q2
    ee.src.q q5, q1, q3
    ee.vsmulas.s16.qacc q4, q7, 2
    ee.vsmulas.s16.qacc q5, q7, 1
    wur.sar_byte a10
    ee.src.q q4, q0, q2
    ee.orq  q0, q2, q2
    ee.vsmulas.s16.qacc q4, q7, 0
    ee.orq  q1, q3, q3
    ee.srcmb.s16.qacc q4, a11, 0
    ee.vst.128.ip q4, a3, 16
1:  retw
ENDFUNC lc3_xt_resample_6k4

/* void lc3_xt_interpolate(const int16_t *x, int16_t *y, int n8, const int16_t h[4]) */
FUNC lc3_xt_interpolate
    entry   a1, 32
    ee.vld.l.64.ip q7, a5, 0
    ee.ld.128.usar.ip q6, a2, 16
    rur.sar_byte a8
    movi    a9, 2
    movi    a10, 4
    movi    a11, 6
    movi    a12, 15
    ee.vld.128.ip q5, a2, 16
    ee.src.q.qup q0, q6, q5
    loopgtz a4, 1f
    wur.sar_byte a8
    ee.vld.128.ip q5, a2, 16
    ee.zero.qacc
    ee.src.q.qup q1, q6, q5
    ee.vsmulas.s16.qacc q0, q7, 3
    wur.sar_byte a9
    ee.src.q q2, q0, q1
    wur.sar_byte a10
    ee.src.q q3, q0, q1
    wur.sar_byte a11
    ee.src.q q4, q0, q1
    ee.vsmulas.s16.qacc q2, q7, 2
    ee.vsmulas.s16.qacc q3, q7, 1
    ee.vsmulas.s16.qacc q4, q7, 0
    ee.orq  q0, q1, q1
    ee.srcmb.s16.qacc q2, a12, 0
    ee.vst.128.ip q2, a3, 16
1:  retw
ENDFUNC lc3_xt_interpolate

/* void lc3_xt_shift_down_s16(int16_t *x, int n8, int sh, const int16_t rnd_one[2]) */
FUNC lc3_xt_shift_down_s16
    entry   a1, 32
    ee.vldbc.16 q6, a5
    addi    a5, a5, 2
    ee.vldbc.16 q7, a5
    mov     a6, a2
    loopgtz a3, 1f
    ee.ldqa.s16.128.ip a2, 16
    ee.vmulas.s16.qacc q6, q7
    ee.srcmb.s16.qacc q0, a4, 0
    ee.vst.128.ip q0, a6, 16
1:  retw
ENDFUNC lc3_xt_shift_down_s16
