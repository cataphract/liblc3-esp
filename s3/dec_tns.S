/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* TNS synthesis filter, for the fast decoder on the ESP32-S3.
 *
 * void lc3_s3_tns_filter(int32_t *x, int n, int32_t *s, const int32_t *rc, int m)
 *
 * The lattice of lc3_tns_synthesize_fx() (tns.c) of order m, 1 to 8, over n > 0 coefficients. s[-1] is read, not used.
 * The stages are unrolled, from the last; the loop enters them at stage m - 2. */

#define X    a2
#define N    a3
#define ST   a4
#define RC   a5
#define M    a6
#define XI   a7
#define S    a8
#define R    a9
#define P    a10
#define SM   a11    /* &s[m-2] */
#define RM   a12    /* rc[m-1] */
#define RM2  a13    /* rc[m-2] */
#define T    a14    /* address of stage m-2 */

    .section .text.lc3_s3_tns_filter, "ax", @progbits
    .literal_position
    .align  4
.Lstages:
    .word   .Lend, .Ls0, .Ls1, .Ls2, .Ls3, .Ls4, .Ls5, .Ls6

.macro  stage k
.Ls\k:
    mulsh   P, S, R
    add     P, P, P
    sub     XI, XI, P
    mulsh   P, XI, R
    .if \k
    l32i    R, RC, 4*\k-4
    .endif
    addx2   P, P, S
    .if \k
    l32i    S, ST, 4*\k-4
    .endif
    s32i    P, ST, 4*\k+4
.endm

    .global lc3_s3_tns_filter
    .type   lc3_s3_tns_filter, @function
    .align  4
lc3_s3_tns_filter:
    entry   sp, 32
    addi    M, M, -1
    movi    T, .Lstages
    addx4   T, M, T
    l32i    T, T, 0
    addx4   SM, M, ST
    addi    SM, SM, -4
    addx4   P, M, RC
    l32i    RM, P, 0
    movi    RM2, 0
    beqz    M, .Lfirst
    addi    P, P, -4
    l32i    RM2, P, 0
.Lfirst:
    loop    N, .Lloop_end
    l32i    P, SM, 4
    l32i    XI, X, 0
    mulsh   P, P, RM
    l32i    S, SM, 0
    mov     R, RM2
    add     P, P, P
    sub     XI, XI, P
    jx      T
    stage   6
    stage   5
    stage   4
    stage   3
    stage   2
    stage   1
    stage   0
.Lend:
    s32i    XI, X, 0
    s32i    XI, ST, 0
    addi    X, X, 4
.Lloop_end:
    retw
    .size   lc3_s3_tns_filter, . - lc3_s3_tns_filter
