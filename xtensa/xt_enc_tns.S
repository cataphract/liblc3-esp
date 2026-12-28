/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Kernels of the TNS analysis. See xt_enc_tns.h. */

#include "xt_asm.h"

/* void lc3_xt_round_s32_s16(const int32_t *x, int16_t *y, int n8, int sh, const int32_t *rnd) */
FUNC lc3_xt_round_s32_s16
    entry   a1, 32
    ssr     a5
    ee.vldbc.32 q7, a6
    ee.ld.128.usar.ip q0, a2, 16
    ee.vld.128.ip q1, a2, 16
    loopgtz a4, 1f
    ee.src.q.ld.ip q2, a2, 16, q0, q1
    ee.vadds.s32 q3, q0, q7
    ee.src.q.ld.ip q0, a2, 16, q1, q2
    ee.vadds.s32 q4, q1, q7
    ee.vsr.32 q3, q3
    ee.vsr.32 q4, q4
    ee.orq  q1, q0, q0
    ee.vunzip.16 q3, q4
    ee.orq  q0, q2, q2
    ee.vst.128.ip q3, a3, 16
1:  retw
ENDFUNC lc3_xt_round_s32_s16

/* void lc3_xt_shift_s32(int32_t *x, int n4, int shr, int shl) */
FUNC lc3_xt_shift_s32
    entry   a1, 32
    mov     a6, a2
    ee.vld.128.ip q0, a2, 16
    bnez    a5, 2f
    ssr     a4
    loopgtz a3, 1f
    ee.vsr.32 q1, q0
    ee.vld.128.ip q0, a2, 16
    ee.vst.128.ip q1, a6, 16
1:  retw
2:  ssr     a5
    loopgtz a3, 3f
    ee.vsl.32 q1, q0
    ee.vld.128.ip q0, a2, 16
    ee.vst.128.ip q1, a6, 16
3:  retw
ENDFUNC lc3_xt_shift_s32

/* void lc3_xt_unshift_s32(int32_t *x, int n4, int shr, int shl, const int32_t c[4])
 * c: the rounding of the right shift, lim, -lim, -INT32_MAX */
FUNC lc3_xt_unshift_s32
    entry   a1, 32
    mov     a7, a2
    beqz    a5, 2f
    ssr     a5
    ee.vldbc.32.ip q7, a6, 4
    ee.vld.128.ip q0, a2, 16
    loopgtz a3, 1f
    ee.vadds.s32 q1, q0, q7
    ee.vld.128.ip q0, a2, 16
    ee.vsr.32 q1, q1
    ee.vst.128.ip q1, a7, 16
1:  retw
2:  ssr     a4
    addi    a6, a6, 4
    ee.vldbc.32.ip q7, a6, 4        /* lim */
    ee.vldbc.32.ip q6, a6, 4        /* -lim */
    ee.vldbc.32.ip q5, a6, 4        /* -INT32_MAX: ~ of it is INT32_MAX - 1 */
    loopgtz a3, 3f
    ee.vld.128.ip q0, a2, 16
    ee.vcmp.gt.s32 q1, q0, q7
    ee.vcmp.lt.s32 q2, q0, q6
    ee.vsl.32 q0, q0
    ee.orq  q3, q1, q2
    ee.notq q3, q3
    ee.andq q0, q0, q3              /* 0 where it saturates */
    ee.andq q2, q2, q5
    ee.orq  q0, q0, q2
    ee.xorq q4, q1, q5              /* ~(-INT32_MAX) = 2^31 - 2 where q1 is set */
    ee.andq q4, q4, q1
    ee.vsubs.s32 q4, q4, q1         /* + 1 */
    ee.orq  q0, q0, q4
    ee.vst.128.ip q0, a7, 16
3:  retw
ENDFUNC lc3_xt_unshift_s32

/* One sample through 4 stages of the lattice. \s0 to \s3: the states. The backward value of each stage replaces its
 * state, which makes it the state of the next stage for the next sample: the registers rotate by one a sample. */
    .macro  STAGE s r
    mulsh   a14, \r, \s
    mulsh   a13, \r, a12
    addx2   a12, a14, a12
    addx2   \s, a13, \s
    .endm

    .macro  SAMPLE ofs s0 s1 s2 s3
    l32i    a12, a2, \ofs
    STAGE   \s0, a4
    STAGE   \s1, a5
    STAGE   \s2, a6
    STAGE   \s3, a7
    s32i    \s3, a15, \ofs
    l32i    \s3, a3, \ofs
    s32i    a12, a2, \ofs
    .endm

    .macro  STATE op s0 s1 s2 s3
    \op     \s0, a12, 0
    \op     \s1, a12, 4
    \op     \s2, a12, 8
    \op     \s3, a12, 12
    .endm

/* void lc3_xt_lattice_4(int32_t *f, const int32_t *b, int32_t *b_out, int n, const int32_t r[4], int32_t s[4]) */
FUNC lc3_xt_lattice_4
    entry   a1, 48
    s32i    a7, a1, 0
    s32i    a0, a1, 4
    mov     a15, a4
    mov     a12, a7
    addi    a13, a5, 3
    srli    a0, a13, 2              /* groups of 4 samples, the first one entered at its sample -n & 3 */
    neg     a13, a5
    extui   a13, a13, 0, 2
    mov     a14, a6
    l32i    a4, a14, 0
    l32i    a5, a14, 4
    l32i    a6, a14, 8
    l32i    a7, a14, 12
    slli    a14, a13, 2
    sub     a2, a2, a14
    sub     a3, a3, a14
    sub     a15, a15, a14
    beqi    a13, 1, .Lin1
    beqi    a13, 2, .Lin2
    beqi    a13, 3, .Lin3
    STATE   l32i, a8, a9, a10, a11
.Lgroup:
    SAMPLE  0, a8, a9, a10, a11
.Lsample1:
    SAMPLE  4, a11, a8, a9, a10
.Lsample2:
    SAMPLE  8, a10, a11, a8, a9
.Lsample3:
    SAMPLE  12, a9, a10, a11, a8
    addi    a0, a0, -1
    addi    a2, a2, 16
    addi    a3, a3, 16
    addi    a15, a15, 16
    bnez    a0, .Lgroup
    l32i    a12, a1, 0
    l32i    a0, a1, 4
    STATE   s32i, a8, a9, a10, a11
    retw
.Lin1:
    STATE   l32i, a11, a8, a9, a10
    j       .Lsample1
.Lin2:
    STATE   l32i, a10, a11, a8, a9
    j       .Lsample2
.Lin3:
    STATE   l32i, a9, a10, a11, a8
    j       .Lsample3
ENDFUNC lc3_xt_lattice_4

/* int32_t lc3_xt_reflection(int32_t r[9], int32_t rc[8]) */
FUNC lc3_xt_reflection
    entry   a1, 80                  /* v[9] at a1 */
    mov     a5, a2
    mov     a6, a1
    movi    a4, 9
    loop    a4, 1f
    l32i    a7, a5, 0
    addi    a5, a5, 4
    s32i    a7, a6, 0
    addi    a6, a6, 4
1:  movi    a4, 8                   /* lags left */
    movi    a13, 1
    slli    a13, a13, 29
    neg     a15, a13
2:  l32i    a6, a1, 0               /* k = -r[m+1] / v[0], as tns_div31() */
    addi    a2, a2, 4
    blti    a6, 1, 6f
    l32i    a7, a2, 0
    nsau    a8, a6
    addi    a8, a8, -1
    ssl     a8
    sll     a9, a6
    neg     a7, a7
    sll     a7, a7
    extui   a10, a9, 15, 16
    movi    a11, -1
    quou    a11, a11, a10
    slli    a11, a11, 14
    muluh   a12, a11, a9
    srli    a10, a11, 1
    sub     a12, a13, a12
    mulsh   a12, a10, a12
    slli    a12, a12, 4
    add     a11, a11, a12           /* below 2^31 */
    mulsh   a11, a7, a11
    slli    a7, a11, 2
    bge     a11, a13, 4f
    bge     a15, a11, 5f
3:  s32i    a7, a3, 0
    addi    a3, a3, 4
    mov     a5, a2
    mov     a6, a1
    loop    a4, 1f
    l32i    a8, a5, 0
    l32i    a9, a6, 0
    mulsh   a10, a7, a8
    mulsh   a11, a7, a9
    addx2   a9, a10, a9
    addx2   a8, a11, a8
    s32i    a9, a6, 0
    addi    a6, a6, 4
    s32i    a8, a5, 0
    addi    a5, a5, 4
1:  addi    a4, a4, -1
    bnez    a4, 2b
    l32i    a2, a1, 0
    retw
4:  movi    a7, -1
    srli    a7, a7, 1
    j       3b
5:  movi    a7, 1
    slli    a7, a7, 31
    addi    a7, a7, 1
    j       3b
6:  movi    a7, 0
    loop    a4, 1f
    s32i    a7, a3, 0
    addi    a3, a3, 4
1:  mov     a2, a6
    retw
ENDFUNC lc3_xt_reflection
