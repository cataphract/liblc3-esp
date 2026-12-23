/* The C code of liblc3/src/spec.c, without vector code and with other public names: the reference of test_spec.c. */
#define LC3_PLUS 0
#define LC3_PLUS_HR 0
#undef LC3_XTENSA_SIMD
#define LC3_XTENSA_SIMD 0
#define lc3_spec_analyze_fx_ready ref_spec_analyze_fx_ready
#define lc3_spec_analyze_fx ref_spec_analyze_fx
#define lc3_spec_encode_fx ref_spec_encode_fx
#define lc3_spec_put_side ref_spec_put_side
#define lc3_spec_get_side ref_spec_get_side
#define lc3_spec_decode_fx ref_spec_decode_fx
#define lc3_spec_gain_log2_fx ref_spec_gain_log2_fx
#define lc3_spec_analyze ref_spec_analyze
#define lc3_spec_encode ref_spec_encode
#define lc3_spec_decode ref_spec_decode
#include "../../../liblc3/src/spec.c"

#include "../../../xtensa/xt_enc_spec.h"

/* lc3_xt_noise() against its definition; the coded noise factor has 3 bits only. x: aligned to 16 bytes, 2^31 - 1 not
 * reached. Returns 1 for a difference; *large counts the sums left to the C code. */
int ref_spec_compare_noise(enum lc3_dt dt, const int32_t *x, int h, int g, int end, int bw_stop, int *large)
{
    int w = 1 + (dt >= LC3_DT_7M5) + (dt >= LC3_DT_10M), first = 6 * (1 + dt), ns = 0;
    uint32_t gm = fx_gm[g - FX_G_MIN];
    int gs = fx_gs[g - FX_G_MIN] + h;
    uint64_t sum = 0, sum_v;

    for (int c = first; c < bw_stop; c++) {
        bool zero = true;
        for (int i = c - w; i <= c + w && i < end; i++)
            zero = zero && ((uint64_t)(uint32_t)fx_abs(x[i]) * gm) >> gs < 10;
        if (zero)
            ns++, sum += (uint32_t)fx_abs(x[c]);
    }

    int v = lc3_xt_noise(x, gm, gs, first, w, end, bw_stop, &sum_v);
    *large += v < 0;

    return v < 0 ? sum < INT32_MAX : v != ns || sum_v != sum;
}
