/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Macros of the assembly of this directory. Each function is in its own section, which linker*.lf.in places.
 *
 * The order of the instructions follows the latencies of the ESP32-S3: the result of a load, of a multiplication and of
 * a vector multiplication can be used by the second instruction after it without a stall; a taken branch costs 3 cycles. */
#ifndef LC3_XT_ASM_H
#define LC3_XT_ASM_H

    .macro  FUNC name
    .section .text.\name, "ax", @progbits
    .align  4
    .global \name
    .type   \name, @function
\name:
    .endm

    .macro  ENDFUNC name
    .size   \name, . - \name
    .endm

/* dst = the or of the four words of q; t0 to t3 are scratch */
    .macro  OR_LANES dst, q, t0, t1, t2, t3
    ee.movi.32.a \q, \t0, 0
    ee.movi.32.a \q, \t1, 1
    ee.movi.32.a \q, \t2, 2
    ee.movi.32.a \q, \t3, 3
    or      \t0, \t0, \t1
    or      \t2, \t2, \t3
    or      \dst, \t0, \t2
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

#endif
