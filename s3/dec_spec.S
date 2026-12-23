/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Arithmetic decoder of the quantized spectrum, for the fast decoder on the ESP32-S3.
 *
 * int lc3_s3_spec_pairs(struct s3_spec *r)     (struct s3_spec: dec.c)
 *
 * Decodes r->n (> 0) pairs of coefficients. Returns 0, -1 (invalid bitstream) or 1 (the plain bits come to the start of
 * the buffer: the C code has to decode the frame).
 *
 * The products of the interval bound and the model are computed two at a time, so that no instruction waits for a
 * load or a multiplication, and the ones around the symbol found are its interval. The plain bits not read yet are
 * in `av` below a marker bit; at least two of them are there when a pair begins. The noise seed sum is kept times 16
 * in the MAC16 accumulator. */

#define R_LOW    0
#define R_RANGE  4
#define R_PFW    8
#define R_AV     12
#define R_PBW    16
#define R_X      20
#define R_I      24
#define R_STATE  28
#define R_SEED   32
#define R_N      36
#define R_INDEX  40
#define R_END    44
#define R_START  48
#define R_SKIP   52

/* stack: copies of the fields above that are read on the side paths, at 16 + field */
#define SP(f)    (16 + (f))
#define SP_ROW   0
#define SP_R     4
#define SP_SKIP  8
#define FRAME    96

#define LOW   a2
#define RANGE a3
#define PFW   a4
#define AV    a5
#define X     a6
#define I     a7
#define STATE a8
#define N     a9
#define INDEX a10
#define A     a11
#define B     a12
#define C     a13
#define D     a14
#define M     a15
#define ESC   INDEX     /* on the escape path: count of escapes */
#define UV    N         /* on the escape path: magnitudes, the first in the low half */

    .section .text.lc3_s3_spec_pairs, "ax", @progbits
    .literal_position
    .global lc3_s3_spec_pairs
    .type   lc3_s3_spec_pairs, @function
    .align  4

/* the two products of a step of the search: p1 = RANGE lows[s1], p2 = RANGE lows[s2] */
.macro  products p1, s1, p2, s2
    l16ui   \p1, M, 2*\s1
    l16ui   \p2, M, 2*\s2
    mull    \p1, RANGE, \p1
    mull    \p2, RANGE, \p2
.endm

/* add three bytes to the plain bits; p, t1..t3 are scratch */
.macro  refill p, t1, t2, t3
    l32i    \p, sp, SP(R_PBW)
    l32i    \t1, sp, SP(R_START)
    addi    \p, \p, -3
    bgeu    \p, \t1, .Lfill\@
    j       .Lbail
.Lfill\@:
    s32i    \p, sp, SP(R_PBW)
    l8ui    \t1, \p, 2
    l8ui    \t2, \p, 1
    l8ui    \t3, \p, 0
    slli    \t2, \t2, 8
    or      \t1, \t1, \t2
    slli    \t3, \t3, 16
    or      \t1, \t1, \t3
    movi    \t2, 1
    slli    \t2, \t2, 24
    add     \t1, \t1, \t2
    addi    \t1, \t1, -1            /* the new marker, minus the old one */
    nsau    \t2, AV
    movi    \t3, 31
    sub     \t2, \t3, \t2           /* count of bits in AV */
    ssl     \t2
    sll     \t1, \t1
    add     AV, AV, \t1
.endm

/* bring a byte to the arithmetic decoder */
.macro  shift_byte t
    slli    LOW, LOW, 8
    l32i    \t, sp, SP(R_END)
    slli    RANGE, RANGE, 8
    bgeu    PFW, \t, .Lend\@
    l8ui    \t, PFW, 0
    addi    PFW, PFW, 1
    or      LOW, LOW, \t
.Lend\@:
.endm

/* end of a pair */
.macro  next
    addi    N, N, -1
    extui   A, RANGE, 16, 8
    beqz    A, .Lrenorm
    bnez    N, .Lpair
    j       .Ldone
.endm

/* symbol a + 4 b without escape, of interval [lo, hi) */
.macro  leaf a, b, lo, hi
    sub     RANGE, \hi, \lo
    sub     LOW, LOW, \lo
    addi    STATE, STATE, 1+\a+\b
    movi    A, 16*\a
    .if \a
    mula.aa.ll A, I
    bbci    AV, 0, .La\@
    neg     A, A
.La\@:
    .endif
    s32i    A, X, 0
    addi    I, I, 1
    movi    B, 16*\b
    .if \b
    mula.aa.ll B, I
    .if \a
    bbci    AV, 1, .Lb\@
    .else
    bbci    AV, 0, .Lb\@
    .endif
    neg     B, B
.Lb\@:
    .endif
    s32i    B, X, 4
    addi    I, I, 1
    .if \a && \b
    srli    AV, AV, 2
    .else
    srli    AV, AV, 1
    .endif
    addi    X, X, 8
    next
.endm

/* symbol s after an escape */
.macro  leaf_esc s, lo, hi
    sub     RANGE, \hi, \lo
    sub     LOW, LOW, \lo
    movi    A, \s
    j       .Lesc_end
.endm

/* ---- Pair ends with no bit in RANGE above 16 ---- */
.Lrenorm:
    shift_byte A
    extui   A, RANGE, 16, 8
    beqz    A, .Lrenorm
    bnez    N, .Lpair
.Ldone:
    l32i    A, sp, SP_R
    s32i    LOW, A, R_LOW
    s32i    RANGE, A, R_RANGE
    s32i    PFW, A, R_PFW
    s32i    AV, A, R_AV
    l32i    B, sp, SP(R_PBW)
    s32i    X, A, R_X
    s32i    B, A, R_PBW
    s32i    I, A, R_I
    s32i    STATE, A, R_STATE
    rsr.acclo B
    s32i    B, A, R_SEED
    movi    a2, 0
    retw

.Lfail:
    movi    a2, -1
    retw
.Lbail:
    movi    a2, 1
    retw

/* ---- Entry ---- */
    .align  4
lc3_s3_spec_pairs:
    entry   sp, FRAME
    mov     A, a2
    s32i    A, sp, SP_R
    l32i    B, A, R_PBW
    l32i    C, A, R_END
    l32i    D, A, R_START
    l32i    M, A, R_SKIP
    s32i    B, sp, SP(R_PBW)
    s32i    C, sp, SP(R_END)
    s32i    D, sp, SP(R_START)
    s32i    M, sp, SP_SKIP
    l32i    INDEX, A, R_INDEX
    l32i    B, A, R_SEED
    movi    C, 0
    wsr.acclo B
    wsr.acchi C
    s32i    INDEX, sp, SP(R_INDEX)
    l32i    LOW, A, R_LOW
    l32i    RANGE, A, R_RANGE
    l32i    PFW, A, R_PFW
    l32i    AV, A, R_AV
    l32i    X, A, R_X
    l32i    I, A, R_I
    l32i    STATE, A, R_STATE
    l32i    N, A, R_N
    j       .Lpair

.Lrefill:
    refill  A, B, C, D

/* ---- A pair: model, then symbol 0 and escape ---- */
    .align  4
.Lpair:
    bltui   AV, 4, .Lrefill
    add     M, INDEX, STATE
    l8ui    M, M, 0
    movi    D, lc3_spectrum_rows_fx
    addx4   D, M, D
    l8ui    M, D, 0
    movi    C, lc3_spectrum_lows_fx
    addx8   M, M, M
    addx4   M, M, C                 /* rows of 36 bytes */
    l16ui   A, M, 2*1
    l16ui   B, M, 2*16
    extui   RANGE, RANGE, 10, 14
    mull    A, RANGE, A
    mull    B, RANGE, B
    extui   STATE, STATE, 0, 4
    slli    STATE, STATE, 4
    bgeu    LOW, A, .Lnonzero

    movi    C, 0
    s32i    C, X, 0
    addi    STATE, STATE, 1
    s32i    C, X, 4
    mov     RANGE, A
    addi    X, X, 8
    addi    I, I, 2
    next

/* ---- Search of the symbols 1 to 15 ---- */
.Lnonzero:
    sub     C, LOW, B
    bgez    C, .Lescape
    products C, 8, D, 4
    bgeu    LOW, C, .Lt8
    bgeu    LOW, D, .Lt4

    products B, 2, C, 3
    sub     M, LOW, B
    bgez    M, .Lt2
    leaf    1, 0, A, B
.Lt8:
    j       .Lt8_
.Lt4:
    products A, 6, B, 5
    bgeu    LOW, A, .Lt6
    bgeu    LOW, B, .Lt5
    leaf    0, 1, D, B
.Lt5:
    leaf    1, 1, B, A
.Lt6:
    l16ui   B, M, 2*7
    mull    B, RANGE, B
    bgeu    LOW, B, .Lt7
    leaf    2, 1, A, B
.Lt7:
    leaf    3, 1, B, C
.Lt2:
    bgeu    LOW, C, .Lt3
    leaf    2, 0, B, C
.Lt3:
    leaf    3, 0, C, D
.Lt8_:
    products D, 12, A, 10
    bgeu    LOW, D, .Lt12
    bgeu    LOW, A, .Lt10
    l16ui   D, M, 2*9
    mull    D, RANGE, D
    bgeu    LOW, D, .Lt9
    leaf    0, 2, C, D
.Lt12:
    j       .Lt12_
.Lt9:
    leaf    1, 2, D, A
.Lt10:
    l16ui   C, M, 2*11
    mull    C, RANGE, C
    bgeu    LOW, C, .Lt11
    leaf    2, 2, A, C
.Lt11:
    leaf    3, 2, C, D
.Lt12_:
    products A, 14, C, 13
    bgeu    LOW, A, .Lt14
    bgeu    LOW, C, .Lt13
    leaf    0, 3, D, C
.Lt13:
    leaf    1, 3, C, A
.Lt14:
    l16ui   C, M, 2*15
    mull    C, RANGE, C
    bgeu    LOW, C, .Lt15
    leaf    2, 3, A, C
.Lt15:
    leaf    3, 3, C, B

/* ---- Escape: symbol 16, of interval [B, 1024 RANGE) ---- */
.Lescape:
    s32i    N, sp, SP(R_N)
    s32i    D, sp, SP_ROW
    movi    ESC, 0
    movi    UV, 0
.Lesc:
    slli    C, RANGE, 10
    sub     A, LOW, C
    bgez    A, .Lfail_
    sub     LOW, LOW, B
    sub     RANGE, C, B
    extui   A, RANGE, 16, 8
    bnez    A, .Lesc_bits
.Lesc_shift:
    shift_byte A
    extui   A, RANGE, 16, 8
    beqz    A, .Lesc_shift

.Lesc_bits:                         /* a bit of each value, except at the first escape in LSB mode */
    l32i    A, sp, SP_SKIP
    bltui   AV, 4, .Lesc_refill
.Lesc_two:
    beq     A, ESC, .Lesc_model
    extui   A, AV, 1, 1
    slli    A, A, 16
    extui   B, AV, 0, 1
    or      A, A, B
    ssl     ESC
    sll     A, A
    or      UV, UV, A
    srli    AV, AV, 2

.Lesc_model:
    addi    ESC, ESC, 1
    l32i    D, sp, SP_ROW
    movi    A, 3
    min     A, A, ESC
    add     D, D, A
    l8ui    M, D, 0
    movi    C, lc3_spectrum_lows_fx
    addx8   M, M, M
    addx4   M, M, C
    l16ui   A, M, 2*1
    l16ui   B, M, 2*16
    extui   RANGE, RANGE, 10, 14
    mull    A, RANGE, A
    mull    B, RANGE, B
    movi    D, 0
    bltu    LOW, A, .Le0
    bltu    LOW, B, .Le1
    movi    A, 14
    bne     ESC, A, .Lesc_again
.Lfail_:
    j       .Lfail
.Lesc_again:
    j       .Lesc
.Lesc_refill:
    refill  A, B, C, D
    l32i    A, sp, SP_SKIP
    j       .Lesc_two
.Le0:
    leaf_esc 0, D, A
.Le1:
    products C, 8, D, 4
    bgeu    LOW, C, .Le8
    bgeu    LOW, D, .Le4
    products B, 2, C, 3
    bgeu    LOW, C, .Le3
    bgeu    LOW, B, .Le2
    leaf_esc 1, A, B
.Le2:
    leaf_esc 2, B, C
.Le3:
    leaf_esc 3, C, D
.Le4:
    products A, 6, B, 5
    bgeu    LOW, A, .Le6
    bgeu    LOW, B, .Le5
    leaf_esc 4, D, B
.Le5:
    leaf_esc 5, B, A
.Le6:
    l16ui   B, M, 2*7
    mull    B, RANGE, B
    bgeu    LOW, B, .Le7
    leaf_esc 6, A, B
.Le7:
    leaf_esc 7, B, C
.Le8:
    products D, 12, A, 10
    bgeu    LOW, D, .Le12
    bgeu    LOW, A, .Le10
    l16ui   D, M, 2*9
    mull    D, RANGE, D
    bgeu    LOW, D, .Le9
    leaf_esc 8, C, D
.Le9:
    leaf_esc 9, D, A
.Le10:
    l16ui   C, M, 2*11
    mull    C, RANGE, C
    bgeu    LOW, C, .Le11
    leaf_esc 10, A, C
.Le11:
    leaf_esc 11, C, D
.Le12:
    products A, 14, C, 13
    bgeu    LOW, A, .Le14
    bgeu    LOW, C, .Le13
    leaf_esc 12, D, C
.Le13:
    leaf_esc 13, C, A
.Le14:
    l16ui   C, M, 2*15
    mull    C, RANGE, C
    bgeu    LOW, C, .Le15
    leaf_esc 14, A, C
.Le15:
    leaf_esc 15, C, B

/* ---- Last symbol of a pair with escapes, in A ---- */
.Lesc_end:
    extui   B, A, 2, 2
    extui   A, A, 0, 2
    beqi    ESC, 1, .Lesc_st1
    addi    STATE, STATE, 12
    movi    C, 3
    min     C, C, ESC
    add     STATE, STATE, C
    j       .Lesc_st
.Lesc_st1:
    add     C, A, B
    addx2   STATE, C, STATE
    addi    STATE, STATE, 1
.Lesc_st:
    slli    B, B, 16
    or      A, A, B
    ssl     ESC
    sll     A, A
    or      UV, UV, A
    bgeui   AV, 4, .Lesc_sign
    refill  A, B, C, D
.Lesc_sign:
    extui   A, UV, 0, 16
    slli    D, I, 4
    extui   C, UV, 0, 15
    mula.aa.ll C, D
    slli    A, A, 4
    beqz    A, .Lesc_v
    bbci    AV, 0, .Lesc_up
    neg     A, A
.Lesc_up:
    srli    AV, AV, 1
.Lesc_v:
    extui   B, UV, 16, 16
    addi    D, D, 16
    extui   C, UV, 16, 15
    mula.aa.ll C, D
    slli    B, B, 4
    beqz    B, .Lesc_store
    bbci    AV, 0, .Lesc_vp
    neg     B, B
.Lesc_vp:
    srli    AV, AV, 1
.Lesc_store:
    s32i    A, X, 0
    s32i    B, X, 4
    l32i    N, sp, SP(R_N)
    l32i    INDEX, sp, SP(R_INDEX)
    addi    X, X, 8
    addi    I, I, 2
    next
    .size   lc3_s3_spec_pairs, . - lc3_s3_spec_pairs

/* ----------------------------------------------------------------------------
 * unsigned lc3_s3_spec_noise(int32_t *x, int n, int w, int s, unsigned seed, int *z)
 *
 * Over n > 0 coefficients: where 2 w zeros and one more end, put a noise value (s or -s) in the middle one.
 * *z: returns the zeros left before the next noise value (negative inside a run). Returns the seed. */

#undef  X
#undef  V
#define X     a2
#define CNT   a3
#define W     a4
#define S     a5
#define SEED  a6
#define Z     a8
#define LIM   a9
#define V     a10
#define MUL   a11
#define ADD   a12
#define NS    a13
#define T     a14

    .section .text.lc3_s3_spec_noise, "ax", @progbits
    .literal_position
    .global lc3_s3_spec_noise
    .type   lc3_s3_spec_noise, @function
    .align  4
lc3_s3_spec_noise:
    entry   sp, 32
    slli    LIM, W, 1
    slli    W, W, 2
    movi    MUL, 31821
    movi    ADD, 13849
    neg     NS, S
    mov     Z, LIM
    loop    CNT, .Lnoise_end
    l32i    V, X, 0
    addi    Z, Z, -1
    movnez  Z, LIM, V
    bltz    Z, .Lnoise
.Lnoise_next:
    addi    X, X, 4
.Lnoise_end:
    s32i    Z, a7, 0
    mov     a2, SEED
    retw
.Lnoise:
    mull    SEED, SEED, MUL
    sub     T, X, W
    add     SEED, SEED, ADD
    mov     V, S
    bbci    SEED, 15, .Lnoise_put
    mov     V, NS
.Lnoise_put:
    s32i    V, T, 0
    j       .Lnoise_next
    .size   lc3_s3_spec_noise, . - lc3_s3_spec_noise
