/* The C code of liblc3/src/sns.c, without vector code and with other public names: the reference of test_spec.c. */
#define LC3_PLUS 0
#define LC3_PLUS_HR 0
#undef LC3_XTENSA_SIMD
#define LC3_XTENSA_SIMD 0
#define lc3_sns_analyze_fx ref_sns_analyze_fx
#define lc3_sns_synthesize_fx ref_sns_synthesize_fx
#define lc3_sns_analyze ref_sns_analyze
#define lc3_sns_synthesize ref_sns_synthesize
#define lc3_sns_get_nbits ref_sns_get_nbits
#define lc3_sns_put_data ref_sns_put_data
#define lc3_sns_get_data ref_sns_get_data
#include "../../../liblc3/src/sns.c"

#include "xt_enc_bands.h"

/* lc3_xt_sns_smooth() and lc3_xt_sns_levels() against the loops of scale_factors_fx() they replace, on 64 energies with
 * e[64] = e[63]. The coded data shows these values only after rounding. Returns the number of different values. */
int ref_sns_compare_levels(enum lc3_srate sr, const uint64_t *e)
{
    uint64_t s[64], sv[64], sum = 0, sum_v, s_max = 0;
    int32_t lv[64] __attribute__((aligned(16)));

    for (int i = 0; i < 64; i++) {
        s[i] = e[i > 0 ? i-1 : 0] + 2 * e[i] + e[i+1];
        s_max |= s[i];
    }

    int sh = fx_bitlen64(s_max) > 32 ? fx_bitlen64(s_max) - 32 : 0;
    int bad = lc3_xt_sns_smooth(e, sv) != (uint32_t)(s_max >> 32);
    lc3_xt_sns_levels(sv, lv, &(struct lc3_xt_sns_levels){ sh, sns_ratio_q30[sr], sns_tilt_q24[sr], log2_q24 }, &sum_v);

    uint32_t ge = 1 << 20;
    for (int i = 0; i < 64; i++) {
        sum += (uint64_t)(uint32_t)(s[i] >> sh) * (ge >> 8);
        ge = (uint32_t)(((uint64_t)ge * sns_ratio_q30[sr]) >> 30);
        int32_t v = s[i] ? log2_fx(s[i]) - (18 << 16) + ((i * sns_tilt_q24[sr] + (1 << 7)) >> 8) : INT32_MIN;
        bad += s[i] != sv[i] || v != lv[i];
    }

    return bad + (sum != sum_v);
}
