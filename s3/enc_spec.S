/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* ESP32-S3 kernels of the fast encoder: gain search, quantization, arithmetic coding. See enc_spec.h.
 * Latencies the order of the instructions counts with: the result of a load, a multiply or a vector load can be used in
 * the second cycle after it; a taken branch costs 3 cycles. */
#include "enc_spec_asm.h"

/* ---- int32_t lc3_s3_quantize(struct lc3_s3_quant *p)
 * One pass over the pairs. a0 bits, a2 x, a3 q, a4 pairs of the half, a5 gm, a6 index of the half, a7 rows, a8 state,
 * a9 bits used so far - budget, a10 threshold, SAR shift. */
#define Q_P       0
#define Q_NB_END  4
#define Q_X_END   8
#define Q_LSB     12
#define Q_BIAS    16
#define Q_X       20
#define Q_Q       24
#define Q_LSBMODE 28

    .macro exceed_first             /* the budget is exceeded for the first time: keep the last pair within it */
    l32i.n  a15, a1, Q_P
    l32i.n  a2, a1, Q_NB_END
    l32i.n  a3, a1, Q_X_END
    s32i    a2, a15, QUANT_NBITS_END
    s32i    a3, a15, QUANT_X_END
    l32i.n  a2, a1, Q_LSB
    movi.n  a3, 1
    s32i    a2, a15, QUANT_LSB_END
    slli    a3, a3, 30
    sub     a9, a9, a3              /* no further budget test succeeds */
    s32i.n  a3, a1, Q_BIAS
    .endm

    FUNC lc3_s3_quantize
    entry   a1, 80
    l32i    a9, a2, QUANT_BUDGET
    l32i    a4, a2, QUANT_LSB_MODE
    neg     a9, a9
    s32i.n  a4, a1, Q_LSBMODE
    l32i    a11, a2, QUANT_X
    movi.n  a8, 0
    s32i.n  a0, a1, 32
    s32i.n  a2, a1, Q_P
    s32i.n  a9, a1, Q_NB_END
    s32i.n  a11, a1, Q_X_END
    s32i.n  a8, a1, Q_LSB
    s32i.n  a8, a1, Q_BIAS
    l32i    a0, a2, QUANT_SHIFT
    l32i    a3, a2, QUANT_Q
    ssr     a0
    l32i    a4, a2, QUANT_PAIRS0
    l32i    a5, a2, QUANT_GM
    l32i    a6, a2, QUANT_INDEX
    l32i    a7, a2, QUANT_ROWS
    l32i    a10, a2, QUANT_THR
    l32i    a0, a2, QUANT_BITS
    mov.n   a2, a11
    j       .Lq_half

    .align  4
.Lq_half:
    loopgtz a4, .Lq_end
    l32i.n  a11, a2, 0
    l32i.n  a12, a2, 4
    abs     a13, a11
    abs     a14, a12
    max     a15, a13, a14
    blt     a15, a10, .Lq_zero

    muluh   a13, a13, a5
    muluh   a14, a14, a5
    srl     a13, a13                /* magnitudes in Q4 */
    srl     a14, a14
    neg     a15, a13
    movgez  a15, a13, a11
    s32i.n  a15, a3, 0
    neg     a15, a14
    movgez  a15, a14, a12
    s32i.n  a15, a3, 4
    add.n   a11, a6, a8
    l8ui    a11, a11, 0
    addi.n  a13, a13, 6
    addi.n  a14, a14, 6
    addx4   a11, a11, a7            /* the 4 models of the state */
    srli    a13, a13, 4             /* a, b */
    srli    a14, a14, 4
    or      a12, a13, a14
    bgeui   a12, 4, .Lq_escape
    l8ui    a11, a11, 0
    add.n   a15, a13, a14
    slli    a8, a8, 4
    slli    a12, a11, 4
    add.n   a12, a12, a11
    addx4   a11, a14, a13
    add.n   a12, a12, a11
    addx2   a12, a12, a0
    l16ui   a12, a12, 0             /* bits[model][a + 4 b] */
    addi.n  a15, a15, 1
    add.n   a8, a8, a15
    extui   a8, a8, 0, 8
    add.n   a9, a9, a12
    movi    a12, -2048              /* a sign bit for each of a, b that is not 0 */
    sub     a9, a9, a12
    moveqz  a12, a13, a13
    moveqz  a12, a14, a14
    sub     a9, a9, a12
.Lq_sig:
    bgei    a9, 1, .Lq_exceed
    addi.n  a2, a2, 8
    s32i.n  a9, a1, Q_NB_END
    s32i.n  a2, a1, Q_X_END
    j       .Lq_next

.Lq_zero:
    add.n   a13, a6, a8
    l8ui    a13, a13, 0
    slli    a8, a8, 4
    movi.n  a12, 0
    addx4   a13, a13, a7
    l8ui    a13, a13, 0
    s32i.n  a12, a3, 0
    s32i.n  a12, a3, 4
    slli    a14, a13, 4
    add.n   a14, a14, a13
    addx2   a14, a14, a0
    l16ui   a14, a14, 0             /* bits[model][0] */
    addi.n  a8, a8, 1
    extui   a8, a8, 0, 8
    add.n   a9, a9, a14
    addi.n  a2, a2, 8
.Lq_next:
    addi.n  a3, a3, 8
.Lq_end:
    l32i.n  a15, a1, Q_P
    movi.n  a12, 0
    l32i    a4, a15, QUANT_PAIRS1
    addmi   a6, a6, 0x100
    s32i    a12, a15, QUANT_PAIRS1
    bgei    a4, 1, .Lq_half

    l32i.n  a13, a1, Q_BIAS
    l32i.n  a14, a1, Q_LSB
    s32i    a14, a15, QUANT_LSB
    add.n   a9, a9, a13
    bnez    a13, 1f
    l32i.n  a11, a1, Q_NB_END
    l32i.n  a12, a1, Q_X_END
    s32i    a14, a15, QUANT_LSB_END
    s32i    a11, a15, QUANT_NBITS_END
    s32i    a12, a15, QUANT_X_END
1:  l32i.n  a0, a1, 32
    mov.n   a2, a9
    retw.n

.Lq_exceed:
    s32i.n  a2, a1, Q_X
    s32i.n  a3, a1, Q_Q
    exceed_first
    l32i.n  a2, a1, Q_X
    l32i.n  a3, a1, Q_Q
    addi.n  a2, a2, 8
    j       .Lq_next

    /* a or b above 3: k escape symbols, one per bit plane removed. a11 models, a12 a | b, a13 a, a14 b */
.Lq_escape:
    s32i.n  a2, a1, Q_X
    l32i.n  a15, a1, Q_LSBMODE
    s32i.n  a3, a1, Q_Q
    bnez    a15, .Lq_escape_lsb
    movi    a15, -2048
    sub     a9, a9, a15
    moveqz  a15, a13, a13
    moveqz  a15, a14, a14
    sub     a9, a9, a15
    srli    a12, a12, 2
    movi.n  a15, 0
.Lq_plane:
    l8ui    a2, a11, 0
    srli    a12, a12, 1
    srli    a13, a13, 1
    slli    a3, a2, 4
    add.n   a2, a3, a2
    addx2   a2, a2, a0
    l16ui   a2, a2, 32              /* bits[model][16] */
    srli    a14, a14, 1
    addi.n  a15, a15, 1
    add.n   a9, a9, a2
    addmi   a9, a9, 4096            /* the bits of the plane */
    bgeui   a15, 4, 1f
    addi.n  a11, a11, 1
1:  bnez    a12, .Lq_plane
.Lq_last:
    l8ui    a2, a11, 0
    movi.n  a12, 3
    minu    a12, a12, a15
    slli    a3, a2, 4
    add.n   a3, a3, a2
    addx4   a2, a14, a13
    add.n   a3, a3, a2
    addx2   a3, a3, a0
    l16ui   a3, a3, 0               /* bits[model][a + 4 b] */
    addi.n  a12, a12, 12
    slli    a8, a8, 4
    add.n   a9, a9, a3
    bgeui   a15, 2, 1f
    add.n   a12, a13, a14
    add.n   a12, a12, a12
    addi.n  a12, a12, 1
1:  add.n   a8, a8, a12
    extui   a8, a8, 0, 8
    l32i.n  a2, a1, Q_X
    l32i.n  a3, a1, Q_Q
    j       .Lq_sig

    /* LSB mode: the first plane is not coded with the others, its bits (and the sign of a 1) count apart */
.Lq_escape_lsb:
    blti    a9, 1, 1f
    exceed_first                    /* by the zero pairs before this one */
1:  movi    a15, -2048
    sub     a9, a9, a15
    moveqz  a15, a13, a13
    moveqz  a15, a14, a14
    sub     a9, a9, a15
    l32i.n  a15, a1, Q_LSB
    srli    a12, a12, 3
    addi.n  a15, a15, 2
    bnei    a13, 1, 2f
    addi.n  a15, a15, 1
2:  bnei    a14, 1, 3f
    addi.n  a15, a15, 1
3:  s32i.n  a15, a1, Q_LSB
    l8ui    a2, a11, 0
    srli    a13, a13, 1
    srli    a14, a14, 1
    slli    a3, a2, 4
    add.n   a2, a3, a2
    addx2   a2, a2, a0
    l16ui   a2, a2, 32
    addi.n  a11, a11, 1
    movi.n  a15, 1
    add.n   a9, a9, a2
    bnez    a12, .Lq_plane
    j       .Lq_last
    ENDFUNC lc3_s3_quantize

/* ---- void lc3_s3_put_pairs(lc3_bits_t *bits, struct lc3_s3_put *p)
 * a2 q, a3 accumulator of the plain bits, a4 its count, a5 range, a6 index of the half, a7 rows, a8 state, a9 low with
 * the carry in bit 24, a10 lows. a0 is the link register of the two subroutines at the end. */
#define P_RET     0
#define P_BITS    4
#define P_P       8
#define P_A       12
#define P_B       16
#define P_X0      20
#define P_X1      24
#define P_Q       28
#define P_INDEX   32
#define P_ROWS    36
#define P_LSBMODE 40
#define P_T0      44
#define P_T1      48

    .macro put1 v full back         /* one plain bit; \full: where to go when the accumulator holds 32 */
    bgeui   a4, 32, \full
\back:
    ssl     a4
    sll     \v, \v
    or      a3, a3, \v
    addi.n  a4, a4, 1
    .endm

    /* symbol 16 (escape) of the model a2 points at; clobbers a0, a11, a12, a15 */
    .macro put_escape
    l8ui    a15, a2, 0
    srli    a5, a5, 10
    movi    a12, 1024
    addx8   a15, a15, a15
    addx4   a15, a15, a10
    l16ui   a15, a15, 32
    sub     a12, a12, a15
    mull    a15, a15, a5
    mull    a5, a12, a5
    add.n   a9, a9, a15
    bgeui   a5, 0x10000, 1f
    call0   .Lp_renorm
1:
    .endm

    FUNC lc3_s3_put_pairs
    entry   a1, 96
    s32i.n  a0, a1, P_RET
    s32i.n  a2, a1, P_BITS
    s32i.n  a3, a1, P_P
    l32i.n  a9, a2, BITS_CARRY
    l32i.n  a8, a2, BITS_LOW
    slli    a9, a9, 24
    or      a9, a9, a8
    l32i.n  a5, a2, BITS_RANGE
    l32i.n  a4, a2, BITS_ACCU_N
    l32i.n  a13, a2, BITS_ACCU_V
    l32i.n  a11, a3, PUT_LSB_MODE
    l32i.n  a10, a3, PUT_LOWS
    l32i.n  a7, a3, PUT_ROWS
    l32i.n  a6, a3, PUT_INDEX
    l32i.n  a2, a3, PUT_Q
    l32i.n  a12, a3, PUT_PAIRS0
    s32i.n  a11, a1, P_LSBMODE
    mov.n   a3, a13
    movi.n  a8, 0
    j       .Lp_half

    .align  4
.Lp_half:
    loopgtz a12, .Lp_end
    l32i.n  a11, a2, 0
    l32i.n  a12, a2, 4
    abs     a13, a11
    abs     a14, a12
    max     a15, a13, a14
    blti    a15, 10, .Lp_zero

    addi.n  a13, a13, 6
    addi.n  a14, a14, 6
    srli    a13, a13, 4             /* a, b */
    srli    a14, a14, 4
    or      a15, a13, a14
    bgeui   a15, 4, .Lp_escape
    beqz.n  a13, 1f
    extui   a11, a11, 31, 1
    put1    a11, .Lp_full0, .Lp_back0
1:  beqz.n  a14, 1f
    extui   a12, a12, 31, 1
    put1    a12, .Lp_full1, .Lp_back1
1:  add.n   a15, a6, a8
    l8ui    a15, a15, 0
    slli    a8, a8, 4
    add.n   a11, a13, a14
    addx4   a15, a15, a7
    l8ui    a15, a15, 0             /* model */
    addi.n  a11, a11, 1
    add.n   a8, a8, a11
    extui   a8, a8, 0, 8
.Lp_symbol:                         /* symbol a + 4 b of the model a15 */
    addx4   a13, a14, a13
    addx8   a15, a15, a15
    addx4   a15, a15, a10
    addx2   a15, a13, a15
    l16ui   a13, a15, 0
    l16ui   a14, a15, 2
    srli    a5, a5, 10
    mull    a15, a5, a13
    sub     a14, a14, a13
    mull    a5, a5, a14
    add.n   a9, a9, a15
    bltui   a5, 0x10000, .Lp_renorm1
    j       .Lp_next

.Lp_zero:                           /* symbol 0: its interval starts at 0 */
    add.n   a13, a6, a8
    l8ui    a13, a13, 0
    slli    a8, a8, 4
    srli    a5, a5, 10
    addx4   a13, a13, a7
    l8ui    a13, a13, 0
    addi.n  a8, a8, 1
    extui   a8, a8, 0, 8
    addx8   a13, a13, a13
    addx4   a13, a13, a10
    l16ui   a13, a13, 2
    nop.n
    mull    a5, a5, a13
    bltui   a5, 0x10000, .Lp_renorm1
.Lp_next:
    addi.n  a2, a2, 8
.Lp_end:
    l32i.n  a15, a1, P_P
    movi.n  a13, 0
    l32i.n  a12, a15, PUT_PAIRS1
    addmi   a6, a6, 0x100
    s32i.n  a13, a15, PUT_PAIRS1
    bgei    a12, 1, .Lp_half

    l32i.n  a2, a1, P_BITS
    extui   a8, a9, 24, 1
    slli    a9, a9, 8
    srli    a9, a9, 8
    l32i.n  a0, a1, P_RET
    s32i.n  a8, a2, BITS_CARRY
    s32i.n  a9, a2, BITS_LOW
    s32i.n  a5, a2, BITS_RANGE
    s32i.n  a3, a2, BITS_ACCU_V
    s32i.n  a4, a2, BITS_ACCU_N
    retw.n

    /* the usual renormalization: one byte out, no carry chain, room in the buffer */
.Lp_renorm1:
    l32i.n  a11, a1, P_BITS
    extui   a12, a9, 16, 9          /* carry and high byte of low */
    l32i.n  a13, a11, BITS_CARRY_COUNT
    l32i.n  a14, a11, BITS_CACHE
    l32i.n  a15, a11, BITS_P_FW
    l32i.n  a0, a11, BITS_END
    bnez    a13, .Lp_renorm_any
    addi    a13, a12, -0xff + 128
    addi    a13, a13, -128
    beqz    a13, .Lp_renorm_any
    bltz    a14, .Lp_renorm_any
    bgeu    a15, a0, .Lp_renorm_any
    bltui   a5, 256, .Lp_renorm_any
    extui   a13, a12, 8, 1
    extui   a12, a12, 0, 8
    add.n   a14, a14, a13
    s32i.n  a12, a11, BITS_CACHE
    s8i     a14, a15, 0
    addi.n  a15, a15, 1
    slli    a9, a9, 16
    s32i.n  a15, a11, BITS_P_FW
    srli    a9, a9, 8
    slli    a5, a5, 8
    j       .Lp_next
.Lp_renorm_any:
    call0   .Lp_renorm
    j       .Lp_next
.Lp_full0:
    call0   .Lp_flush
    j       .Lp_back0
.Lp_full1:
    call0   .Lp_flush
    j       .Lp_back1

    /* a or b above 3. a2 models, a6 bits of a | b still to code above the last symbol, a7 k, a13 a >> k, a14 b >> k */
.Lp_escape:
    s32i.n  a2, a1, P_Q
    s32i.n  a6, a1, P_INDEX
    s32i.n  a7, a1, P_ROWS
    s32i.n  a11, a1, P_X0
    s32i.n  a12, a1, P_X1
    add.n   a2, a6, a8
    l8ui    a2, a2, 0
    srli    a6, a15, 2
    addx4   a2, a2, a7
    movi.n  a7, 0
    l32i.n  a11, a1, P_LSBMODE
    s32i.n  a13, a1, P_A
    s32i.n  a14, a1, P_B
    beqz.n  a11, .Lp_plane
    put_escape                      /* LSB mode: the escape without the bits, which follow at the end of the frame */
    addi.n  a2, a2, 1
    movi.n  a7, 1
    srli    a13, a13, 1
    srli    a14, a14, 1
    srli    a6, a6, 1
    s32i.n  a13, a1, P_A
    s32i.n  a14, a1, P_B
    beqz.n  a6, .Lp_signs
.Lp_plane:
    extui   a11, a13, 0, 1
    extui   a12, a14, 0, 1
    put1    a11, .Lp_full2, .Lp_back2
    put1    a12, .Lp_full3, .Lp_back3
    put_escape
    addi.n  a7, a7, 1
    srli    a13, a13, 1
    srli    a14, a14, 1
    srli    a6, a6, 1
    bgeui   a7, 4, 1f
    addi.n  a2, a2, 1
1:  bnez    a6, .Lp_plane
.Lp_signs:
    l32i.n  a11, a1, P_A
    l32i.n  a12, a1, P_B
    beqz.n  a11, 1f
    l32i.n  a11, a1, P_X0
    extui   a11, a11, 31, 1
    put1    a11, .Lp_full4, .Lp_back4
1:  beqz.n  a12, 1f
    l32i.n  a12, a1, P_X1
    extui   a12, a12, 31, 1
    put1    a12, .Lp_full5, .Lp_back5
1:  movi.n  a11, 3
    minu    a11, a11, a7
    addi.n  a11, a11, 12
    bgeui   a7, 2, 1f
    add.n   a11, a13, a14
    add.n   a11, a11, a11
    addi.n  a11, a11, 1
1:  slli    a8, a8, 4
    add.n   a8, a8, a11
    extui   a8, a8, 0, 8
    l8ui    a15, a2, 0
    l32i.n  a2, a1, P_Q
    l32i.n  a6, a1, P_INDEX
    l32i.n  a7, a1, P_ROWS
    j       .Lp_symbol
.Lp_full2:
    call0   .Lp_flush
    j       .Lp_back2
.Lp_full3:
    call0   .Lp_flush
    j       .Lp_back3
.Lp_full4:
    call0   .Lp_flush
    j       .Lp_back4
.Lp_full5:
    call0   .Lp_flush
    j       .Lp_back5

    /* lc3_ac_write_renorm(); clobbers a11, a12, a15 */
    .align  4
.Lp_renorm:
    s32i.n  a13, a1, P_T0
    s32i.n  a14, a1, P_T1
    l32i.n  a11, a1, P_BITS
    movi    a13, 0xff
.Lp_shift:
    extui   a12, a9, 16, 9          /* carry and high byte of low */
    slli    a5, a5, 8
    beq     a12, a13, .Lp_pending
    l32i.n  a14, a11, BITS_CACHE
    l32i.n  a15, a11, BITS_P_FW
    extui   a12, a12, 8, 1
    bltz    a14, 1f
    l32i.n  a13, a11, BITS_END
    add.n   a14, a14, a12
    bgeu    a15, a13, 1f
    s8i     a14, a15, 0
    addi.n  a15, a15, 1
1:  l32i.n  a14, a11, BITS_CARRY_COUNT
    addi.n  a12, a12, -1            /* the pending bytes: 0 with a carry, else 0xff */
    bnez    a14, .Lp_pend_out
2:  s32i.n  a15, a11, BITS_P_FW
    extui   a12, a9, 16, 8
    movi    a13, 0xff
    s32i.n  a12, a11, BITS_CACHE
3:  slli    a9, a9, 16
    srli    a9, a9, 8
    bltui   a5, 0x10000, .Lp_shift
    l32i.n  a13, a1, P_T0
    l32i.n  a14, a1, P_T1
    ret.n
.Lp_pending:
    l32i.n  a14, a11, BITS_CARRY_COUNT
    addi.n  a14, a14, 1
    s32i.n  a14, a11, BITS_CARRY_COUNT
    j       3b
.Lp_pend_out:
    l32i.n  a13, a11, BITS_END
4:  bgeu    a15, a13, 5f
    s8i     a12, a15, 0
    addi.n  a15, a15, 1
5:  addi.n  a14, a14, -1
    bnez    a14, 4b
    s32i.n  a14, a11, BITS_CARRY_COUNT
    j       2b

    /* the 32 plain bits of the accumulator to the end of the buffer, as far as there is room; clobbers a15 */
    .align  4
.Lp_flush:
    s32i.n  a13, a1, P_T0
    s32i.n  a14, a1, P_T1
    l32i.n  a15, a1, P_BITS
    movi.n  a4, 4
    l32i.n  a13, a15, BITS_P_BW
    l32i.n  a14, a15, BITS_P_FW
    sub     a14, a13, a14
    min     a4, a4, a14
    blti    a4, 1, 2f
1:  addi.n  a13, a13, -1
    s8i     a3, a13, 0
    srli    a3, a3, 8
    addi.n  a4, a4, -1
    bnez    a4, 1b
2:  s32i.n  a13, a15, BITS_P_BW
    l32i.n  a13, a1, P_T0
    l32i.n  a14, a1, P_T1
    movi.n  a3, 0
    movi.n  a4, 0
    ret.n
    ENDFUNC lc3_s3_put_pairs

/* ---- uint32_t lc3_s3_levels(const int32_t *x, int groups, int32_t *e, const uint16_t (*log2m)[2], int32_t k,
 *                             int32_t *e_sum)
 * The levels of 4 blocks of 4 coefficients per turn. a0 sum, a2 x, a3 2 x 197283, a4 e, a5 log2m, a6 k, a7 197284,
 * a8 .. a11 maxima of the blocks. Returns the largest |x|. */
#define L_MAX     0
#define L_END     16
#define L_RET     20
#define L_SUM     24
#define L_ZERO    28

    /* e = K2 s - K1 nsau(v) + mulhu(log2m << 16, K1) + k of a block: s brings its maximum \m below 2^15, v is the sum
     * of the squares of the magnitudes in \q >> s */
    .macro level q m ofs
    nsau    a12, \m
    movi.n  a13, 17
    minu    a12, a12, a13
    sub     a12, a13, a12
    ssr     a12
    ee.vsr.32 \q, \q
    mull    a12, a12, a3
    ee.vunzip.16 \q, q7             /* q7 stays 0: the values are below 2^15 */
    ee.zero.accx
    ee.vmulas.s16.accx \q, \q
    add.n   a12, a12, a6
    rur.accx_0 a14
    beqz    a14, .Ll_zero\@
    nsau    a13, a14
    ssl     a13
    sll     a14, a14
    mull    a13, a13, a7
    extui   a15, a14, 26, 5
    extui   a14, a14, 10, 16
    sub     a12, a12, a13
    addx4   a15, a15, a5
    l16ui   a13, a15, 2
    l16ui   a15, a15, 0
    mull    a14, a14, a13
    nop.n
    srli    a14, a14, 16
    add.n   a14, a14, a15
    slli    a14, a14, 16
    muluh   a14, a14, a7
    nop.n
    add.n   a12, a12, a14
.Ll_back\@:
    s32i.n  a12, a4, \ofs
    srai    a12, a12, 4
    add.n   a0, a0, a12
    .subsection 1
.Ll_zero\@:
    l32i.n  a12, a1, L_ZERO
    j       .Ll_back\@
    .subsection 0
    .endm

    SECT    lc3_s3_levels
.Ll_const:
    .word   197284, 2 * 197283, -100 * 65536
    FUNC2 lc3_s3_levels
    entry   a1, 80
    slli    a3, a3, 6
    add.n   a3, a3, a2
    s32i.n  a3, a1, L_END
    s32i.n  a0, a1, L_RET
    s32i.n  a7, a1, L_SUM
    movi.n  a0, 0
    l32r    a7, .Ll_const + 8
    ee.zero.q q7
    s32i.n  a7, a1, L_ZERO
    ee.vst.128.ip q7, a1, 0
    l32r    a3, .Ll_const + 4
    l32r    a7, .Ll_const
1:  ee.vld.128.ip q0, a2, 16
    ee.vld.128.ip q1, a2, 16
    ee.vsubs.s32 q4, q7, q0
    ee.vmax.s32 q0, q0, q4
    ee.vld.128.ip q2, a2, 16
    ee.vsubs.s32 q5, q7, q1
    ee.vmax.s32 q1, q1, q5
    ee.vld.128.ip q3, a2, 16
    ee.vsubs.s32 q6, q7, q2
    ee.vmax.s32 q2, q2, q6
    ee.vsubs.s32 q6, q7, q3
    ee.vmax.s32 q3, q3, q6
    ee.orq  q4, q0, q0
    ee.orq  q5, q1, q1
    ee.vunzip.32 q4, q5
    ee.vmax.s32 q4, q4, q5
    ee.orq  q5, q2, q2
    ee.orq  q6, q3, q3
    ee.vunzip.32 q5, q6
    ee.vmax.s32 q5, q5, q6
    ee.vld.128.ip q6, a1, L_MAX
    ee.vunzip.32 q4, q5
    ee.vmax.s32 q4, q4, q5          /* the maximum of each block */
    ee.vmax.s32 q6, q6, q4
    ee.movi.32.a q4, a8, 0
    ee.movi.32.a q4, a9, 1
    ee.movi.32.a q4, a10, 2
    ee.movi.32.a q4, a11, 3
    ee.vst.128.ip q6, a1, L_MAX
    level   q0, a8, 0
    level   q1, a9, 4
    level   q2, a10, 8
    level   q3, a11, 12
    l32i.n  a12, a1, L_END
    addi    a4, a4, 16
    bgeu    a2, a12, 2f
    j       1b
2:  l32i.n  a7, a1, L_SUM
    l32i.n  a8, a1, L_MAX
    l32i.n  a9, a1, L_MAX + 4
    l32i.n  a10, a1, L_MAX + 8
    l32i.n  a11, a1, L_MAX + 12
    s32i.n  a0, a7, 0
    max     a8, a8, a9
    max     a10, a10, a11
    l32i.n  a0, a1, L_RET
    max     a2, a8, a10
    retw.n
    ENDFUNC lc3_s3_levels

/* ---- int32_t lc3_s3_level_sum(const int32_t *e, struct lc3_s3_level_sum *s, int32_t gn)
 * With j the last index up to s->j with e[j] >= gn, the sum over i <= j of f(e[i] - gn), f(d) = 2.7 for d < 0, else
 * d + max(d, 43) - 36, in Q16. Each lane sums (d + 1) + max(d + 1, 43 + 1) over d >= 0 and 43 + 1 over the others: the
 * constant parts are added at the end from the counts. s->j becomes j, s->slope the count of d >= 0 plus that of d > 43. */
    SECT    lc3_s3_level_sum
.Ls_const:
    .word   (43 << 16) + 1, 281804, 176947
    FUNC2 lc3_s3_level_sum
    entry   a1, 48
    l32i.n  a5, a3, 0
    movi.n  a15, 0
    addx4   a6, a5, a2
    addi.n  a5, a5, 1
    loopgtz a5, 1f
    l32i.n  a7, a6, 0
    addi    a6, a6, -4
    bge     a7, a4, 2f
1:  movi.n  a5, -1
    s32i.n  a15, a3, 4
    s32i.n  a5, a3, 0
    movi.n  a2, 0
    retw.n

2:  sub     a6, a6, a2
    srai    a6, a6, 2
    l32r    a8, .Ls_const
    addi.n  a6, a6, 1               /* j */
    addi.n  a7, a4, -1
    s32i.n  a6, a3, 0
    s32i.n  a7, a1, 0
    s32i.n  a8, a1, 4
    addi.n  a9, a1, 4
    ee.vldbc.32 q1, a1              /* gn - 1 */
    ee.vldbc.32 q3, a9              /* 43 + 1 */
    addi.n  a5, a6, 4
    srli    a5, a5, 2               /* groups of 4 */
    ee.zero.q q2
    ee.zero.q q4
    ee.vld.128.ip q0, a2, 16
    ee.zero.q q5
    loop    a5, 3f
    ee.vcmp.gt.s32 q7, q0, q1
    ee.vsubs.s32.ld.incp q0, a2, q6, q0, q1
    ee.vadds.s32 q5, q5, q7
    ee.andq q6, q6, q7
    ee.vmax.s32 q7, q6, q3
    ee.vadds.s32 q4, q4, q6
    ee.vcmp.gt.s32 q6, q6, q3
    ee.vadds.s32 q4, q4, q7
    ee.vadds.s32 q2, q2, q6
3:  ee.vunzip.32 q5, q2
    ee.movi.32.a q4, a9, 0
    ee.movi.32.a q4, a10, 1
    ee.vadds.s32 q5, q5, q2
    ee.movi.32.a q4, a11, 2
    ee.movi.32.a q4, a12, 3
    add.n   a9, a9, a10             /* below 2^32 */
    add.n   a11, a11, a12
    movi.n  a13, 1
    slli    a13, a13, 30
    minu    a9, a9, a13             /* far above any budget */
    minu    a11, a11, a13
    add.n   a9, a9, a11
    ee.movi.32.a q5, a10, 0
    ee.movi.32.a q5, a11, 1
    ee.movi.32.a q5, a12, 2
    ee.movi.32.a q5, a13, 3
    add.n   a10, a10, a11           /* -(count of d >= 0) */
    add.n   a12, a12, a13
    add.n   a12, a12, a10
    neg     a12, a12
    s32i.n  a12, a3, 4
    slli    a5, a5, 2
    l32r    a11, .Ls_const + 4
    mull    a8, a8, a5
    l32r    a13, .Ls_const + 8
    mull    a10, a10, a11
    addi.n  a6, a6, 1
    mull    a6, a6, a13
    sub     a9, a9, a8
    sub     a9, a9, a10
    add.n   a2, a9, a6
    retw.n
    ENDFUNC lc3_s3_level_sum

/* ---- void lc3_s3_noise_mask(const int32_t *x, uint8_t *m, int groups, const int32_t *thr)
 * m[i] = 0xff where |x[i]| > *thr, else 0; 16 values per group */
    FUNC lc3_s3_noise_mask
    entry   a1, 32
    ee.zero.q q7
    ee.vldbc.32 q6, a5
    loopgtz a4, 1f
    ee.vld.128.ip q0, a2, 16
    ee.vld.128.ip q1, a2, 16
    ee.vsubs.s32 q4, q7, q0
    ee.vmax.s32 q0, q0, q4
    ee.vcmp.gt.s32 q0, q0, q6
    ee.vsubs.s32 q4, q7, q1
    ee.vmax.s32 q1, q1, q4
    ee.vld.128.ip q2, a2, 16
    ee.vcmp.gt.s32 q1, q1, q6
    ee.vld.128.ip q3, a2, 16
    ee.vsubs.s32 q4, q7, q2
    ee.vmax.s32 q2, q2, q4
    ee.vunzip.16 q0, q1
    ee.vcmp.gt.s32 q2, q2, q6
    ee.vsubs.s32 q4, q7, q3
    ee.vmax.s32 q3, q3, q4
    ee.vcmp.gt.s32 q3, q3, q6
    ee.vunzip.16 q2, q3
    ee.vunzip.8 q0, q2
    ee.vst.128.ip q0, a3, 16
1:  retw.n
    ENDFUNC lc3_s3_noise_mask

/* ---- void lc3_s3_noise_spread(uint8_t *m, int groups, int w)
 * m[i] |= m[i-1] | .. | m[i - 2 w], w = 2 or 3; the values before the first count as 0 */
    FUNC lc3_s3_noise_spread
    entry   a1, 32
    mov.n   a5, a2
    movi.n  a6, 15
    movi.n  a7, 14
    slli    a8, a4, 1
    movi.n  a9, 19
    sub     a8, a9, a8              /* 16 - (2 w - 3) */
    ee.zero.q q1
    ee.zero.q q2
    ee.zero.q q3
    loopgtz a3, 1f
    ee.vld.128.ip q0, a2, 16
    wur.sar_byte a6
    ee.src.q q4, q1, q0
    ee.orq  q1, q0, q0
    ee.orq  q0, q0, q4
    wur.sar_byte a7
    ee.src.q q4, q2, q0
    ee.orq  q2, q0, q0
    ee.orq  q0, q0, q4
    wur.sar_byte a8
    ee.src.q q4, q3, q0
    ee.orq  q3, q0, q0
    ee.orq  q0, q0, q4
    ee.vst.128.ip q0, a5, 16
1:  retw.n
    ENDFUNC lc3_s3_noise_spread

/* ---- int lc3_s3_noise_sum(const int32_t *x, const uint8_t *m, int groups, int32_t *sum)
 * Sums of |x[i]| where m[i] is 0, in 4 lanes that saturate; m has any alignment. Returns the count of such i. */
    .macro  noise4 qm
    ee.vld.128.ip q4, a2, 16
    nop.n
    ee.vsubs.s32 q5, q7, q4
    ee.vmax.s32 q4, q4, q5
    ee.andq q4, q4, \qm
    ee.vadds.s32 q6, q6, q4
    .endm
    FUNC lc3_s3_noise_sum
    entry   a1, 32
    ee.zero.q q7
    ee.zero.q q6
    ee.zero.accx
    loopgtz a4, 1f
    ee.ld.128.usar.ip q0, a3, 16
    ee.vld.128.ip q1, a3, 0
    nop.n
    ee.src.q q0, q0, q1
    ee.notq q0, q0
    ee.vmulas.s8.accx q0, q0        /* (-1)^2 for each */
    ee.orq  q1, q0, q0
    ee.vzip.8 q0, q1                /* the bytes to masks of 32 bits */
    ee.orq  q2, q1, q1
    ee.orq  q1, q0, q0
    ee.vzip.16 q0, q1
    ee.orq  q3, q2, q2
    ee.vzip.16 q2, q3
    noise4  q0
    noise4  q1
    noise4  q2
    noise4  q3
1:  ee.vst.128.ip q6, a5, 0
    rur.accx_0 a2
    retw.n
    ENDFUNC lc3_s3_noise_sum
