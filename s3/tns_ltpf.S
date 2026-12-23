/* Copyright 2026 cataphract
 * SPDX-License-Identifier: Apache-2.0
 *
 * Vector kernels of the ESP32-S3 for the TNS and LTPF analysis and the attack detector of the fast encoder. The
 * interfaces, with the alignment and the reads past the end of each one, are in tns_ltpf.h. */

    .macro  FUNC name
    .section .text.\name, "ax"
    .align  4
    .global \name
    .type   \name, @function
\name:
    .endm

    .macro  ENDFUNC name
    .size   \name, . - \name
    .endm

/* The products of 32 samples: a in q4 and q5 from \a, loaded one ahead, b in q0 to q3 from \b, realigned one ahead */
    .macro  MAC32 a b
    ee.vmulas.s16.accx.ld.ip.qup q3, \b, 16, q4, q0, q1, q2
    ee.vld.128.ip   q4, \a, 16
    ee.vmulas.s16.accx.ld.ip.qup q0, \b, 16, q5, q1, q2, q3
    ee.vld.128.ip   q5, \a, 16
    ee.vmulas.s16.accx.ld.ip.qup q1, \b, 16, q4, q2, q3, q0
    ee.vld.128.ip   q4, \a, 16
    ee.vmulas.s16.accx.ld.ip.qup q2, \b, 16, q5, q3, q0, q1
    ee.vld.128.ip   q5, \a, 16
    .endm

    .macro  MAC32_START a b
    ee.ld.128.usar.ip q0, \b, 16
    ee.vld.128.ip   q4, \a, 16
    ee.vld.128.ip   q1, \b, 16
    ee.vld.128.ip   q5, \a, 16
    ee.src.q.ld.ip  q2, \b, 16, q0, q1
    .endm

/* void lc3_s3_correlate(const int16_t *a, const int16_t *b, int n32, int32_t *y, int nc, int step) */
FUNC lc3_s3_correlate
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
ENDFUNC lc3_s3_correlate

/* int32_t lc3_s3_energy(const int16_t *x, int n8) */
FUNC lc3_s3_energy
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
ENDFUNC lc3_s3_energy

/* void lc3_s3_resample(const int16_t *h, const int16_t *x, int n32, int32_t *y, int n, const int step_log2p[2]) */
FUNC lc3_s3_resample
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
ENDFUNC lc3_s3_resample

/* void lc3_s3_hp50(int64_t s[2], const int32_t *x, int16_t *y, int n, const int32_t c[4])
 * c: b2, b1, a1, a2. a0 holds data in the loop */
FUNC lc3_s3_hp50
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
ENDFUNC lc3_s3_hp50

/* void lc3_s3_resample_6k4(const int16_t *x, int16_t *y, int n8, const int16_t c[4]) */
FUNC lc3_s3_resample_6k4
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
ENDFUNC lc3_s3_resample_6k4

/* void lc3_s3_interpolate(const int16_t *x, int16_t *y, int n8, const int16_t h[4]) */
FUNC lc3_s3_interpolate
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
ENDFUNC lc3_s3_interpolate

/* void lc3_s3_shift_down_s16(int16_t *x, int n8, int sh, const int16_t rnd_one[2]) */
FUNC lc3_s3_shift_down_s16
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
ENDFUNC lc3_s3_shift_down_s16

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
    ee.movi.32.a q2, a2, 0
    ee.movi.32.a q2, a3, 1
    ee.movi.32.a q2, a4, 2
    ee.movi.32.a q2, a5, 3
    or      a2, a2, a3
    or      a4, a4, a5
    or      a2, a2, a4
    .endm

/* uint32_t lc3_s3_magnitude_s16(const int16_t *x, int n) */
FUNC lc3_s3_magnitude_s16
    entry   a1, 32
    slli    a3, a3, 1
    SCAN    s16
    srli    a3, a2, 16
    or      a2, a2, a3
    extui   a2, a2, 0, 16
    retw
ENDFUNC lc3_s3_magnitude_s16

/* uint32_t lc3_s3_magnitude_s32(const int32_t *x, int n) */
FUNC lc3_s3_magnitude_s32
    entry   a1, 32
    slli    a3, a3, 2
    SCAN    s32
    retw
ENDFUNC lc3_s3_magnitude_s32

/* void lc3_s3_round_s32_s16(const int32_t *x, int16_t *y, int n8, int sh, const int32_t *rnd) */
FUNC lc3_s3_round_s32_s16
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
ENDFUNC lc3_s3_round_s32_s16

/* void lc3_s3_shift_s32(int32_t *x, int n4, int shr, int shl) */
FUNC lc3_s3_shift_s32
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
ENDFUNC lc3_s3_shift_s32

/* void lc3_s3_unshift_s32(int32_t *x, int n4, int shr, int shl, const int32_t c[4])
 * c: the rounding of the right shift, lim, -lim, -INT32_MAX */
FUNC lc3_s3_unshift_s32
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
    ee.vldbc.32.ip q5, a6, 4        /* -INT32_MAX; or -1 - it is INT32_MAX - 1 */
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
ENDFUNC lc3_s3_unshift_s32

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

/* void lc3_s3_lattice_4(int32_t *f, const int32_t *b, int32_t *b_out, int n, const int32_t r[4], int32_t s[4]) */
FUNC lc3_s3_lattice_4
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
ENDFUNC lc3_s3_lattice_4

/* int32_t lc3_s3_reflection(int32_t r[9], int32_t rc[8]) */
FUNC lc3_s3_reflection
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
ENDFUNC lc3_s3_reflection

/* int32_t lc3_s3_attdet_energy(const int16_t *x, int n8, const int16_t c[8]) */
FUNC lc3_s3_attdet_energy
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
ENDFUNC lc3_s3_attdet_energy
