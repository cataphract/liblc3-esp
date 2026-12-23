/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Kernels of the LTPF synthesis filter, for the fast decoder on the ESP32-S3.
 *
 * void lc3_s3_ltpf_kernel{,_6}(const int32_t *y, const int32_t *x, const int32_t *c, int32_t *out, int n4, int loops)
 *
 * For the outputs j = 0 to 4 n4 - 1 of a filter of width w (6, or 4 (loops + 1)):
 *   out[j] += sum_{t < w} mulh(y[j+t], c[t]) - sum_{t < w-1} mulh(x[j+t], c[w+1+t])
 * Four outputs are computed at a time: each sample is loaded once and multiplied by the four coefficients it meets,
 * kept in K0 to K3 (c[t] in K(t mod 4)). */

#define P    a2     /* samples */
#define CP   a3     /* coefficients */
#define S    a4
#define P0   a5
#define P1   a6
#define K0   a7
#define K1   a8
#define K2   a9
#define K3   a10
#define U0   a11    /* outputs, negated */
#define U1   a12
#define U2   a13
#define U3   a14
#define T    a15

#define SP_Y     0
#define SP_X     4
#define SP_C     8
#define SP_OUT   12
#define SP_N     16
#define SP_LOOPS 20
#define FRAME    64

/* samples 0 to 2, op1 for the first product of an output, op for the others */
.macro  head op, first
    l32i    S, P, 0
    l32i    K0, CP, 0
    l32i    T, P, 4
    l32i    K1, CP, 4
    mulsh   P0, S, K0
    mulsh   P1, T, K1
    .if \first
    neg     U0, P0
    .else
    \op     U0, U0, P0
    .endif
    mulsh   P0, T, K0
    \op     U0, U0, P1
    l32i    S, P, 8
    l32i    K2, CP, 8
    .if \first
    neg     U1, P0
    movi    U3, 0
    .else
    \op     U1, U1, P0
    .endif
    mulsh   P0, S, K2
    mulsh   P1, S, K1
    \op     U0, U0, P0
    mulsh   P0, S, K0
    \op     U1, U1, P1
    .if \first
    neg     U2, P0
    .else
    \op     U2, U2, P0
    .endif
.endm

/* a sample used by the four outputs; kn is loaded, k1 to k3 are the coefficients before it */
.macro  full op, off, kn, k1, k2, k3
    l32i    S, P, \off
    l32i    \kn, CP, \off
    mulsh   P0, S, \k1
    mulsh   P1, S, \kn
    \op     U1, U1, P0
    mulsh   P0, S, \k2
    \op     U0, U0, P1
    mulsh   P1, S, \k3
    \op     U2, U2, P0
    \op     U3, U3, P1
.endm

/* the last three samples; k1, k2, k3: the last coefficients, from the end */
.macro  tail op, off, k1, k2, k3
    l32i    S, P, \off
    l32i    T, P, \off+4
    mulsh   P0, S, \k1
    mulsh   P1, S, \k2
    \op     U1, U1, P0
    mulsh   P0, S, \k3
    \op     U2, U2, P1
    l32i    S, P, \off+8
    \op     U3, U3, P0
    mulsh   P0, T, \k1
    mulsh   P1, T, \k2
    \op     U2, U2, P0
    mulsh   P0, S, \k1
    \op     U3, U3, P1
    \op     U3, U3, P0
.endm

.macro  begin
    entry   sp, FRAME
    s32i    a4, sp, SP_C
    s32i    a5, sp, SP_OUT
    s32i    a6, sp, SP_N
    s32i    a7, sp, SP_LOOPS
    s32i    a3, sp, SP_X
    mov     CP, a4
.endm

/* store four outputs, go to the next ones */
.macro  finish loop
    l32i    T, sp, SP_OUT
    l32i    P, sp, SP_Y
    l32i    S, T, 0
    l32i    P0, T, 4
    l32i    P1, T, 8
    l32i    K0, T, 12
    sub     S, S, U0
    sub     P0, P0, U1
    sub     P1, P1, U2
    sub     K0, K0, U3
    s32i    S, T, 0
    s32i    P0, T, 4
    s32i    P1, T, 8
    s32i    K0, T, 12
    addi    T, T, 16
    s32i    T, sp, SP_OUT
    l32i    T, sp, SP_N
    l32i    CP, sp, SP_C
    addi    P, P, 16
    addi    T, T, -1
    s32i    T, sp, SP_N
    bnez    T, \loop
    retw
.endm

    .section .text.lc3_s3_ltpf_kernel, "ax", @progbits
    .global lc3_s3_ltpf_kernel
    .type   lc3_s3_ltpf_kernel, @function
    .align  4
lc3_s3_ltpf_kernel:
    begin
.Lnext:
    s32i    P, sp, SP_Y
    head    sub, 1
    l32i    T, sp, SP_LOOPS
    loopnez T, .Ly_end
    full    sub, 12, K3, K2, K1, K0
    full    sub, 16, K0, K3, K2, K1
    full    sub, 20, K1, K0, K3, K2
    full    sub, 24, K2, K1, K0, K3
    addi    P, P, 16
    addi    CP, CP, 16
.Ly_end:
    full    sub, 12, K3, K2, K1, K0
    tail    sub, 16, K3, K2, K1

    l32i    P, sp, SP_X
    addi    CP, CP, 20              /* c[w] is 0 and not used */
    addi    T, P, 16
    s32i    T, sp, SP_X
    head    add, 0
    l32i    T, sp, SP_LOOPS
    loopnez T, .Lx_end
    full    add, 12, K3, K2, K1, K0
    full    add, 16, K0, K3, K2, K1
    full    add, 20, K1, K0, K3, K2
    full    add, 24, K2, K1, K0, K3
    addi    P, P, 16
    addi    CP, CP, 16
.Lx_end:
    tail    add, 12, K2, K1, K0
    finish  .Lnext
    .size   lc3_s3_ltpf_kernel, . - lc3_s3_ltpf_kernel

    .section .text.lc3_s3_ltpf_kernel_6, "ax", @progbits
    .global lc3_s3_ltpf_kernel_6
    .type   lc3_s3_ltpf_kernel_6, @function
    .align  4
lc3_s3_ltpf_kernel_6:
    begin
.Lnext_6:
    s32i    P, sp, SP_Y
    head    sub, 1
    full    sub, 12, K3, K2, K1, K0
    full    sub, 16, K0, K3, K2, K1
    full    sub, 20, K1, K0, K3, K2
    tail    sub, 24, K1, K0, K3

    l32i    P, sp, SP_X
    addi    CP, CP, 28
    addi    T, P, 16
    s32i    T, sp, SP_X
    head    add, 0
    full    add, 12, K3, K2, K1, K0
    full    add, 16, K0, K3, K2, K1
    tail    add, 20, K0, K3, K2
    finish  .Lnext_6
    .size   lc3_s3_ltpf_kernel_6, . - lc3_s3_ltpf_kernel_6
