/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Loops over the bands of the gains and scaling before the inverse MDCT, for the fast decoder on the ESP32-S3.
 * Called by lc3_s3_shape() (dec.c), which defines struct s3_band. */

#define B_L   0
#define B_T   4
#define B_NP  8
#define B_N   12
#define B_NX  16
#define B_SIZE 20

/* ----------------------------------------------------------------------------
 * uint32_t lc3_s3_shape_peaks(struct s3_band *b, int nb, const int *lim, const int32_t *x, const int8_t *n,
 *                             const int32_t *m, int kt, int *tmax)
 * Peak and bound of the sum of the magnitudes of each band. Returns the OR of the magnitudes, *tmax is updated. */

#define BP   a2
#define NB   a3
#define LP   a4
#define XP   a5
#define NP   a6
#define MP   a7
#define XI   a8
#define V    a9
#define SUM  a10
#define XA   a11
#define NX   a12
#define TMAX a13
#define KT   a14
#define VOR  a15
#define FRAME 32

    .section .text.lc3_s3_shape_peaks, "ax", @progbits
    .global lc3_s3_shape_peaks
    .type   lc3_s3_shape_peaks, @function
    .align  4
lc3_s3_shape_peaks:
    entry   sp, FRAME
    l32i    KT, sp, FRAME
    l32i    TMAX, sp, FRAME+4
    l32i    TMAX, TMAX, 0
    movi    VOR, 0
    l32i    XI, XP, 0
    addi    XP, XP, 4
.Lband:
    l32i    NX, LP, 4
    l32i    XA, LP, 0
    addi    LP, LP, 4
    sub     NX, NX, XA
    s32i    NX, BP, B_NX
    mov     SUM, NX
    movi    V, 0
    loop    NX, .Lsum_end
    abs     XA, XI
    l32i    XI, XP, 0
    or      V, V, XA
    srli    XA, XA, 6
    addi    XP, XP, 4
    add     SUM, SUM, XA
.Lsum_end:
    l8ui    NX, NP, 0
    addi    NP, NP, 1
    nsau    XA, SUM
    sext    NX, NX, 7
    ssl     XA
    sll     SUM, SUM
    s32i    NX, BP, B_N
    beqz    V, .Lempty
    sub     XA, NX, XA
    or      VOR, VOR, V
    nsau    V, V
    sub     V, NX, V
    l32i    NX, MP, 0
    s32i    V, BP, B_NP
    add     XA, XA, KT
    muluh   SUM, SUM, NX
    clamps  XA, XA, 7
    addi    SUM, SUM, 1
    max     TMAX, TMAX, XA
    s32i    XA, BP, B_T
    s32i    SUM, BP, B_L
.Lband_next:
    addi    MP, MP, 4
    addi    BP, BP, B_SIZE
    addi    NB, NB, -1
    bnez    NB, .Lband
    l32i    XA, sp, FRAME+4
    s32i    TMAX, XA, 0
    mov     a2, VOR
    retw
.Lempty:
    movi    XA, -1024
    s32i    XA, BP, B_T
    s32i    XA, BP, B_NP
    j       .Lband_next
    .size   lc3_s3_shape_peaks, . - lc3_s3_shape_peaks

#undef NP
#undef XP
#undef MP
#undef KT

/* ----------------------------------------------------------------------------
 * void lc3_s3_shape_scale(const struct s3_band *b, int nb, const int32_t *x, const int32_t *m, int32_t *y,
 *                         int ks, int kr)
 * With s1 = ks - n and r1 = kr - np (s and r of dec.c plus -1 and 1), for each band:
 *   r1 >= 32         y = 0
 *   2 <= r1 < 32     y = floor(x m / 2^(s1+1) + 1/2)
 *   r1 < 2           y = mulh(x << (r1 + 30 - s1), m) << (1 - r1) */

#define XP   a4
#define MP   a5
#define Y    a6
#define KS   a7
#define KR   a8
#define X0   a9
#define H    a10
#define L    a11
#define N1   a12
#define S1   a13
#define R1   a14
#define M    a15

    .section .text.lc3_s3_shape_scale, "ax", @progbits
    .global lc3_s3_shape_scale
    .type   lc3_s3_shape_scale, @function
    .align  4
lc3_s3_shape_scale:
    entry   sp, FRAME
    l32i    KR, sp, FRAME
.Lsband:
    l32i    N1, BP, B_NX
    l32i    S1, BP, B_N
    l32i    R1, BP, B_NP
    l32i    M, MP, 0
    addi    BP, BP, B_SIZE
    addi    MP, MP, 4
    sub     R1, KR, R1
    sub     S1, KS, S1
    bgei    R1, 32, .Lzero
    l32i    X0, XP, 0
    blti    R1, 2, .Lleft
    bgei    S1, 32, .Lhigh
    ssr     S1
    loop    N1, .Lsnext             /* X0: read one ahead */
    mulsh   H, X0, M
    mull    L, X0, M
    l32i    X0, XP, 4
    addi    XP, XP, 4
    src     H, H, L
    addi    H, H, 1
    srai    H, H, 1
    s32i    H, Y, 0
    addi    Y, Y, 4
.Lsnext:
    addi    NB, NB, -1
    bnez    NB, .Lsband
    retw

.Lhigh:
    addi    S1, S1, -32
    ssl     S1
    movi    L, 1
    sll     L, L
    addi    S1, S1, 1
    ssr     S1
    loop    N1, .Lhigh_end
    mulsh   H, X0, M
    l32i    X0, XP, 4
    addi    XP, XP, 4
    add     H, H, L
    sra     H, H
    s32i    H, Y, 0
    addi    Y, Y, 4
.Lhigh_end:
    j       .Lsnext

.Lzero:
    movi    H, 0
    addx4   XP, N1, XP
    loop    N1, .Lzero_end
    s32i    H, Y, 0
    addi    Y, Y, 4
.Lzero_end:
    j       .Lsnext

.Lleft:
    addi    L, R1, 30
    sub     S1, L, S1
    movi    L, 1
    sub     R1, L, R1
    loop    N1, .Lleft_end
    l32i    X0, XP, 0
    ssl     S1
    sll     H, X0
    mulsh   H, H, M
    ssl     R1
    addi    XP, XP, 4
    sll     H, H
    s32i    H, Y, 0
    addi    Y, Y, 4
.Lleft_end:
    j       .Lsnext
    .size   lc3_s3_shape_scale, . - lc3_s3_shape_scale
