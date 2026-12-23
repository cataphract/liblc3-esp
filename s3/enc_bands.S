/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* ESP32-S3 kernels of the fast encoder on the bands: energies, gains and the SNS analysis. See enc_bands.h.
 * Latencies as in enc_spec.S. */
#include "enc_spec_asm.h"

/* ---- uint32_t lc3_s3_energies(const int32_t *x, const int *lim, int nb, uint64_t *Eb, int32_t *ab, int blocks) */
    FUNC lc3_s3_energies
    entry   a1, 48
    s32i.n  a0, a1, 0
    ee.zero.q q7
    ee.zero.q q6
    mov.n   a8, a6
    ee.vld.128.ip q0, a2, 16
    nop.n
    loopgtz a7, 1f                  /* ab = |x|, and the OR of x ^ (x >> 31) */
    ee.vcmp.lt.s32 q2, q0, q7
    ee.xorq q1, q0, q2
    ee.vld.128.ip q0, a2, 16
    ee.orq  q6, q6, q1
    ee.vsubs.s32 q1, q1, q2
    ee.vst.128.ip q1, a8, 16
1:  ee.movi.32.a q6, a8, 0
    ee.movi.32.a q6, a9, 1
    ee.movi.32.a q6, a10, 2
    ee.movi.32.a q6, a11, 3
    or      a8, a8, a9
    or      a10, a10, a11
    or      a7, a8, a10
    mov.n   a2, a6
    l32i.n  a8, a3, 0
    movi.n  a0, 0
    movi.n  a6, 19

    /* a0 0, a2 ab, a3 lim, a4 bands left, a5 Eb, a6 19, a8 start of the band */
.Le_band:
    addi.n  a3, a3, 4
    l32i.n  a9, a3, 0
    movi.n  a11, 0
    sub     a10, a9, a8             /* n */
    mov.n   a8, a9
    beqi    a10, 1, .Le_one
    mov.n   a12, a2
    loop    a10, 1f
    l32i.n  a13, a12, 0
    addi.n  a12, a12, 4
    or      a11, a11, a13
1:  nsau    a13, a11
    l32i.n  a9, a2, 0
    minu    a13, a13, a6
    sub     a14, a6, a13            /* the shift that brings the largest below 2^13 */
    ssr     a14
    addi.n  a2, a2, 4
    srl     a9, a9
    addi.n  a15, a10, -1
    mul.aa.ll a9, a9
    loop    a15, 1f
    l32i.n  a9, a2, 0
    addi.n  a2, a2, 4
    srl     a9, a9
    mula.aa.ll a9, a9
1:  rsr.acclo a11
    add.n   a14, a14, a14
    srli    a13, a11, 24
    bnez    a13, .Le_big
    slli    a11, a11, 8
    quou    a11, a11, a10
.Le_shift:                          /* a11 << a14 in 64 bits */
    ssl     a14
    src     a13, a0, a11
    sll     a12, a11
    bbsi    a14, 5, .Le_high
.Le_store:
    addi.n  a4, a4, -1
    s32i.n  a12, a5, 0
    s32i.n  a13, a5, 4
    addi.n  a5, a5, 8
    bnez    a4, .Le_band
    l32i.n  a0, a1, 0
    mov.n   a2, a7
    retw.n
.Le_big:
    quou    a11, a11, a10
    addi.n  a14, a14, 8
    j       .Le_shift
.Le_high:
    mov.n   a13, a12
    movi.n  a12, 0
    j       .Le_store
.Le_one:
    l32i.n  a11, a2, 0
    addi.n  a2, a2, 4
    nsau    a13, a11
    minu    a13, a13, a6
    sub     a14, a6, a13
    ssr     a14
    srl     a11, a11
    add.n   a14, a14, a14
    mull    a11, a11, a11
    addi.n  a14, a14, 8
    j       .Le_shift
    ENDFUNC lc3_s3_energies

/* ---- void lc3_s3_gains(int32_t *x, const int32_t *gq, const int *lim, int nb, int sx, int sg)
 * x = ((x << sx) (g << sg) >> 32) + 1 >> 1 */
    FUNC lc3_s3_gains
    entry   a1, 48
    movi.n  a8, 1
    ssl     a7
    s32i.n  a8, a1, 0
    sll     a8, a8
    ssl     a6
    l32i.n  a9, a4, 0
    mov.n   a7, a2
    s32i.n  a0, a1, 4
1:  addi.n  a4, a4, 4
    l32i.n  a10, a4, 0
    l32i.n  a11, a3, 0
    addi.n  a3, a3, 4
    sub     a9, a10, a9
    mull    a11, a11, a8
    srli    a14, a9, 1
    bbci    a9, 0, 2f
    l32i.n  a12, a2, 0
    addi.n  a2, a2, 4
    sll     a12, a12
    mulsh   a12, a12, a11
    addi    a15, a2, -4
    s32i.n  a12, a15, 0
2:  mov.n   a9, a10
    loopgtz a14, 3f
    l32i.n  a12, a2, 0
    l32i.n  a13, a2, 4
    sll     a12, a12
    sll     a13, a13
    mulsh   a12, a12, a11
    mulsh   a13, a13, a11
    s32i.n  a12, a2, 0
    s32i.n  a13, a2, 4
    addi.n  a2, a2, 8
3:  addi.n  a5, a5, -1
    bnez    a5, 1b

    movi.n  a8, 1
    ee.vldbc.32 q7, a1
    ssr     a8
    mov.n   a6, a7
    srli    a9, a9, 2
    ee.vld.128.ip q0, a7, 16
    nop.n
    loopgtz a9, 4f
    ee.vadds.s32.ld.incp q0, a7, q1, q0, q7
    ee.vsr.32 q1, q1
    ee.vst.128.ip q1, a6, 16
4:  retw.n
    ENDFUNC lc3_s3_gains

/* ---- uint32_t lc3_s3_sns_smooth(const uint64_t *e, uint64_t *s)
 * s[i] = e[i-1] + 2 e[i] + e[i+1] for 64 bands, with e[-1] = e[0] and e[64] = e[63]. Returns the OR of the high words;
 * e[i] < 2^61.  \e: e[i], \p: e[i-1] + e[i]; \n, \r: the same for the next band */
    .macro smooth el eh pl ph nl nh rl rh
    add.n   \rl, \el, \nl
    saltu   \rh, \rl, \el
    add.n   \eh, \eh, \nh
    add.n   \rh, \rh, \eh
    add.n   \pl, \pl, \rl
    saltu   \el, \pl, \rl
    add.n   \ph, \ph, \rh
    add.n   \ph, \ph, \el
    s32i.n  \pl, a3, 0
    s32i.n  \ph, a3, 4
    or      a4, a4, \ph
    addi.n  a3, a3, 8
    .endm
    FUNC lc3_s3_sns_smooth
    entry   a1, 32
    l32i.n  a8, a2, 0
    l32i.n  a9, a2, 4
    movi.n  a4, 0
    movi.n  a5, 31
    ssai    31
    slli    a10, a8, 1
    src     a11, a9, a8
    loop    a5, 1f
    l32i.n  a12, a2, 8
    l32i.n  a13, a2, 12
    smooth  a8, a9, a10, a11, a12, a13, a14, a15
    l32i    a8, a2, 16
    l32i    a9, a2, 20
    smooth  a12, a13, a14, a15, a8, a9, a10, a11
    addi    a2, a2, 16
1:  l32i.n  a12, a2, 8
    l32i.n  a13, a2, 12
    smooth  a8, a9, a10, a11, a12, a13, a14, a15
    mov.n   a8, a12
    mov.n   a9, a13
    smooth  a12, a13, a14, a15, a8, a9, a10, a11
    mov.n   a2, a4
    retw.n
    ENDFUNC lc3_s3_sns_smooth

/* ---- void lc3_s3_sns_levels(const uint64_t *s, int32_t *l, const struct lc3_s3_sns_levels *p, uint64_t *sum)
 * For 64 bands: sum += (s[i] >> shift) (ge[i] >> 8), ge[0] = 2^20, ge[i+1] = ge[i] ratio >> 30, and
 * l[i] = log2_fx(s[i]) + (i tilt + 128 >> 8) - (18 << 16), or -2^31 for s[i] = 0.
 * a2 s, a3 l, a4 shift, a5 ratio, a6 ge, a7 log2, a8:a9 sum, a10 i tilt + 128, a11 tilt */
    FUNC lc3_s3_sns_levels
    entry   a1, 48
    s32i.n  a0, a1, 0
    s32i.n  a5, a1, 4
    movi.n  a8, 0
    l32i.n  a5, a4, 4
    l32i.n  a11, a4, 8
    l32i.n  a7, a4, 12
    l32i.n  a4, a4, 0
    movi.n  a9, 0
    movi.n  a6, 1
    movi    a10, 128
    slli    a6, a6, 20
    movi    a12, 64
    loop    a12, .Lv_end
    l32i.n  a12, a2, 0
    l32i.n  a13, a2, 4
    ssr     a4
    srli    a14, a6, 8
    src     a15, a13, a12
    slli    a6, a6, 2
    mull    a0, a15, a14
    muluh   a15, a15, a14
    muluh   a6, a6, a5
    add.n   a8, a8, a0
    saltu   a0, a8, a0
    add.n   a9, a9, a15
    add.n   a9, a9, a0
    beqz    a13, .Lv_low
    nsau    a14, a13
    ssl     a14
    src     a12, a13, a12           /* the 32 bits from the highest one */
    movi    a15, 64 - 1 - 18
.Lv_log:
    extui   a13, a12, 25, 6
    sub     a15, a15, a14
    addx4   a13, a13, a7
    l32i.n  a14, a13, 4
    l32i.n  a13, a13, 0
    extui   a12, a12, 13, 12
    sub     a14, a14, a13
    mull    a12, a12, a14
    slli    a15, a15, 16
    srli    a12, a12, 12
    add.n   a12, a12, a13
    addmi   a12, a12, 0x100
    addi    a12, a12, -128
    srai    a12, a12, 8
    add.n   a12, a12, a15
    srai    a13, a10, 8
    add.n   a12, a12, a13
.Lv_store:
    s32i.n  a12, a3, 0
    addi.n  a2, a2, 8
    add.n   a10, a10, a11
    addi.n  a3, a3, 4
.Lv_end:
    l32i.n  a5, a1, 4
    l32i.n  a0, a1, 0
    s32i.n  a8, a5, 0
    s32i.n  a9, a5, 4
    retw.n
.Lv_low:
    nsau    a14, a12
    ssl     a14
    beqz    a12, .Lv_zero
    sll     a12, a12
    movi.n  a15, 32 - 1 - 18
    j       .Lv_log
.Lv_zero:
    movi.n  a12, 1
    slli    a12, a12, 31
    j       .Lv_store
    ENDFUNC lc3_s3_sns_levels

/* ---- int lc3_s3_sns_codebook(const int32_t *scf, const int32_t (*cb)[8])
 * a8 .. a15 scf << 8, a2 number of the best, a4 its distance, a3 cb, a5 distance */
    .macro  term3 ofs a b c
    l32i    a6, a3, \ofs
    l32i    a7, a3, \ofs + 4
    l32i    a0, a3, \ofs + 8
    slli    a6, a6, 8
    slli    a7, a7, 8
    slli    a0, a0, 8
    sub     a6, \a, a6
    sub     a7, \b, a7
    sub     a0, \c, a0
    mulsh   a6, a6, a6
    mulsh   a7, a7, a7
    mulsh   a0, a0, a0
    .endm
    FUNC lc3_s3_sns_codebook
    entry   a1, 48
    s32i.n  a0, a1, 0
    s32i.n  a3, a1, 4
    l32i.n  a8, a2, 0
    l32i.n  a9, a2, 4
    l32i.n  a10, a2, 8
    l32i.n  a11, a2, 12
    l32i.n  a12, a2, 16
    l32i.n  a13, a2, 20
    l32i.n  a14, a2, 24
    l32i.n  a15, a2, 28
    .irp    r, a8, a9, a10, a11, a12, a13, a14, a15
    slli    \r, \r, 8
    .endr
    movi.n  a4, -1
    mov.n   a2, a3
    movi.n  a5, 32
    loop    a5, .Lc_end
    term3   0, a8, a9, a10
    add.n   a5, a6, a7
    add.n   a5, a5, a0
    bgeu    a5, a4, .Lc_next
    term3   12, a11, a12, a13
    add.n   a5, a5, a6
    add.n   a5, a5, a7
    add.n   a5, a5, a0
    l32i.n  a6, a3, 24
    l32i.n  a7, a3, 28
    slli    a6, a6, 8
    slli    a7, a7, 8
    sub     a6, a14, a6
    sub     a7, a15, a7
    mulsh   a6, a6, a6
    mulsh   a7, a7, a7
    add.n   a5, a5, a6
    add.n   a5, a5, a7
    bgeu    a5, a4, .Lc_next
    mov.n   a4, a5
    mov.n   a2, a3
.Lc_next:
    addi    a3, a3, 32
.Lc_end:
    l32i.n  a3, a1, 4
    l32i.n  a0, a1, 0
    sub     a2, a2, a3
    srli    a2, a2, 5
    retw.n
    ENDFUNC lc3_s3_sns_codebook

/* ---- void lc3_s3_sns_pulses(const int32_t *x, int *y, int n, int count, int32_t corr_energy[2])
 * a7 corr, a8 energy + 1; the best so far: a9 corr + x, a10 energy + 2 y + 1, a11 the address after its x; a12, a13
 * the addresses of x and y */
    FUNC lc3_s3_sns_pulses
    entry   a1, 64
    s32i.n  a0, a1, 0
    s32i.n  a6, a1, 16
    l32i.n  a7, a6, 0
    l32i.n  a8, a6, 4
    addi.n  a4, a4, -1
    addi.n  a8, a8, 1
    s32i.n  a2, a1, 4
    s32i.n  a3, a1, 8
    s32i.n  a4, a1, 12
    blti    a5, 1, .Lu_done
.Lu_pulse:
    addi.n  a12, a2, 4
    addi.n  a13, a3, 4
    l32i.n  a9, a2, 0
    l32i.n  a10, a3, 0
    mov.n   a11, a12
    add.n   a9, a9, a7
    addx2   a10, a10, a8
    loop    a4, .Lu_end
    l32i.n  a14, a12, 0
    l32i.n  a15, a13, 0
    addi.n  a12, a12, 4
    add.n   a14, a14, a7
    addx2   a15, a15, a8
    bne     a15, a10, .Lu_other
    sub     a0, a9, a14             /* the same energy: the larger correlation */
    movltz  a9, a14, a0
    movltz  a11, a12, a0
.Lu_next:
    addi.n  a13, a13, 4
.Lu_end:
    l32i.n  a2, a1, 4
    l32i.n  a3, a1, 8
    sub     a11, a11, a2
    add.n   a3, a3, a11
    addi    a3, a3, -4
    l32i.n  a14, a3, 0
    mov.n   a7, a9
    addi.n  a8, a10, 1
    addi.n  a14, a14, 1
    s32i.n  a14, a3, 0
    l32i.n  a3, a1, 8
    l32i.n  a4, a1, 12
    addi.n  a5, a5, -1
    bnez    a5, .Lu_pulse
.Lu_done:
    l32i.n  a6, a1, 16
    addi.n  a8, a8, -1
    l32i.n  a0, a1, 0
    s32i.n  a7, a6, 0
    s32i.n  a8, a6, 4
    retw.n
.Lu_other:                          /* a14^2 a10 > a9^2 a15 in 64 bits */
    mull    a0, a14, a14
    mull    a2, a9, a9
    nop.n
    mull    a3, a0, a10
    muluh   a0, a0, a10
    mull    a4, a2, a15
    muluh   a2, a2, a15
    saltu   a6, a4, a3
    nop.n
    bne     a0, a2, 1f
    beqz    a6, .Lu_next
    j       2f
1:  bltu    a0, a2, .Lu_next
2:  mov.n   a9, a14
    mov.n   a10, a15
    mov.n   a11, a12
    j       .Lu_next
    ENDFUNC lc3_s3_sns_pulses

/* ---- void lc3_s3_dct16(const int32_t *x, int32_t *y, const int32_t *t)
 * The forward transform of dct16_fx(): a3 y of the row, a7 row of the matrix, a8 .. the n differences */
    .macro  sumdiff p q s d sh      /* \d = (p - q) << sh, and p + q to the stack */
    l32i.n  a4, a2, \p
    l32i.n  a5, a2, \q
    nop.n
    add.n   a6, a4, a5
    sub     \d, a4, a5
    s32i.n  a6, a1, \s
    slli    \d, \d, \sh
    .endm
    .macro  prod2 o0 o1 v0 v1       /* a4, a5 = two products */
    l32i    a4, a7, \o0
    l32i    a5, a7, \o1
    mulsh   a4, a4, \v0
    mulsh   a5, a5, \v1
    .endm
    .macro  acc2 o0 o1 v0 v1
    prod2   \o0, \o1, \v0, \v1
    add.n   a6, a6, a4
    add.n   a6, a6, a5
    .endm
    FUNC lc3_s3_dct16
    entry   a1, 112
    mov.n   a7, a4
    sumdiff 0, 60, 0, a8, 6
    sumdiff 4, 56, 4, a9, 6
    sumdiff 8, 52, 8, a10, 6
    sumdiff 12, 48, 12, a11, 6
    sumdiff 16, 44, 16, a12, 6
    sumdiff 20, 40, 20, a13, 6
    sumdiff 24, 36, 24, a14, 6
    sumdiff 28, 32, 28, a15, 6
    movi.n  a2, 8
    loop    a2, 1f
    prod2   0, 4, a8, a9
    movi.n  a6, 32
    add.n   a6, a6, a4
    add.n   a6, a6, a5
    acc2    8, 12, a10, a11
    acc2    16, 20, a12, a13
    acc2    24, 28, a14, a15
    srai    a6, a6, 6
    addi    a7, a7, 32
    s32i.n  a6, a3, 4
    addi.n  a3, a3, 8
1:  addi    a3, a3, -64
    mov.n   a2, a1
    sumdiff 0, 28, 0, a8, 5
    sumdiff 4, 24, 4, a9, 5
    sumdiff 8, 20, 8, a10, 5
    sumdiff 12, 16, 12, a11, 5
    movi.n  a2, 4
    loop    a2, 1f
    prod2   0, 4, a8, a9
    movi.n  a6, 16
    add.n   a6, a6, a4
    add.n   a6, a6, a5
    acc2    8, 12, a10, a11
    srai    a6, a6, 5
    addi    a7, a7, 16
    s32i.n  a6, a3, 8
    addi    a3, a3, 16
1:  addi    a3, a3, -64
    mov.n   a2, a1
    sumdiff 0, 12, 0, a8, 4
    sumdiff 4, 8, 4, a9, 4
    movi.n  a2, 2
    loop    a2, 1f
    prod2   0, 4, a8, a9
    addi.n  a4, a4, 8
    add.n   a6, a4, a5
    srai    a6, a6, 4
    addi.n  a7, a7, 8
    s32i.n  a6, a3, 16
    addi    a3, a3, 32
1:  addi    a3, a3, -64
    l32i.n  a8, a1, 0
    l32i.n  a9, a1, 4
    addi.n  a8, a8, 2
    add.n   a10, a8, a9
    sub     a8, a8, a9
    srai    a10, a10, 2
    srai    a8, a8, 2
    s32i.n  a10, a3, 0
    s32i.n  a8, a3, 32
    retw.n
    ENDFUNC lc3_s3_dct16

/* ---- void lc3_s3_idct16(const int32_t *x, int32_t *y, const int32_t *t)
 * The inverse transform: the matrix by columns; a2 first and a3 last value of the level */
    .macro  loadw ofs v
    l32i    \v, a2, \ofs
    .endm
    FUNC lc3_s3_idct16
    entry   a1, 128
    s32i    a3, a1, 64
    s32i    a4, a1, 68
    l32i.n  a5, a2, 0
    l32i.n  a6, a2, 32
    l32i.n  a8, a2, 16
    l32i.n  a9, a2, 48
    s32i    a2, a1, 72
    add.n   a10, a5, a6
    sub     a11, a5, a6
    slli    a10, a10, 4             /* a[0], a[1] */
    slli    a11, a11, 4
    slli    a8, a8, 6
    slli    a9, a9, 6
    movi    a7, 80 * 4
    add.n   a7, a4, a7
    prod2   0, 8, a8, a9
    nop.n
    add.n   a6, a4, a5
    add.n   a12, a10, a6
    sub     a13, a10, a6
    s32i.n  a12, a1, 0
    s32i.n  a13, a1, 12
    prod2   4, 12, a8, a9
    nop.n
    add.n   a6, a4, a5
    add.n   a12, a11, a6
    sub     a13, a11, a6
    s32i.n  a12, a1, 4
    s32i.n  a13, a1, 8

    loadw   8, a8
    loadw   24, a9
    loadw   40, a10
    loadw   56, a11
    slli    a8, a8, 6
    slli    a9, a9, 6
    slli    a10, a10, 6
    slli    a11, a11, 6
    addi    a7, a7, -64
    mov.n   a2, a1
    addi    a3, a1, 28
    movi.n  a12, 4
    loop    a12, 1f
    prod2   0, 16, a8, a9
    l32i.n  a13, a2, 0
    add.n   a6, a4, a5
    acc2    32, 48, a10, a11
    addi.n  a7, a7, 4
    add.n   a14, a13, a6
    sub     a13, a13, a6
    s32i.n  a14, a2, 0
    s32i.n  a13, a3, 0
    addi.n  a2, a2, 4
    addi    a3, a3, -4
1:
    l32i    a2, a1, 72
    l32i    a7, a1, 68
    loadw   4, a8
    loadw   12, a9
    loadw   20, a10
    loadw   28, a11
    loadw   36, a12
    loadw   44, a13
    loadw   52, a14
    loadw   60, a15
    .irp    r, a8, a9, a10, a11, a12, a13, a14, a15
    slli    \r, \r, 6
    .endr
    l32i    a3, a1, 64
    s32i    a0, a1, 76
    mov.n   a2, a1
    addi    a0, a3, 60
    movi.n  a4, 8
    loop    a4, 1f
    prod2   0, 32, a8, a9
    nop.n
    add.n   a6, a4, a5
    acc2    64, 96, a10, a11
    acc2    128, 160, a12, a13
    acc2    192, 224, a14, a15
    l32i.n  a4, a2, 0
    addi.n  a7, a7, 4
    addi    a4, a4, 32
    add.n   a5, a4, a6
    sub     a4, a4, a6
    srai    a5, a5, 6
    srai    a4, a4, 6
    s32i.n  a5, a3, 0
    s32i.n  a4, a0, 0
    addi.n  a2, a2, 4
    addi.n  a3, a3, 4
    addi    a0, a0, -4
1:  l32i    a0, a1, 76
    retw.n
    ENDFUNC lc3_s3_idct16

/* ---- void lc3_s3_sns_exp2(const int32_t *scf, int32_t *gq, int nb, const uint32_t *exp2) */
    SECT    lc3_s3_sns_exp2
.Lx_max:
    .word   2147483520
    FUNC2   lc3_s3_sns_exp2
    entry   a1, 32
    movi.n  a6, 20
    movi.n  a7, 29
    slli    a6, a6, 19
    movi.n  a15, 31
    loopgtz a4, .Lx_end
    l32i.n  a8, a2, 0
    addi.n  a2, a2, 4
    sub     a8, a6, a8              /* t = 20 - scf in Q19 */
    extui   a9, a8, 13, 6
    addx4   a9, a9, a5
    l32i.n  a10, a9, 0
    l32i.n  a11, a9, 4
    slli    a12, a8, 19
    sub     a11, a11, a10
    muluh   a11, a11, a12
    srai    a8, a8, 19              /* n */
    sub     a9, a7, a8
    add.n   a10, a10, a11           /* 2^frac in Q30 */
    bgeu    a9, a15, .Lx_limit
    ssr     a9
    srl     a10, a10
    addi.n  a10, a10, 1
    srli    a10, a10, 1
.Lx_store:
    s32i.n  a10, a3, 0
    addi.n  a3, a3, 4
.Lx_end:
    retw.n
.Lx_limit:                          /* n <= -2 or n >= 30 */
    l32r    a11, .Lx_max
    bgez    a8, 1f
    movi.n  a10, 0
    j       .Lx_store
1:  minu    a10, a10, a11
    blt     a8, a15, .Lx_store
    mov.n   a10, a11
    j       .Lx_store
    ENDFUNC lc3_s3_sns_exp2

/* ---- int lc3_s3_sns_magnitudes(const int32_t *x, int32_t *xm, int32_t *xs) */
    FUNC lc3_s3_sns_magnitudes
    entry   a1, 32
    ee.zero.q q7
    ee.vld.128.ip q0, a2, 16
    ee.vld.128.ip q1, a2, 16
    ee.vsubs.s32 q4, q7, q0
    ee.vld.128.ip q2, a2, 16
    ee.vmax.s32 q0, q0, q4
    ee.vsubs.s32 q4, q7, q1
    ee.vld.128.ip q3, a2, 16
    ee.vmax.s32 q1, q1, q4
    ee.vsubs.s32 q4, q7, q2
    ee.vsubs.s32 q5, q7, q3
    ee.vmax.s32 q2, q2, q4
    ee.vmax.s32 q3, q3, q5
    ee.vst.128.ip q0, a3, 16
    ee.vst.128.ip q1, a3, 16
    ee.vst.128.ip q2, a3, 16
    ee.vst.128.ip q3, a3, 16
    ee.orq  q4, q0, q1              /* the bit length of the maximum is that of the OR */
    ee.orq  q5, q2, q3
    ee.orq  q4, q4, q5
    ee.movi.32.a q4, a8, 0
    ee.movi.32.a q4, a9, 1
    ee.movi.32.a q4, a10, 2
    ee.movi.32.a q4, a11, 3
    or      a8, a8, a9
    or      a10, a10, a11
    or      a8, a8, a10
    nsau    a8, a8
    movi.n  a9, 20
    sub     a9, a9, a8              /* brings the maximum to 12 bits */
    bltz    a9, 1f
    ssr     a9
    ee.vsr.32 q0, q0
    ee.vsr.32 q1, q1
    ee.vsr.32 q2, q2
    ee.vsr.32 q3, q3
    j       2f
1:  neg     a9, a9
    ssr     a9                      /* 12 at most: all of them are 0 then */
    ee.vsl.32 q0, q0
    ee.vsl.32 q1, q1
    ee.vsl.32 q2, q2
    ee.vsl.32 q3, q3
2:  ee.vadds.s32 q4, q0, q1
    ee.vadds.s32 q5, q2, q3
    ee.vst.128.ip q0, a4, 16
    ee.vadds.s32 q4, q4, q5
    ee.vst.128.ip q1, a4, 16
    ee.movi.32.a q4, a8, 0
    ee.movi.32.a q4, a9, 1
    ee.movi.32.a q4, a10, 2
    ee.movi.32.a q4, a11, 3
    ee.vst.128.ip q2, a4, 16
    add.n   a8, a8, a9
    add.n   a10, a10, a11
    ee.vst.128.ip q3, a4, 16
    add.n   a2, a8, a10
    retw.n
    ENDFUNC lc3_s3_sns_magnitudes

/* ---- void lc3_s3_sns_dots(const int (*c)[16], const int32_t *xm, int32_t dot[4]) */
    FUNC lc3_s3_sns_dots
    entry   a1, 32
    movi.n  a5, 4
1:  mov.n   a6, a3
    movi.n  a7, 0
    movi.n  a10, 8
    loop    a10, 2f
    l32i.n  a11, a2, 0
    l32i.n  a12, a6, 0
    l32i.n  a13, a2, 4
    l32i.n  a14, a6, 4
    mull    a11, a11, a12
    addi.n  a2, a2, 8
    mull    a13, a13, a14
    add.n   a7, a7, a11
    addi.n  a6, a6, 8
    add.n   a7, a7, a13
2:  s32i.n  a7, a4, 0
    addi.n  a4, a4, 4
    addi.n  a5, a5, -1
    bnez    a5, 1b
    retw.n
    ENDFUNC lc3_s3_sns_dots

/* ---- void lc3_s3_sns_signs(int (*c)[16], const int32_t *x) */
    FUNC lc3_s3_sns_signs
    entry   a1, 32
    ee.zero.q q7
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a3, 16
    ee.vld.128.ip q2, a3, 16
    ee.vld.128.ip q3, a3, 16
    ee.vcmp.lt.s32 q0, q0, q7
    ee.vcmp.lt.s32 q1, q1, q7
    ee.vcmp.lt.s32 q2, q2, q7
    ee.vcmp.lt.s32 q3, q3, q7
    mov.n   a4, a2
    movi.n  a5, 4
    loop    a5, 1f
    .irp    m, q0, q1, q2, q3
    ee.vld.128.ip q4, a2, 16
    nop.n
    ee.xorq q4, q4, \m
    ee.vsubs.s32 q4, q4, \m
    ee.vst.128.ip q4, a4, 16
    .endr
1:  retw.n
    ENDFUNC lc3_s3_sns_signs
