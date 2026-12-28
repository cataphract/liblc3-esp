/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Set-up and search code around the kernels of xt_enc_spec.S. */
#include <string.h>
#include "xt_enc_spec.h"
#include "xt_enc_spec_asm.h"
#include "xt_offset.h"
#include "tables.h"
#include "tables_fx.h"

struct lc3_xt_quant {
    const int32_t *x;       /* spectrum, |x| < 2^31 - 1 */
    int32_t *q;             /* quantized values, Q4 */
    uint32_t gm;            /* q = mulhu(|x|, gm) >> shift */
    int shift;
    int32_t thr;            /* the smallest |x| with q >= 10 */
    int pairs[2];           /* pairs in each half of the spectrum */
    const uint8_t *index, (*rows)[4];
    const uint16_t (*bits)[17];
    int budget;             /* in 1/BIT bit */
    int lsb_mode;
    const int32_t *x_end;   /* returned: the end of the last pair in budget, the bits there (minus the budget), */
    int nbits_end;
    int nbits_lsb;          /* the LSB bits of all pairs, and up to where the budget was exceeded */
    int nbits_lsb_end;
};

struct lc3_xt_put {
    const int32_t *q;
    int pairs[2];
    const uint8_t *index, (*rows)[4];
    const uint16_t (*lows)[18];
    int lsb_mode;
};

AT(struct lc3_xt_quant, gm, QUANT_GM);
AT(struct lc3_xt_quant, pairs, QUANT_PAIRS0);
AT(struct lc3_xt_quant, bits, QUANT_BITS);
AT(struct lc3_xt_quant, x_end, QUANT_X_END);
AT(struct lc3_xt_quant, nbits_lsb_end, QUANT_LSB_END);
AT(struct lc3_xt_put, index, PUT_INDEX);
AT(struct lc3_xt_put, lsb_mode, PUT_LSB_MODE);
AT(lc3_bits_t, ac.low, BITS_LOW);
AT(lc3_bits_t, ac.range, BITS_RANGE);
AT(lc3_bits_t, ac.cache, BITS_CACHE);
AT(lc3_bits_t, ac.carry, BITS_CARRY);
AT(lc3_bits_t, ac.carry_count, BITS_CARRY_COUNT);
AT(lc3_bits_t, accu.v, BITS_ACCU_V);
AT(lc3_bits_t, accu.n, BITS_ACCU_N);
AT(lc3_bits_t, buffer.end, BITS_END);
AT(lc3_bits_t, buffer.p_fw, BITS_P_FW);
AT(lc3_bits_t, buffer.p_bw, BITS_P_BW);
AT(struct lc3_xt_level_sum, j, LEVEL_J);
AT(struct lc3_xt_level_sum, slope, LEVEL_SLOPE);
_Static_assert(sizeof(lc3_spectrum_bits[0]) == 34, "rows of lc3_spectrum_bits");      /* addressed as 2 (16 + 1) row */
_Static_assert(sizeof(lc3_spectrum_lows_fx[0]) == 36, "rows of lc3_spectrum_lows_fx");      /* 4 (8 + 1) row */
_Static_assert(sizeof(lc3_spectrum_rows_fx[0]) == 4, "rows of lc3_spectrum_rows_fx");
_Static_assert(sizeof(lc3_spectrum_index_fx[0][0]) == INDEX_HALF, "halves of lc3_spectrum_index_fx");

int32_t lc3_xt_quantize(struct lc3_xt_quant *p);   /* returns the bits minus the budget */
void lc3_xt_put_pairs(lc3_bits_t *bits, struct lc3_xt_put *p);

uint32_t lc3_xt_levels(const int32_t *x, int groups, int32_t *e, const uint16_t (*log2m)[2], int32_t k, int32_t *e_sum);
void lc3_xt_noise_mask(const int32_t *x, uint8_t *m, int groups, const int32_t *thr);
void lc3_xt_noise_spread(uint8_t *m, int groups, int w);
int lc3_xt_noise_sum(const int32_t *x, const uint8_t *m, int groups, int32_t *sum);

static uint32_t threshold(uint32_t gm, int shift);
static void split(int pairs[2], int ne, int n);

uint32_t lc3_xt_block_levels(int32_t *x, int ne, int h, int32_t *e, int32_t *e_sum)
{
    /* log2(1 + n/32) in Q16 and the step to the next */
    static const uint16_t log2m[32][2] = {
        { 0, 2909 }, { 2909, 2823 }, { 5732, 2741 }, { 8473, 2663 }, { 11136, 2591 }, { 13727, 2521 },
        { 16248, 2456 }, { 18704, 2394 }, { 21098, 2335 }, { 23433, 2278 }, { 25711, 2225 }, { 27936, 2173 },
        { 30109, 2125 }, { 32234, 2078 }, { 34312, 2034 }, { 36346, 1990 }, { 38336, 1950 }, { 40286, 1910 },
        { 42196, 1872 }, { 44068, 1836 }, { 45904, 1801 }, { 47705, 1767 }, { 49472, 1735 }, { 51207, 1704 },
        { 52911, 1673 }, { 54584, 1645 }, { 56229, 1616 }, { 57845, 1589 }, { 59434, 1563 }, { 60997, 1537 },
        { 62534, 1513 }, { 64047, 1489 },
    };

    int groups = (ne + 15) >> 4, pad = 16 * groups - ne;
    for (int i = 0; i < pad; i++)
        x[ne + i] = 0;

    uint32_t x_max = lc3_xt_levels(x, groups, e, log2m, 31 * DB_PER_BIT - DB_256 - h * DB_PER_BIT_X2, e_sum);
    *e_sum += (pad >> 2) * (100 << 12);
    for (int i = 0; i < pad >> 2; i++)
        e[(ne >> 2) + i] = INT32_MIN / 2;   /* below any gain: they share a vector with the last blocks */

    return x_max;
}

int lc3_xt_quantize_nbits(const int32_t *x, int32_t *q, int ne, uint32_t gm, int gs, bool high_rate, bool lsb_mode,
    int nbits_budget, int *n, bool *p_lsb_mode)
{
    /* q = (|x| gm) >> gs = mulhu(|x| << up, gm << 2) >> shift. The global gain is never below the one that limits the
     * quantized values (g_min), so q < 2^30, which gives |x| < 2^(gs+1) (gm >= 2^29): |x| << up stays below 2^31. */
    int up = gs < 30 ? 30 - gs : 0, shift = gs + up - 30;
    uint32_t t = threshold(gm << 2, shift);

    uint32_t t0 = (t + (1u << up) - 1) >> up;   /* the same on |x| */

    int ns = ne;
    while (ns > 0 && (uint32_t)(x[ns-1] < 0 ? -x[ns-1] : x[ns-1]) < t0)
        ns--;
    ns = (ns + 1) & ~1;

    if (up) {
        for (int i = 0; i < ns; i++)
            q[i] = (int32_t)((uint32_t)x[i] << up);
        x = q;
    }

    struct lc3_xt_quant p = {
        .x = x, .q = q, .gm = gm << 2, .shift = shift, .thr = (int32_t)t, .index = lc3_spectrum_index_fx[high_rate][0],
        .rows = (const uint8_t (*)[4])lc3_spectrum_rows_fx, .bits = lc3_spectrum_bits, .budget = nbits_budget * BIT, .lsb_mode = lsb_mode };
    split(p.pairs, ne, ns);

    int nbits = lc3_xt_quantize(&p) + p.budget;

    *n = p.x_end - x;
    *p_lsb_mode = lsb_mode && p.nbits_end + p.nbits_lsb_end * BIT > 0;

    return (nbits + p.nbits_lsb * BIT + BIT - 1) / BIT;
}

int lc3_xt_noise(const int32_t *x, uint32_t gm, int gs, int first, int w, int end, int bw_stop, uint64_t *sum)
{
    uint8_t m[LC3_MAX_NE + 32] LC3_SIMD_ALIGNED;    /* of x[16] .. */
    int32_t s[4] LC3_SIMD_ALIGNED;
    int up = gs < 30 ? 30 - gs : 0;
    int32_t thr = ((threshold(gm << 2, gs + up - 30) + (1u << up) - 1) >> up) - 1;
    int groups = (bw_stop - 1) >> 4;

    end = end > 16 ? end : 16;
    lc3_xt_noise_mask(x + 16, m, (end - 1) >> 4, &thr);
    memset(m + end - 16, 0, 16 * (groups + 2) - end);
    lc3_xt_noise_spread(m, groups + 1, w);

    /* m[c + w - 16] is 0 where x[c - w] .. x[c + w] are; leave out the centres below first and from bw_stop on */
    memset(m + w + bw_stop - 16, 0xff, 16 * (groups + 1) - bw_stop);
    memset(m + w, 0xff, first - 16);

    int ns = lc3_xt_noise_sum(x + 16, m + w, groups, s);
    *sum = (uint64_t)(uint32_t)s[0] + (uint32_t)s[1] + (uint32_t)s[2] + (uint32_t)s[3];

    return s[0] == INT32_MAX || s[1] == INT32_MAX || s[2] == INT32_MAX || s[3] == INT32_MAX ? -1 : ns;
}

void lc3_xt_put_quantized(lc3_bits_t *bits, const int32_t *q, int ne, int nq, bool high_rate, bool lsb_mode)
{
    struct lc3_xt_put p = {
        .q = q, .index = lc3_spectrum_index_fx[high_rate][0], .rows = (const uint8_t (*)[4])lc3_spectrum_rows_fx,
        .lows = lc3_spectrum_lows_fx, .lsb_mode = lsb_mode };
    split(p.pairs, ne, nq);

    lc3_xt_put_pairs(bits, &p);
}

/* ceil(10 2^(32 + shift) / gm), limited to 2^31 - 1, for gm >= 2^31: the smallest v with mulhu(v, gm) >> shift >= 10 */
static uint32_t threshold(uint32_t gm, int shift)
{
    if (shift > 27)
        return INT32_MAX;

    /* quotient of the high half of gm, then of the remainder; both are within a few units */
    uint32_t d = gm >> 16;
    uint64_t num = (uint64_t)10 << (32 + shift);
    uint32_t t = shift > 12 ? (0xa0000000 / d) << (shift - 12) : (0xa0000000 / d) >> (12 - shift);
    t += (int32_t)((int64_t)(num - (uint64_t)t * gm) >> 16) / (int32_t)d;

    int64_t r = (int64_t)((uint64_t)t * gm - num);
    for ( ; r < 0; r += gm)
        t++;
    for ( ; r >= gm; r -= gm)
        t--;

    return t < INT32_MAX ? t : INT32_MAX;
}

/* pairs of the first n coefficients in each half of the spectrum, as the loops over i < (ne + 2) / 2, i < ne */
static void split(int pairs[2], int ne, int n)
{
    int n0 = (((ne + 2) >> 1) + 1) >> 1;

    pairs[1] = (n + 1) >> 1;
    pairs[0] = pairs[1] < n0 ? pairs[1] : n0;
    pairs[1] -= pairs[0];
}
