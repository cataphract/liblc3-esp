/* Copyright 2026 cataphract. Licensed under the Apache License, Version 2.0. */
/******************************************************************************
 *  Integer MDCT of the fast encoder and decoder for the ESP32-S3: the arithmetic of liblc3/src/mdct_fx.c, bit for bit.
 *
 *  The vector unit has no 32 x 32 multiplication: every product is a scalar mulsh, whose operands and results move
 *  between the AR and the vector registers lane by lane (one cycle each, as a load or a store). The vector unit does the
 *  additions, the loads and the stores.
 *
 *  The FFT works in place, on blocks of four complex numbers: four real parts, then four imaginary parts (32 bytes,
 *  aligned to 16). A stage leaves output k of a butterfly where its input k was, so the butterflies with equal twiddles
 *  lie side by side; the last stage writes its output in natural order. loc[j] is the byte offset of the first input of
 *  the butterflies with twiddle j; the first entries of the table serve every stage.
 *
 *  Vector additions saturate, those of C wrap: the ranges given in mdct_fx.c (every value below 2^30) exclude both.
 *
 *  Scheduling: one instruction per cycle; the result of a load, of mulsh and of a vector multiplication can be used by
 *  the second instruction after it without a stall.
 ******************************************************************************/

    .macro FUNC name
    .section .text.\name, "ax"
    .align  4
    .global \name
    .type   \name, @function
\name:
    .endm

    .macro END name
    .size   \name, . - \name
    .endm

/* qa[l], qb[l] <- a c1 + b c2, a c3 + b c4 for a = qa[l], b = qb[l] */
    .macro MUL2 qa, qb, l, c1, c2, c3, c4, a, b, t, u
    ee.movi.32.a \qa, \a, \l
    ee.movi.32.a \qb, \b, \l
    mulsh   \t, \a, \c1
    mulsh   \u, \b, \c2
    mulsh   \a, \a, \c3
    mulsh   \b, \b, \c4
    add.n   \t, \t, \u
    add.n   \a, \a, \b
    ee.movi.32.q \qa, \t, \l
    ee.movi.32.q \qb, \a, \l
    .endm

/* qr[l], qi[l] <- x w / 2 for the complex x at p (lane l), w = (wr, wi); real part: xr wr \op xi wx */
    .macro CMULC op, p, l, wr, wi, wx, qr, qi, a, b, t, u
    l32i.n  \a, \p, 4*\l
    l32i.n  \b, \p, 4*\l + 16
    mulsh   \t, \a, \wr
    mulsh   \u, \b, \wx
    mulsh   \a, \a, \wi
    mulsh   \b, \b, \wr
    \op     \t, \t, \u
    add.n   \a, \a, \b
    ee.movi.32.q \qr, \t, \l
    ee.movi.32.q \qi, \a, \l
    .endm

/* The same for w at memory tw: t = real part, wr = imaginary part. Real part: xr wr + xi (-wi) */
    .macro CMULM p, xo, tw, wo, a, b, wr, wi, t
    l32i.n  \a, \p, \xo
    l32i.n  \b, \p, \xo + 16
    l32i.n  \wr, \tw, \wo
    l32i.n  \wi, \tw, \wo + 4
    mulsh   \t, \a, \wr
    mulsh   \wr, \b, \wr
    mulsh   \a, \a, \wi
    neg     \wi, \wi
    mulsh   \b, \b, \wi
    add.n   \wr, \wr, \a
    add.n   \t, \t, \b
    .endm

/* void lc3_s3_fft5(int32_t *x, int n): n butterflies of radix 5 (n a multiple of 4), inputs n apart */
FUNC lc3_s3_fft5
    entry   a1, 32
    srli    a15, a3, 2              /* a15: blocks of 4 butterflies */
    slli    a3, a3, 3               /* a3, a4: +-stride */
    neg     a4, a3
    movi    a5, 663608942           /* cos 1 */
    movi    a6, -1737350766         /* cos 2 */
    movi    a7, -2042378317         /* sin 1 */
    movi    a8, -1262259218         /* sin 2 */
    neg     a9, a7
.Lf5:
    add     a10, a2, a3
    ee.vld.128.xp q4, a10, a3
    ee.vld.128.xp q5, a10, a3
    ee.vld.128.xp q6, a10, a3
    ee.vld.128.ip q7, a10, 16
    nop
    ee.vadds.s32 q0, q4, q7         /* s14 re */
    ee.vsubs.s32 q4, q4, q7         /* d14 re */
    ee.vadds.s32 q1, q5, q6         /* s23 re */
    ee.vsubs.s32 q5, q5, q6         /* d23 re */
    ee.vld.128.xp q7, a10, a4
    ee.vld.128.xp q6, a10, a4
    ee.vld.128.xp q3, a10, a4
    ee.vld.128.ip q2, a10, -16
    ee.vsubs.s32 q3, q3, q6         /* d23 im */
    ee.vld.128.ip q6, a2, 0
    ee.vsubs.s32 q2, q2, q7         /* d14 im */
    ee.vadds.s32 q7, q6, q0
    ee.vadds.s32 q7, q7, q1
    ee.vst.128.ip q7, a2, 16
    .irp l, 0, 1, 2, 3
    MUL2    q0, q1, \l, a5, a6, a6, a5, a11, a12, a13, a14
    .endr
    .irp l, 0, 1, 2, 3
    MUL2    q2, q3, \l, a7, a8, a8, a9, a11, a12, a13, a14
    .endr
    ee.vadds.s32 q7, q6, q0
    ee.vadds.s32 q7, q7, q0
    ee.vadds.s32 q2, q2, q2
    ee.vsubs.s32 q0, q7, q2
    ee.vadds.s32 q2, q7, q2
    ee.vadds.s32 q7, q6, q1
    ee.vadds.s32 q7, q7, q1
    ee.vadds.s32 q3, q3, q3
    ee.vsubs.s32 q1, q7, q3
    ee.vadds.s32 q3, q7, q3
    ee.vst.128.xp q0, a10, a3
    ee.vst.128.xp q1, a10, a3
    ee.vst.128.xp q3, a10, a3
    ee.vst.128.ip q2, a10, 16

    ee.vld.128.xp q7, a10, a4
    ee.vld.128.xp q2, a10, a4
    ee.vld.128.xp q1, a10, a4
    ee.vld.128.ip q0, a10, 0
    ee.vadds.s32 q1, q1, q2         /* s23 im */
    ee.vld.128.ip q6, a2, 0
    ee.vadds.s32 q0, q0, q7         /* s14 im */
    ee.vadds.s32 q7, q6, q0
    ee.vadds.s32 q7, q7, q1
    ee.vst.128.ip q7, a2, 16
    .irp l, 0, 1, 2, 3
    MUL2    q0, q1, \l, a5, a6, a6, a5, a11, a12, a13, a14
    .endr
    .irp l, 0, 1, 2, 3
    MUL2    q4, q5, \l, a7, a8, a8, a9, a11, a12, a13, a14
    .endr
    ee.vadds.s32 q7, q6, q0
    ee.vadds.s32 q7, q7, q0
    ee.vadds.s32 q4, q4, q4
    ee.vadds.s32 q0, q7, q4
    ee.vsubs.s32 q4, q7, q4
    ee.vadds.s32 q7, q6, q1
    ee.vadds.s32 q7, q7, q1
    ee.vadds.s32 q5, q5, q5
    ee.vadds.s32 q1, q7, q5
    ee.vsubs.s32 q5, q7, q5
    ee.vst.128.xp q0, a10, a3
    ee.vst.128.xp q1, a10, a3
    ee.vst.128.xp q5, a10, a3
    ee.vst.128.ip q4, a10, 0
    addi.n  a15, a15, -1
    bnez    a15, .Lf5
    retw.n
END lc3_s3_fft5

/* void lc3_s3_fft_bf3(int32_t *x, const uint16_t *loc, const int32_t *tw, int n3, int n): for each of the n3 twiddle
 * pairs, n butterflies of radix 3 (n a multiple of 4), inputs n apart.
 * With u = x T / 2: s = 2 (u1 + u2), so that (s + 1) >> 1 of the C code is u1 + u2 */
FUNC lc3_s3_fft_bf3
    entry   a1, 48
    s32i.n  a2, a1, 0
    s32i.n  a5, a1, 4
    slli    a6, a6, 3               /* a6: stride */
    movi    a15, 1859775393         /* sin 60 */
.Lf3j:
    l16ui   a7, a3, 0
    l32i.n  a5, a1, 0
    addi.n  a3, a3, 2
    add.n   a7, a7, a5              /* a7, a8, a9: x0, x1, x2 */
    s32i.n  a3, a1, 8
    s32i.n  a4, a1, 12
    add.n   a8, a7, a6
    add.n   a9, a8, a6
    srli    a10, a6, 5
    l32i.n  a2, a4, 0
    l32i.n  a3, a4, 4
    l32i.n  a5, a4, 12
    l32i.n  a4, a4, 8
.Lf3:
    .irp l, 0, 1, 2, 3
    CMULC   sub, a8, \l, a2, a3, a3, q0, q1, a11, a12, a13, a14
    .endr
    .irp l, 0, 1, 2, 3
    CMULC   sub, a9, \l, a4, a5, a5, q2, q3, a11, a12, a13, a14
    .endr
    ee.vld.128.ip q6, a7, 0
    ee.vadds.s32 q7, q0, q2
    ee.vsubs.s32 q0, q0, q2         /* (t1 - t2) / 2, re */
    ee.vsubs.s32 q2, q6, q7         /* x0 - s / 2, re */
    ee.vadds.s32 q6, q6, q7
    ee.vadds.s32 q6, q6, q7
    ee.vst.128.ip q6, a7, 16
    ee.vld.128.ip q6, a7, 0
    ee.vadds.s32 q7, q1, q3
    ee.vsubs.s32 q1, q1, q3         /* im */
    ee.vsubs.s32 q3, q6, q7
    ee.vadds.s32 q6, q6, q7
    ee.vadds.s32 q6, q6, q7
    ee.vst.128.ip q6, a7, 16
    ee.vadds.s32 q0, q0, q0
    ee.vadds.s32 q1, q1, q1
    .irp q, q0, q1
    ee.movi.32.a \q, a11, 0
    ee.movi.32.a \q, a12, 1
    ee.movi.32.a \q, a13, 2
    ee.movi.32.a \q, a14, 3
    mulsh   a11, a11, a15
    mulsh   a12, a12, a15
    mulsh   a13, a13, a15
    mulsh   a14, a14, a15
    ee.movi.32.q \q, a11, 0
    ee.movi.32.q \q, a12, 1
    ee.movi.32.q \q, a13, 2
    ee.movi.32.q \q, a14, 3
    .endr
    ee.vadds.s32 q0, q0, q0
    ee.vadds.s32 q1, q1, q1
    ee.vadds.s32 q4, q2, q1
    ee.vsubs.s32 q5, q3, q0
    ee.vsubs.s32 q6, q2, q1
    ee.vadds.s32 q7, q3, q0
    ee.vst.128.ip q4, a8, 16
    ee.vst.128.ip q5, a8, 16
    ee.vst.128.ip q6, a9, 16
    ee.vst.128.ip q7, a9, 16
    addi.n  a10, a10, -1
    bnez    a10, .Lf3
    l32i.n  a5, a1, 4
    l32i.n  a3, a1, 8
    l32i.n  a4, a1, 12
    addi.n  a5, a5, -1
    s32i.n  a5, a1, 4
    addi    a4, a4, 16
    bnez    a5, .Lf3j
    retw.n
END lc3_s3_fft_bf3

/* void lc3_s3_fft_bf4(int32_t *x, const uint16_t *loc, const int32_t *tw, int step, int a, int m): for each of the a
 * twiddle triples (step bytes apart), 4 butterflies of radix 4, inputs A, C, B, D m apart */
FUNC lc3_s3_fft_bf4
    entry   a1, 32
    s32i.n  a2, a1, 0
    slli    a7, a7, 3               /* a7: stride */
.Lf4:
    l16ui   a8, a3, 0
    l32i.n  a2, a1, 0
    addi.n  a3, a3, 2
    add.n   a8, a8, a2              /* a8: A */
    add.n   a2, a8, a7
    l32i.n  a9, a4, 0
    l32i.n  a10, a4, 4
    nop
    neg     a11, a10
    .irp l, 0, 1, 2, 3              /* q0, q1: C t / 2 */
    CMULC   add.n, a2, \l, a9, a10, a11, q0, q1, a12, a13, a14, a15
    .endr
    l32i.n  a10, a4, 12
    l32i.n  a9, a4, 8
    add.n   a2, a2, a7
    neg     a11, a10
    .irp l, 0, 1, 2, 3              /* q2, q3: B t^2 / 2 */
    CMULC   add.n, a2, \l, a9, a10, a11, q2, q3, a12, a13, a14, a15
    .endr
    l32i.n  a10, a4, 20
    l32i.n  a9, a4, 16
    add.n   a2, a2, a7
    neg     a11, a10
    .irp l, 0, 1, 2, 3              /* q4, q5: D t^3 / 2 */
    CMULC   add.n, a2, \l, a9, a10, a11, q4, q5, a12, a13, a14, a15
    .endr
    ee.vld.128.ip q6, a8, 0
    ee.vadds.s32 q7, q0, q4         /* C + D */
    ee.vsubs.s32 q0, q0, q4         /* C - D */
    ee.vadds.s32 q4, q1, q5
    ee.vsubs.s32 q1, q1, q5
    ee.vadds.s32 q7, q7, q7
    ee.vadds.s32 q0, q0, q0
    ee.vadds.s32 q4, q4, q4
    ee.vadds.s32 q1, q1, q1
    add.n   a12, a8, a7
    add.n   a13, a12, a7
    ee.vadds.s32 q2, q2, q2
    ee.vadds.s32 q5, q6, q2         /* A + B, re */
    ee.vsubs.s32 q6, q6, q2         /* A - B */
    ee.vadds.s32 q2, q5, q7
    ee.vst.128.ip q2, a8, 16
    ee.vsubs.s32 q5, q5, q7
    ee.vadds.s32 q7, q6, q1
    ee.vsubs.s32 q6, q6, q1
    ee.vst.128.ip q7, a12, 16
    ee.vst.128.ip q5, a13, 16
    ee.vst.128.ip q6, a2, 16
    ee.vld.128.ip q6, a8, 0
    ee.vadds.s32 q3, q3, q3
    ee.vadds.s32 q5, q6, q3         /* im */
    ee.vsubs.s32 q6, q6, q3
    ee.vadds.s32 q2, q5, q4
    ee.vsubs.s32 q5, q5, q4
    ee.vsubs.s32 q7, q6, q0
    ee.vadds.s32 q6, q6, q0
    ee.vst.128.ip q2, a8, 16
    ee.vst.128.ip q7, a12, 16
    ee.vst.128.ip q5, a13, 16
    ee.vst.128.ip q6, a2, 16
    add.n   a4, a4, a5
    addi.n  a6, a6, -1
    bnez    a6, .Lf4
    retw.n
END lc3_s3_fft_bf4

/* A radix-4 butterfly in the AR registers, inputs at \p + the offsets, twiddles at \tw.
 * z0 = (r7, r8), z1 = (r2, r1), z2 = (r6, r5), z3 = (r0, r4) */
    .macro BF4S p, oa, oc, ob, od, tw, r0, r1, r2, r3, r4, r5, r6, r7, r8
    CMULM   \p, \oc, \tw, 0, \r0, \r1, \r2, \r3, \r4        /* C: r4, r2 */
    CMULM   \p, \od, \tw, 16, \r0, \r1, \r5, \r3, \r6       /* D: r6, r5 */
    add.n   \r7, \r4, \r6           /* C + D: r7, r8 */
    sub     \r4, \r4, \r6           /* C - D: r4, r2 */
    add.n   \r8, \r2, \r5
    sub     \r2, \r2, \r5
    CMULM   \p, \ob, \tw, 8, \r0, \r1, \r5, \r3, \r6        /* B: r6, r5 */
    l32i.n  \r0, \p, \oa
    l32i.n  \r1, \p, \oa + 16
    addx2   \r6, \r6, \r0           /* A + B: r6, r5 */
    addx2   \r5, \r5, \r1
    subx2   \r0, \r0, \r6           /* A - B: r0, r1 */
    subx2   \r1, \r1, \r5
    addx2   \r7, \r7, \r6           /* z0: r7, r8 */
    addx2   \r8, \r8, \r5
    subx2   \r6, \r6, \r7           /* z2: r6, r5 */
    subx2   \r5, \r5, \r8
    addx2   \r2, \r2, \r0           /* z1: r2, r1 */
    addx2   \r4, \r4, \r1           /* z3: r0, r4 */
    subx2   \r0, \r0, \r2
    subx2   \r1, \r1, \r4
    .endm

/* void lc3_s3_fft_bf4_last(const int32_t *x, const uint16_t *loc, const int32_t *tw, int a, int32_t *y): the last
 * stage, a butterflies of radix 4 on adjacent inputs; y in natural order (complex, any alignment) */
FUNC lc3_s3_fft_bf4_last
    entry   a1, 32
    s32i.n  a0, a1, 0
    slli    a7, a5, 3
    loopnez a5, .Lf4l
    l16ui   a5, a3, 0
    addi.n  a3, a3, 2
    add.n   a5, a5, a2
    BF4S    a5, 0, 4, 8, 12, a4, a8, a9, a10, a11, a12, a13, a14, a15, a0
    s32i.n  a15, a6, 0
    add.n   a5, a6, a7
    s32i.n  a0, a6, 4
    s32i.n  a10, a5, 0
    s32i.n  a9, a5, 4
    add.n   a5, a5, a7
    s32i.n  a14, a5, 0
    s32i.n  a13, a5, 4
    add.n   a5, a5, a7
    s32i.n  a8, a5, 0
    s32i.n  a12, a5, 4
    addi    a4, a4, 24
    addi.n  a6, a6, 8
.Lf4l:
    l32i.n  a0, a1, 0
    retw.n
END lc3_s3_fft_bf4_last

/* void lc3_s3_fft_bf4_2(int32_t *x, const uint16_t *loc, const int32_t *tw, int step, int a): for each of the a
 * twiddle triples (step bytes apart), 2 butterflies of radix 4 in place, inputs A, C, B, D 2 apart */
FUNC lc3_s3_fft_bf4_2
    entry   a1, 32
    s32i.n  a0, a1, 0
.Lf42:
    l16ui   a7, a3, 0
    addi.n  a3, a3, 2
    add.n   a7, a7, a2
    .irp o, 0, 4
    BF4S    a7, \o, 8+\o, 32+\o, 40+\o, a4, a8, a9, a10, a11, a12, a13, a14, a15, a0
    s32i.n  a15, a7, \o
    s32i.n  a0, a7, 16+\o
    s32i.n  a10, a7, 8+\o
    s32i.n  a9, a7, 24+\o
    s32i.n  a14, a7, 32+\o
    s32i.n  a13, a7, 48+\o
    s32i.n  a8, a7, 40+\o
    s32i.n  a12, a7, 56+\o
    .endr
    add.n   a4, a4, a5
    addi.n  a6, a6, -1
    bnez    a6, .Lf42
    l32i.n  a0, a1, 0
    retw.n
END lc3_s3_fft_bf4_2

/* void lc3_s3_fft_bf2_last(const int32_t *x, const uint16_t *loc, const int32_t *tw, int a, int32_t *y): as
 * lc3_s3_fft_bf4_last, with radix 2 */
FUNC lc3_s3_fft_bf2_last
    entry   a1, 32
    addx8   a7, a5, a6
    loopnez a5, .Lf2l
    l16ui   a8, a3, 0
    addi.n  a3, a3, 2
    add.n   a8, a8, a2
    CMULM   a8, 4, a4, 0, a9, a10, a11, a12, a13
    l32i.n  a9, a8, 0
    l32i.n  a10, a8, 16
    addx2   a13, a13, a9
    addx2   a11, a11, a10
    subx2   a9, a9, a13
    subx2   a10, a10, a11
    s32i.n  a13, a6, 0
    s32i.n  a11, a6, 4
    s32i.n  a9, a7, 0
    s32i.n  a10, a7, 4
    addi.n  a4, a4, 8
    addi.n  a6, a6, 8
    addi.n  a7, a7, 8
.Lf2l:
    retw.n
END lc3_s3_fft_bf2_last

/* void lc3_s3_mdct_pre_fft(int32_t *x, const int32_t *rot, int n, int sh): the pre-rotation of mdct_pre_fft() in
 * place, 8 points per round, n / 8 rounds. x[0..n-1] is the window output, x[n..2n-1] too but with the order of the
 * words within each 16 bytes reversed */
    .macro PRE lo, up, l, w, o0, o1, qt, qa, m
    l32i.n  a8, \w, \o0
    l32i.n  a9, \w, \o1
    ee.movi.32.a \lo, a10, \l
    ee.movi.32.a \up, a11, \l
    mulsh   a12, a10, a8
    mulsh   a13, a11, a9
    mulsh   a10, a10, a9
    neg     a11, a11
    mulsh   a11, a11, a8
    add.n   a12, a12, a13
    ee.movi.32.q \qt, a12, \m
    add.n   a10, a10, a11
    ee.movi.32.q \qa, a10, \m
    .endm

FUNC lc3_s3_mdct_pre_fft
    entry   a1, 32
    addx8   a7, a4, a2
    addi    a7, a7, -16             /* a7: x, downwards */
    addx8   a6, a4, a3              /* a6: rot, downwards */
    srli    a4, a4, 3
.Lpre:
    wsr.sar a5
    ee.vld.128.ip q0, a2, 16
    ee.vld.128.ip q1, a2, -16
    ee.vld.128.ip q2, a7, -16
    ee.vld.128.ip q3, a7, 0
    ee.vsl.32 q0, q0
    ee.vsl.32 q1, q1
    ee.vsl.32 q2, q2
    ee.vsl.32 q3, q3
    addi    a6, a6, -32
    PRE     q0, q2, 0, a3, 0, 4, q5, q4, 0
    PRE     q0, q2, 2, a3, 8, 12, q5, q4, 1
    PRE     q1, q3, 0, a3, 16, 20, q5, q4, 2
    PRE     q1, q3, 2, a3, 24, 28, q5, q4, 3
    PRE     q0, q2, 1, a6, 28, 24, q7, q6, 3
    PRE     q0, q2, 3, a6, 20, 16, q7, q6, 2
    PRE     q1, q3, 1, a6, 12, 8, q7, q6, 1
    PRE     q1, q3, 3, a6, 4, 0, q7, q6, 0
    ee.zero.q q0
    ee.vsubs.s32 q7, q0, q7
    ee.vst.128.ip q4, a2, 16
    ee.vst.128.ip q5, a2, 16
    ee.vst.128.ip q6, a7, 16
    ee.vst.128.ip q7, a7, -32
    addi    a3, a3, 32
    addi.n  a4, a4, -1
    bnez    a4, .Lpre
    retw.n
END lc3_s3_mdct_pre_fft

/* void lc3_s3_mdct_post_fft(int32_t *y, const int32_t *rot, int n, int sh): mdct_post_fft_q4() in place */
FUNC lc3_s3_mdct_post_fft
    entry   a1, 32
    movi.n  a6, 1                   /* a6: rounding, 1 << sh >> 1 */
    ssl     a5
    sll     a6, a6
    srli    a6, a6, 1
    ssr     a5
    srli    a7, a4, 1
    addx8   a2, a7, a2              /* a2, a4: y upwards, downwards */
    addx8   a3, a7, a3              /* a3, a5: rot */
    addi    a4, a2, -16
    addi    a5, a3, -16
    srli    a7, a7, 1
    .macro POST y, w, o, a, b, wr, wi, t
    l32i.n  \a, \y, \o
    l32i.n  \b, \y, \o + 4
    l32i.n  \wr, \w, \o
    l32i.n  \wi, \w, \o + 4
    mulsh   \t, \a, \wr
    mulsh   \a, \a, \wi
    mulsh   \wi, \b, \wi
    mulsh   \b, \b, \wr
    add.n   \t, \t, \wi
    sub     \a, \a, \b
    add.n   \t, \t, a6
    add.n   \a, \a, a6
    sra     \t, \t
    sra     \a, \a
    .endm
    loopnez a7, .Lpost
    POST    a2, a3, 0, a8, a9, a10, a11, a12
    POST    a4, a5, 8, a13, a9, a10, a11, a14
    s32i.n  a12, a2, 0
    s32i.n  a13, a2, 4
    s32i.n  a14, a4, 8
    s32i.n  a8, a4, 12
    POST    a2, a3, 8, a8, a9, a10, a11, a12
    POST    a4, a5, 0, a13, a9, a10, a11, a14
    s32i.n  a12, a2, 8
    s32i.n  a13, a2, 12
    s32i.n  a14, a4, 0
    s32i.n  a8, a4, 4
    addi    a2, a2, 16
    addi    a3, a3, 16
    addi    a4, a4, -16
    addi    a5, a5, -16
.Lpost:
    retw.n
END lc3_s3_mdct_post_fft

/* void lc3_s3_imdct_pre_fft(const int32_t *x, const int32_t *rot, int n, int32_t *y): imdct_pre_fft(), y in blocks */
FUNC lc3_s3_imdct_pre_fft
    entry   a1, 32
    addx8   a6, a4, a2
    addi    a6, a6, -32             /* a6: x, downwards */
    srli    a4, a4, 2
    ee.zero.q q2
    loopnez a4, .Lipre
    .irp l, 0, 1, 2, 3
    l32i.n  a8, a2, 8*\l
    l32i.n  a9, a6, 28 - 8*\l
    l32i.n  a10, a3, 8*\l
    l32i.n  a11, a3, 8*\l + 4
    mulsh   a12, a8, a10
    mulsh   a8, a8, a11
    mulsh   a11, a9, a11
    neg     a9, a9
    mulsh   a9, a9, a10
    add.n   a12, a12, a11
    ee.movi.32.q q0, a12, \l
    add.n   a8, a8, a9
    ee.movi.32.q q1, a8, \l
    .endr
    ee.vadds.s32 q0, q0, q0
    ee.vsubs.s32 q0, q2, q0
    ee.vadds.s32 q1, q1, q1
    ee.vst.128.ip q0, a5, 16
    ee.vst.128.ip q1, a5, 16
    addi    a2, a2, 32
    addi    a6, a6, -32
    addi    a3, a3, 32
.Lipre:
    retw.n
END lc3_s3_imdct_pre_fft

/* void lc3_s3_imdct_post_fft(const int32_t *x, const int32_t *rot, int n, int32_t *y): imdct_post_fft() */
FUNC lc3_s3_imdct_post_fft
    entry   a1, 32
    addx8   a6, a4, a5
    addi    a6, a6, -32             /* a6: y, downwards */
    srli    a4, a4, 2
    loopnez a4, .Lipost
    .irp l, 0, 1, 2, 3
    l32i.n  a8, a2, 8*\l
    l32i.n  a9, a2, 8*\l + 4
    l32i.n  a10, a3, 8*\l
    l32i.n  a11, a3, 8*\l + 4
    mulsh   a12, a8, a10
    mulsh   a8, a8, a11
    mulsh   a11, a9, a11
    neg     a9, a9
    mulsh   a9, a9, a10
    add.n   a12, a12, a11
    add.n   a12, a12, a12
    add.n   a8, a8, a9
    s32i.n  a12, a6, 28 - 8*\l
    add.n   a8, a8, a8
    s32i.n  a8, a5, 8*\l
    .endr
    addi    a2, a2, 32
    addi    a3, a3, 32
    addi    a5, a5, 32
    addi    a6, a6, -32
.Lipost:
    retw.n
END lc3_s3_imdct_post_fft

/* void lc3_s3_mdct_win2(const int16_t *a, const int16_t *b, const int16_t *w, int32_t *y, int inc, int n8, int32_t *mm):
 * y = (a w0 - b w1) >> 8, 8 values per round; w holds 8 values of w0 and 8 of w1 in turn. b, w, y and mm are aligned to
 * 16, y advances by inc bytes per 4 values. mm: 4 running maxima and 4 minima of y */
FUNC lc3_s3_mdct_win2
    entry   a1, 32
    l32i.n  a8, a1, 32
    ee.vld.128.ip q6, a8, 16
    ee.vld.128.ip q7, a8, -16
    ee.ld.128.usar.ip q0, a2, 16
    loopnez a7, .Lwin2
    ee.ld.128.usar.ip q2, a2, 16
    ee.vld.128.ip q3, a4, 16
    ssai    0
    ee.src.q.qup q1, q0, q2
    ee.vmul.s16.ld.incp q5, a4, q4, q1, q3
    ssai    16
    ee.vmul.s16.ld.incp q3, a3, q2, q1, q3
    nop
    ee.vzip.16 q4, q2               /* q4, q2: a w0 */
    ee.vmul.s16 q1, q3, q5
    ssai    0
    ee.vmul.s16 q3, q3, q5
    ssai    8
    ee.vzip.16 q3, q1               /* q3, q1: b w1 */
    ee.vsubs.s32 q4, q4, q3
    ee.vsubs.s32 q2, q2, q1
    ee.vsr.32 q4, q4
    ee.vsr.32 q2, q2
    ee.vmax.s32 q6, q6, q4
    ee.vmin.s32 q7, q7, q4
    ee.vst.128.xp q4, a5, a6
    ee.vmax.s32 q6, q6, q2
    ee.vmin.s32 q7, q7, q2
    ee.vst.128.xp q2, a5, a6
.Lwin2:
    ee.vst.128.ip q6, a8, 16
    ee.vst.128.ip q7, a8, 0
    retw.n
END lc3_s3_mdct_win2

/* The same without b: y = (a w) >> 8, w holds only w0 */
FUNC lc3_s3_mdct_win1
    entry   a1, 32
    ee.vld.128.ip q6, a7, 16
    ee.vld.128.ip q7, a7, -16
    ee.ld.128.usar.ip q0, a2, 16
    loopnez a6, .Lwin1
    ee.ld.128.usar.ip q2, a2, 16
    ee.vld.128.ip q3, a3, 16
    ssai    0
    ee.src.q.qup q1, q0, q2
    ee.vmul.s16 q4, q1, q3
    ssai    16
    ee.vmul.s16 q2, q1, q3
    ssai    8
    ee.vzip.16 q4, q2
    ee.vsr.32 q4, q4
    ee.vsr.32 q2, q2
    ee.vmax.s32 q6, q6, q4
    ee.vmin.s32 q7, q7, q4
    ee.vst.128.xp q4, a4, a5
    ee.vmax.s32 q6, q6, q2
    ee.vmin.s32 q7, q7, q2
    ee.vst.128.xp q2, a4, a5
.Lwin1:
    ee.vst.128.ip q6, a7, 16
    ee.vst.128.ip q7, a7, 0
    retw.n
END lc3_s3_mdct_win1

/* void lc3_s3_copy2(const int16_t *x, int16_t *y, int n8): y[i] = x[2 i], 8 n8 values, y aligned to 8 */
FUNC lc3_s3_copy2
    entry   a1, 32
    ee.ld.128.usar.ip q0, a2, 16
    loopnez a4, .Lcopy2
    ee.vld.128.ip q1, a2, 16
    ee.vld.128.ip q2, a2, 16
    ee.src.q q0, q0, q1
    ee.src.q q1, q1, q2
    ee.vunzip.16 q0, q1
    ee.vst.l.64.ip q0, a3, 8
    ee.vst.h.64.ip q0, a3, 8
    ee.orq  q0, q2, q2
.Lcopy2:
    retw.n
END lc3_s3_copy2

/* void lc3_s3_reverse(const int16_t *x, int stride, int16_t *y, int n8): y[i] = x[(8 n8 - 1 - i) stride], 8 n8 values
 * for a stride of 1 or 2, y aligned to 16 */
FUNC lc3_s3_reverse
    entry   a1, 32
    slli    a6, a5, 4
    beqi    a3, 2, 1f
    add.n   a2, a2, a6              /* x + 8 n8, downwards */
    ee.ld.128.usar.ip q3, a2, -16
    loopnez a5, .Lrev1
    ee.vld.128.ip q2, a2, -16
    nop
    ee.src.q q0, q2, q3
    ee.vzip.16 q0, q1               /* the values in the even lanes, as with a stride of 2 */
    ee.vzip.16 q1, q0
    ee.vzip.16 q0, q1
    ee.vzip.16 q1, q0
    ee.vst.128.ip q1, a4, 16
    ee.orq  q3, q2, q2
.Lrev1:
    retw.n
1:  addx2   a2, a6, a2
    ee.ld.128.usar.ip q3, a2, -16
    loopnez a5, .Lrev2
    ee.vld.128.ip q2, a2, -16
    ee.vld.128.ip q4, a2, -16
    ee.src.q q1, q2, q3
    ee.src.q q0, q4, q2
    ee.vzip.16 q1, q0
    ee.vzip.16 q0, q1
    ee.vzip.16 q1, q0
    ee.vst.128.ip q1, a4, 16
    ee.orq  q3, q4, q4
.Lrev2:
    retw.n
END lc3_s3_reverse

/* void lc3_s3_imdct_window(const int32_t *x, const int32_t *win, int s, int32_t *d, int32_t *y, int n, int nd):
 * imdct_window() for a right shift s > 0, 2 n samples */
FUNC lc3_s3_imdct_window
    entry   a1, 48
    addi.n  a8, a4, -1
    movi.n  a9, 1
    ssl     a8
    sll     a15, a9                 /* a15: rounding */
    ssr     a4
    l32i.n  a10, a1, 48             /* nd */
    s32i.n  a3, a1, 0               /* w2 */
    s32i.n  a5, a1, 4               /* y3 */
    slli    a4, a7, 1
    sub     a14, a4, a10
    srli    a14, a14, 1
    s32i.n  a14, a1, 8              /* pairs of the second and of the third loop: (2 n - nd) / 2 */
    sub     a9, a10, a7             /* nd - n */
    srli    a14, a9, 1
    s32i.n  a14, a1, 12             /* pairs of the first and of the last loop */
    addx2   a8, a7, a7              /* 3 n */
    addx4   a3, a8, a3              /* a3: w1, upwards */
    mov.n   a4, a3                  /* a4: w0, downwards */
    addx4   a7, a10, a5             /* y2 */
    s32i    a7, a1, 16
    addx4   a5, a9, a5              /* a5: d, downwards */
    mov.n   a7, a5                  /* a7: d, upwards */
    addx4   a6, a9, a6              /* a6: y, downwards */
    mov.n   a8, a6                  /* a8: y, upwards */
    loopnez a14, .Liw1
    addi.n  a4, a4, -8
    addi.n  a5, a5, -8
    addi.n  a6, a6, -8
    .irp o, 0, 4
    l32i.n  a9, a2, \o
    l32i.n  a10, a3, \o
    l32i.n  a11, a4, 4 - \o
    l32i.n  a12, a5, 4 - \o
    mulsh   a10, a9, a10
    mulsh   a11, a9, a11
    l32i.n  a13, a7, \o
    add.n   a10, a10, a15
    add.n   a11, a11, a15
    sra     a10, a10
    sra     a11, a11
    sub     a12, a12, a10
    add.n   a13, a13, a11
    s32i.n  a12, a6, 4 - \o
    s32i.n  a13, a8, \o
    .endr
    addi.n  a2, a2, 8
    addi.n  a3, a3, 8
    addi.n  a7, a7, 8
    addi.n  a8, a8, 8
.Liw1:
    l32i.n  a14, a1, 8
    loopnez a14, .Liw2
    addi.n  a4, a4, -8
    l32i.n  a9, a2, 0
    l32i.n  a10, a4, 4
    l32i.n  a11, a2, 4
    l32i.n  a12, a4, 0
    mulsh   a9, a9, a10
    l32i.n  a10, a7, 0
    mulsh   a11, a11, a12
    l32i.n  a12, a7, 4
    add.n   a9, a9, a15
    sra     a9, a9
    add.n   a11, a11, a15
    sra     a11, a11
    add.n   a9, a9, a10
    add.n   a11, a11, a12
    s32i.n  a9, a8, 0
    s32i.n  a11, a8, 4
    addi.n  a2, a2, 8
    addi.n  a7, a7, 8
    addi.n  a8, a8, 8
.Liw2:
    l32i.n  a3, a1, 0               /* a3: w2, upwards */
    l32i    a6, a1, 16              /* a6: d, downwards */
    movi.n  a7, 2
.Liw3:
    loopnez a14, .Liw4
    addi.n  a4, a4, -8
    addi.n  a6, a6, -8
    l32i.n  a9, a2, 0
    l32i.n  a10, a4, 4
    l32i.n  a11, a3, 0
    l32i.n  a12, a2, 4
    mulsh   a10, a9, a10
    mulsh   a11, a9, a11
    l32i.n  a9, a4, 0
    l32i.n  a13, a3, 4
    add.n   a10, a10, a15
    mulsh   a9, a12, a9
    mulsh   a13, a12, a13
    sra     a10, a10
    add.n   a11, a11, a15
    sra     a11, a11
    add.n   a9, a9, a15
    sra     a9, a9
    add.n   a13, a13, a15
    sra     a13, a13
    s32i.n  a10, a8, 0
    s32i.n  a11, a6, 4
    s32i.n  a9, a8, 4
    s32i.n  a13, a6, 0
    addi.n  a2, a2, 8
    addi.n  a3, a3, 8
    addi.n  a8, a8, 8
.Liw4:
    l32i.n  a8, a1, 4               /* then into the start of d */
    l32i.n  a14, a1, 12
    addi.n  a7, a7, -1
    bnez    a7, .Liw3
    retw.n
END lc3_s3_imdct_window
