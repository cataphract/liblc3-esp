/* Copyright 2026 cataphract. Licensed under the Apache License, Version 2.0. */
/* The fast decoder with the code of xtensa/dec*.S and xtensa/xt_dec.c against the C code of liblc3/src, which is compiled again
 * here under other names: kernels on random and extreme input, then whole streams with lost, damaged and random frames. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "esp_cpu.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LC3_PLUS 0
#define LC3_PLUS_HR 0
#define LC3_ENCODER 0
#define LC3_REFERENCE_PATHS 0

#define lc3_ac_read_renorm ref_lc3_ac_read_renorm
#define lc3_ac_write_renorm ref_lc3_ac_write_renorm
#define lc3_bwdet_get_bw ref_lc3_bwdet_get_bw
#define lc3_bwdet_get_nbits ref_lc3_bwdet_get_nbits
#define lc3_bwdet_put_bw ref_lc3_bwdet_put_bw
#define lc3_bwdet_run ref_lc3_bwdet_run
#define lc3_check_bits ref_lc3_check_bits
#define lc3_decode ref_lc3_decode
#define lc3_decoder_size ref_lc3_decoder_size
#define lc3_delay_samples ref_lc3_delay_samples
#define lc3_fast_decode ref_lc3_fast_decode
#define lc3_fast_encode ref_lc3_fast_encode
#define lc3_flush_bits ref_lc3_flush_bits
#define lc3_frame_bock_bytes ref_lc3_frame_bock_bytes
#define lc3_frame_bytes ref_lc3_frame_bytes
#define lc3_frame_samples ref_lc3_frame_samples
#define lc3_get_bits_generic ref_lc3_get_bits_generic
#define lc3_get_bits_left ref_lc3_get_bits_left
#define lc3_hr_decoder_size ref_lc3_hr_decoder_size
#define lc3_hr_delay_samples ref_lc3_hr_delay_samples
#define lc3_hr_frame_block_bytes ref_lc3_hr_frame_block_bytes
#define lc3_hr_frame_bytes ref_lc3_hr_frame_bytes
#define lc3_hr_frame_samples ref_lc3_hr_frame_samples
#define lc3_hr_resolve_bitrate ref_lc3_hr_resolve_bitrate
#define lc3_hr_setup_decoder ref_lc3_hr_setup_decoder
#define lc3_ltpf_analyse ref_lc3_ltpf_analyse
#define lc3_ltpf_analyse_fx ref_lc3_ltpf_analyse_fx
#define lc3_ltpf_disable ref_lc3_ltpf_disable
#define lc3_ltpf_get_data ref_lc3_ltpf_get_data
#define lc3_ltpf_get_nbits ref_lc3_ltpf_get_nbits
#define lc3_ltpf_null_gain ref_lc3_ltpf_null_gain
#define lc3_ltpf_put_data ref_lc3_ltpf_put_data
#define lc3_ltpf_synthesize ref_lc3_ltpf_synthesize
#define lc3_ltpf_synthesize_fx ref_lc3_ltpf_synthesize_fx
#define lc3_plc_reset ref_lc3_plc_reset
#define lc3_plc_suspend ref_lc3_plc_suspend
#define lc3_plc_synthesize ref_lc3_plc_synthesize
#define lc3_plc_synthesize_fx ref_lc3_plc_synthesize_fx
#define lc3_put_bits_generic ref_lc3_put_bits_generic
#define lc3_resolve_bitrate ref_lc3_resolve_bitrate
#define lc3_setup_bits ref_lc3_setup_bits
#define lc3_setup_decoder ref_lc3_setup_decoder
#define lc3_sns_analyze ref_lc3_sns_analyze
#define lc3_sns_analyze_fx ref_lc3_sns_analyze_fx
#define lc3_sns_get_data ref_lc3_sns_get_data
#define lc3_sns_get_nbits ref_lc3_sns_get_nbits
#define lc3_sns_put_data ref_lc3_sns_put_data
#define lc3_sns_synthesize ref_lc3_sns_synthesize
#define lc3_sns_synthesize_fx ref_lc3_sns_synthesize_fx
#define lc3_spec_analyze ref_lc3_spec_analyze
#define lc3_spec_analyze_fx ref_lc3_spec_analyze_fx
#define lc3_spec_analyze_fx_ready ref_lc3_spec_analyze_fx_ready
#define lc3_spec_decode ref_lc3_spec_decode
#define lc3_spec_decode_fx ref_lc3_spec_decode_fx
#define lc3_spec_encode ref_lc3_spec_encode
#define lc3_spec_encode_fx ref_lc3_spec_encode_fx
#define lc3_spec_gain_log2_fx ref_lc3_spec_gain_log2_fx
#define lc3_spec_get_side ref_lc3_spec_get_side
#define lc3_spec_put_side ref_lc3_spec_put_side
#define lc3_tns_analyze ref_lc3_tns_analyze
#define lc3_tns_analyze_fx ref_lc3_tns_analyze_fx
#define lc3_tns_get_data ref_lc3_tns_get_data
#define lc3_tns_get_nbits ref_lc3_tns_get_nbits
#define lc3_tns_put_data ref_lc3_tns_put_data
#define lc3_tns_synthesize ref_lc3_tns_synthesize
#define lc3_tns_synthesize_fx ref_lc3_tns_synthesize_fx
#include "ltpf.c"
#undef synthesize_fx
#define synthesize_fx dec_synthesize_fx
#define dot dec_dot
#include "bits.c"
#include "tns.c"
#include "sns.c"
#include "bwdet.c"
#include "plc.c"
#define quantize spec_quantize
#define unquantize spec_unquantize
#include "spec.c"
#include "lc3.c"
#undef quantize
#undef unquantize
#undef dot
#undef synthesize_fx
#undef lc3_ac_read_renorm
#undef lc3_ac_write_renorm
#undef lc3_bwdet_get_bw
#undef lc3_bwdet_get_nbits
#undef lc3_bwdet_put_bw
#undef lc3_bwdet_run
#undef lc3_check_bits
#undef lc3_decode
#undef lc3_decoder_size
#undef lc3_delay_samples
#undef lc3_fast_decode
#undef lc3_fast_encode
#undef lc3_flush_bits
#undef lc3_frame_bock_bytes
#undef lc3_frame_bytes
#undef lc3_frame_samples
#undef lc3_get_bits_generic
#undef lc3_get_bits_left
#undef lc3_hr_decoder_size
#undef lc3_hr_delay_samples
#undef lc3_hr_frame_block_bytes
#undef lc3_hr_frame_bytes
#undef lc3_hr_frame_samples
#undef lc3_hr_resolve_bitrate
#undef lc3_hr_setup_decoder
#undef lc3_ltpf_analyse
#undef lc3_ltpf_analyse_fx
#undef lc3_ltpf_disable
#undef lc3_ltpf_get_data
#undef lc3_ltpf_get_nbits
#undef lc3_ltpf_null_gain
#undef lc3_ltpf_put_data
#undef lc3_ltpf_synthesize
#undef lc3_ltpf_synthesize_fx
#undef lc3_plc_reset
#undef lc3_plc_suspend
#undef lc3_plc_synthesize
#undef lc3_plc_synthesize_fx
#undef lc3_put_bits_generic
#undef lc3_resolve_bitrate
#undef lc3_setup_bits
#undef lc3_setup_decoder
#undef lc3_sns_analyze
#undef lc3_sns_analyze_fx
#undef lc3_sns_get_data
#undef lc3_sns_get_nbits
#undef lc3_sns_put_data
#undef lc3_sns_synthesize
#undef lc3_sns_synthesize_fx
#undef lc3_spec_analyze
#undef lc3_spec_analyze_fx
#undef lc3_spec_analyze_fx_ready
#undef lc3_spec_decode
#undef lc3_spec_decode_fx
#undef lc3_spec_encode
#undef lc3_spec_encode_fx
#undef lc3_spec_gain_log2_fx
#undef lc3_spec_get_side
#undef lc3_spec_put_side
#undef lc3_tns_analyze
#undef lc3_tns_analyze_fx
#undef lc3_tns_get_data
#undef lc3_tns_get_nbits
#undef lc3_tns_put_data
#undef lc3_tns_synthesize
#undef lc3_tns_synthesize_fx

#include "lc3_fast.h"
#include "xt_dec.h"

/* the entry points of the library under test */
int lc3_decode(struct lc3_decoder *, const void *, int, enum lc3_pcm_format, void *, int);
struct lc3_decoder *lc3_setup_decoder(int, int, int, void *);
unsigned lc3_decoder_size(int, int);
int lc3_frame_samples(int, int);
void lc3_ltpf_synthesize_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    lc3_ltpf_synthesis_t *ltpf, const lc3_ltpf_data_t *data, const int32_t *xh, int32_t *x);
void lc3_tns_synthesize_fx(enum lc3_dt dt, enum lc3_bandwidth bw, const struct lc3_tns_data *data, int32_t *x);
void lc3_sns_synthesize_fx(enum lc3_dt dt, enum lc3_srate sr, const lc3_sns_data_t *data,
    int32_t g_log2, int8_t *n, int32_t *m);
int lc3_spec_decode_fx(lc3_bits_t *bits, enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw,
    int nbytes, const lc3_spec_side_t *side, int32_t *x);

static uint32_t seed = 1;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }

/* random value of a random magnitude below 2^bits, sometimes an extreme one */
static int32_t rval(int bits)
{
    uint32_t r = rnd();
    if ((r & 63) == 0)
        return bits >= 31 ? (r & 64 ? INT32_MAX : INT32_MIN) : (r & 64 ? 1 : -1) * ((1 << bits) - 1);
    return (int32_t)rnd() >> (32 - (bits >= 31 ? 32 : 1 + (r >> 8) % bits));
}

static uint32_t cyc[2];
#define TIME(k, call) do { uint32_t t_ = esp_cpu_get_cycle_count(); call; cyc[k] += esp_cpu_get_cycle_count() - t_; } while (0)
#define REPORT(name, count, bad) (printf("  %-34s C %7lu  kernel %7lu cycles  %d differences\n", name, \
    (unsigned long)(cyc[0] / (count)), (unsigned long)(cyc[1] / (count)), bad), cyc[0] = cyc[1] = 0)

static const int rates[] = { 8000, 16000, 24000, 32000, 48000 };
static const enum lc3_srate srs[] = { LC3_SRATE_8K, LC3_SRATE_16K, LC3_SRATE_24K, LC3_SRATE_32K, LC3_SRATE_48K };
static const enum lc3_dt dts[] = { LC3_DT_7M5, LC3_DT_10M };

/* guarded buffers: a write outside is a difference */
static int32_t in[2200], out[2][2200];

static int test_ltpf(void)
{
    int bad = 0;
    lc3_ltpf_synthesis_t st[2];

    for (int d = 0; d < 2; d++) for (int s = 0; s < 5; s++) {
        int ns = lc3_ns(dts[d], srs[s]), nh = lc3_nh(dts[d], srs[s]), b0 = bad;
        memset(st, 0, sizeof st);
        for (int off = 0; off < 2; off++)
            memset(out[off], 0, sizeof out[off]);

        /* frames through the ring of the decoder: on, off, new pitch, same pitch */
        int pos = nh, count = 200, bits = 26, al = 0;
        lc3_ltpf_data_t data = { 0 };
        for (int f = 0; f < count; f++) {
            if (f % 40 == 0) {
                memset(st, 0, sizeof st);
                bits = f == 80 || f == 120 ? 31 : f == 160 ? 30 : 26;
                al = (f / 40) & 3;
                for (int k = 0; k < 2200; k++)
                    out[0][k] = out[1][k] = rval(bits);
            }
            for (int k = 0; k < ns; k++)
                out[0][al + pos + k] = out[1][al + pos + k] = rval(bits);
            if (rnd() % 3)
                data.pitch_index = rnd() % 8 ? rnd() % 512 : (rnd() & 1) * 511;
            data.active = rnd() % 4 != 0;
            const lc3_ltpf_data_t *dp = rnd() % 8 ? &data : NULL;
            int nbytes = 20 + rnd() % 100;
            TIME(0, ref_lc3_ltpf_synthesize_fx(dts[d], srs[s], nbytes, &st[0], dp, out[0] + al, out[0] + al + pos));
            TIME(1, lc3_ltpf_synthesize_fx(dts[d], srs[s], nbytes, &st[1], dp, out[1] + al, out[1] + al + pos));
            bad += memcmp(out[0], out[1], sizeof out[0]) != 0 || memcmp(&st[0], &st[1], sizeof st[0]) != 0;
            pos = pos < nh ? pos + ns : 0;
        }
        char name[40];
        snprintf(name, sizeof name, "LTPF %d Hz %s ms", rates[s], d ? "10" : "7.5");
        REPORT(name, count, bad - b0);
        vTaskDelay(1);
    }
    return bad;
}

static int test_shape(void)
{
    int bad = 0;
    for (int d = 0; d < 2; d++) for (int s = 0; s < 5; s++) {
        int nb = lc3_num_bands[dts[d]][srs[s]], b0 = bad, count = 300;
        const int *lim = lc3_band_lim[dts[d]][srs[s]];
        for (int f = 0; f < count; f++) {
            int8_t n[LC3_MAX_BANDS];
            int32_t m[LC3_MAX_BANDS];
            int top = 1 + rnd() % 31, spread = 1 + rnd() % 60, al = f & 3, e[2];
            for (int k = 0; k < 420; k++)
                in[k] = f % 10 == 0 ? 0 : rnd() % 4 ? rval(top) : 0;
            if (f % 10 == 1)            /* a single peak */
                memset(in, 0, sizeof in), in[al + rnd() % lim[nb]] = rval(top);
            for (int b = 0; b < nb; b++) {
                n[b] = f % 7 == 0 ? (int8_t)rnd() : (int)(rnd() % spread) - spread / 2;
                m[b] = (1 << 29) + rnd() % ((1 << 29) + 1);
                if (rnd() % 16 == 0)
                    m[b] = rnd() & 1 ? 1 << 29 : 1 << 30;
            }
            int s0 = f % 3 ? 0 : (int)(rnd() % 30) - 8;
            memset(out, 0x55, sizeof out);
            TIME(0, e[0] = shape_fx(dts[d], srs[s], in + al, s0, n, m, out[0] + 2 + al));
            TIME(1, e[1] = lc3_xt_shape(nb, lim, in + al, s0, n, m, out[1] + 2 + al));
            bad += e[0] != e[1] || memcmp(out[0], out[1], sizeof out[0]) != 0;
        }
        char name[40];
        snprintf(name, sizeof name, "shape %d Hz %s ms", rates[s], d ? "10" : "7.5");
        REPORT(name, count, bad - b0);
        vTaskDelay(1);
    }
    return bad;
}

static int test_tns(void)
{
    int bad = 0, count = 800;
    for (int f = 0; f < count; f++) {
        lc3_tns_data_t data = { .rc_order = { f % 9, rnd() % 9 } };
        for (int k = 0; k < 16; k++)
            data.rc[k >> 3][k & 7] = f % 16 == 0 ? (rnd() & 1 ? 8 : -8) : (int)(rnd() % 17) - 8;
        int bits = f % 7 ? 24 : 31, al = f & 3;
        memset(out, 0x55, sizeof out);
        for (int k = 0; k < 400; k++)
            out[0][al + k] = out[1][al + k] = rval(bits);
        enum lc3_dt dt = dts[rnd() & 1];
        enum lc3_bandwidth bw = rnd() % 5;
        TIME(0, ref_lc3_tns_synthesize_fx(dt, bw, &data, out[0] + al));
        TIME(1, lc3_tns_synthesize_fx(dt, bw, &data, out[1] + al));
        bad += memcmp(out[0], out[1], sizeof out[0]) != 0;
    }
    REPORT("TNS", count, bad);
    return bad;
}

static int test_sns(void)
{
    int bad = 0, count = 2000;
    for (int f = 0; f < count; f++) {
        lc3_sns_data_t data = { .lfcb = rnd() & 31, .hfcb = rnd() & 31, .shape = f & 3, .ls_a = rnd() & 1, .ls_b = rnd() & 1 };
        data.gain = rnd() % lc3_sns_vq_gains[data.shape].count;
        data.idx_a = rnd() % 15158272;
        data.idx_b = rnd() % 6;
        if (data.shape < 2)
            data.idx_a = rnd() % 2390004;
        int8_t n[2][LC3_MAX_BANDS + 4];
        int32_t m[2][LC3_MAX_BANDS + 4], g = f % 8 ? (int32_t)(rnd() % (60 << 19)) - (30 << 19) : rval(30);
        enum lc3_dt dt = dts[rnd() & 1];
        enum lc3_srate sr = srs[rnd() % 5];
        memset(n, 0x55, sizeof n), memset(m, 0x55, sizeof m);
        TIME(0, ref_lc3_sns_synthesize_fx(dt, sr, &data, g, n[0], m[0]));
        TIME(1, lc3_sns_synthesize_fx(dt, sr, &data, g, n[1], m[1]));
        bad += memcmp(n[0], n[1], sizeof n[0]) != 0 || memcmp(m[0], m[1], sizeof m[0]) != 0;
    }
    REPORT("SNS", count, bad);
    return bad;
}

/* the spectrum of random bitstreams, of all sizes and with few and many zeros: errors and the end of the buffer included */
static int test_spec(void)
{
    int bad = 0, valid = 0, count = 6000;
    static uint8_t buf[404];
    for (int f = 0; f < count; f++) {
        enum lc3_dt dt = dts[rnd() & 1];
        int s = rnd() % 5, ne = lc3_ne(dt, srs[s]), ret[2], nbytes = 20 + rnd() % (f & 1 ? 100 : 381);
        lc3_spec_side_t side = { .g_idx = rnd() & 255, .nq = 2 * (1 + rnd() % (ne / 2)), .lsb_mode = rnd() & 1 };
        lc3_bits_t bits[2];
        for (int k = 0; k < nbytes; k++)
            buf[k] = f % 5 == 0 ? 0xff : f % 5 == 1 && k < 40 ? rnd() & 7 : rnd();
        memset(out, 0x55, sizeof out);
        ref_lc3_setup_bits(&bits[0], LC3_BITS_MODE_READ, buf, nbytes);
        int skip = rnd() % 60;
        for (int k = 0; k < skip; k++)
            lc3_get_bits(&bits[0], 1);
        bits[1] = bits[0];
        enum lc3_bandwidth bw = rnd() % (s + 1);
        TIME(0, ret[0] = ref_lc3_spec_decode_fx(&bits[0], dt, srs[s], bw, nbytes, &side, out[0] + (f & 3)));
        TIME(1, ret[1] = lc3_spec_decode_fx(&bits[1], dt, srs[s], bw, nbytes, &side, out[1] + (f & 3)));
        int r0 = ret[0] < 0 || ref_lc3_check_bits(&bits[0]) < 0, r1 = ret[1] < 0 || ref_lc3_check_bits(&bits[1]) < 0;
        valid += !r0;
        /* a refused frame is concealed: its spectrum is not used */
        bad += r0 != r1 || (!r0 && (memcmp(out[0], out[1], sizeof out[0]) != 0 ||
            ref_lc3_get_bits_left(&bits[0]) != ref_lc3_get_bits_left(&bits[1])));
        if (f % 500 == 0)
            vTaskDelay(1);
    }
    printf("  spectrum: %d of %d random frames valid\n", valid, count);
    REPORT("spectrum, random bits", count, bad);
    return bad;
}

static int test_store(void)
{
    int bad = 0;
    static struct { struct lc3_decoder d; float x[1000]; } dec;
    for (int d = 0; d < 2; d++) for (int s = 0; s < 5; s++) for (int f = 0; f < 40; f++) {
        dec.d = (struct lc3_decoder){ .dt = dts[d], .sr = srs[s], .sr_pcm = srs[s], .xs_off = f & 3 };
        int stride = 1 + (f >> 2) % 3, bits = f % 5 ? 26 : 31;
        for (int k = 0; k < 490; k++)
            ((dec_i32a *)dec.d.x)[k] = rval(bits);
        memset(out, 0x55, sizeof out);
        TIME(0, store_s16_fx(&dec.d, (int16_t *)out[0] + 3 + (f & 1), stride));
        TIME(1, lc3_xt_store_s16((int32_t *)dec.d.x + (f & 3), lc3_ns(dts[d], srs[s]), (int16_t *)out[1] + 3 + (f & 1), stride));
        bad += memcmp(out[0], out[1], sizeof out[0]) != 0;
    }
    REPORT("PCM 16 bits", 400, bad);
    return bad;
}

/* whole streams: tones with a gliding pitch, noise, silence, full scale; lost, damaged and random frames */
static int test_streams(void)
{
    static const int sizes[] = { 20, 40, 60, 100, 155, 400 };
    int bad = 0, frames = 0, ltpf = 0, refused = 0;
    static int16_t pcm[2][480 * 2 + 8];
    static uint8_t bs[400];

    for (int d = 0; d < 2; d++) for (int s = 0; s < 5; s++) for (int z = 0; z < 6; z++) {
        int dt_us = d ? 10000 : 7500, sr = rates[s], ns = lc3_frame_samples(dt_us, sr), nb = sizes[z];
        lc3_encoder_t enc = lc3_setup_encoder(dt_us, sr, 0, malloc(lc3_encoder_size(dt_us, sr)));
        void *me = enc;
        struct lc3_decoder *a = ref_lc3_setup_decoder(dt_us, sr, 0, malloc(lc3_decoder_size(dt_us, sr)));
        struct lc3_decoder *b = lc3_setup_decoder(dt_us, sr, 0, malloc(lc3_decoder_size(dt_us, sr)));
        float ph = 0;
        if (!enc || !a || !b) {
            printf("  setup failed\n");
            return 1;
        }
        for (int f = 0; f < 120; f++) {
            int kind = f / 30;
            for (int i = 0; i < ns; i++) {
                float v = 0;
                ph += 6.2831853f * (120 + 60 * sinf(f * 0.07f)) / sr;
                if (ph > 6.2831853f)
                    ph -= 6.2831853f;
                if (kind != 2)
                    v = kind == 3 ? (sinf(ph) > 0 ? 32767 : -32768) : 9000 * sinf(ph) + 5000 * sinf(3 * ph) + 3000 * sinf(7 * ph);
                if (kind == 1)
                    v = v * 0.2f + (int)(rnd() % 12000) - 6000;
                pcm[0][i] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
            }
            lc3_encode(enc, LC3_PCM_FORMAT_S16, pcm[0], 1, nb, bs);
            int r = rnd() % 32;
            if (r == 1)
                for (int k = 0; k < 3; k++)
                    bs[rnd() % nb] ^= 1 << (rnd() & 7);
            if (r == 2)
                for (int k = 0; k < nb; k++)
                    bs[k] = rnd();
            const void *p = r == 0 || (f % 60) >= 48 ? NULL : bs;   /* single losses and a run of 12 */
            int ra, rb, stride = 1 + (z & 1);
            memset(pcm, 0x55, sizeof pcm);
            TIME(0, ra = ref_lc3_decode(a, p, nb, LC3_PCM_FORMAT_S16, pcm[0], stride));
            TIME(1, rb = lc3_decode(b, p, nb, LC3_PCM_FORMAT_S16, pcm[1], stride));
            bad += ra != rb || memcmp(pcm[0], pcm[1], sizeof pcm[0]) != 0;
            bad += memcmp(a->x + a->xh_off, b->x + b->xh_off, (a->xg_off - a->xh_off) * 4) != 0;
            frames++;
            ltpf += a->ltpf.active;
            refused += p && ra;
        }
        free(me);
        free(a);
        free(b);
        vTaskDelay(1);
    }
    printf("  streams: %d frames, %d with LTPF, %d refused\n", frames, ltpf, refused);
    REPORT("whole decoder", frames, bad);
    return bad;
}

int test_dec(void)
{
    seed = 1;
    lc3_fast_encode = lc3_fast_decode = 1;
    ref_lc3_fast_decode = 1;
    return test_ltpf() + test_shape() + test_tns() + test_sns() + test_spec() + test_store() + test_streams();
}
