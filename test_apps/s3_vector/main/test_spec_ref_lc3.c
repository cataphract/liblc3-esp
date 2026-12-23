/* energy_fx() and apply_band_gains() of the C code of liblc3/src/lc3.c, without vector code, for test_spec.c. The public
 * names get a prefix, as this is a second copy of the file. */
#pragma GCC diagnostic ignored "-Warray-bounds"
#define LC3_PLUS 0
#define LC3_PLUS_HR 0
#undef LC3_S3_VECTOR
#define LC3_S3_VECTOR 0
#define lc3_fast_encode ref_fast_encode
#define lc3_fast_decode ref_fast_decode
#define lc3_hr_frame_samples ref_hr_frame_samples
#define lc3_frame_samples ref_frame_samples
#define lc3_hr_frame_bytes ref_hr_frame_bytes
#define lc3_frame_bytes ref_frame_bytes
#define lc3_hr_frame_block_bytes ref_hr_frame_block_bytes
#define lc3_frame_block_bytes ref_frame_block_bytes
#define lc3_frame_bock_bytes ref_frame_bock_bytes
#define lc3_hr_resolve_bitrate ref_hr_resolve_bitrate
#define lc3_resolve_bitrate ref_resolve_bitrate
#define lc3_hr_delay_samples ref_hr_delay_samples
#define lc3_delay_samples ref_delay_samples
#define lc3_hr_encoder_size ref_hr_encoder_size
#define lc3_encoder_size ref_encoder_size
#define lc3_hr_setup_encoder ref_hr_setup_encoder
#define lc3_setup_encoder ref_setup_encoder
#define lc3_encode ref_encode
#define lc3_hr_decoder_size ref_hr_decoder_size
#define lc3_decoder_size ref_decoder_size
#define lc3_hr_setup_decoder ref_hr_setup_decoder
#define lc3_setup_decoder ref_setup_decoder
#define lc3_decode ref_decode
#include "../../../liblc3/src/lc3.c"

uint32_t ref_energy_fx(enum lc3_dt dt, enum lc3_srate sr, const int32_t *x, uint64_t *Eb)
{
    return energy_fx(dt, sr, x, Eb);
}

int ref_apply_band_gains(enum lc3_dt dt, enum lc3_srate sr, const int32_t *gq, int32_t *X, uint32_t t_all)
{
    fast_t_all = t_all;
    return apply_band_gains(dt, sr, gq, X);
}
