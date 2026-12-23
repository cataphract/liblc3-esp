/* The vector code of the TNS and LTPF analysis and of the attack detector against the C code, which is compiled here a
 * second time from its source files with LC3_XTENSA_SIMD 0 and other names. */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "esp_cpu.h"
#include "esp_heap_caps.h"

#undef LC3_XTENSA_SIMD
#define LC3_XTENSA_SIMD 0
#undef LC3_DECODER
#define LC3_DECODER 1

#define lc3_tns_analyze ref_tns_analyze
#define lc3_tns_synthesize ref_tns_synthesize
#define lc3_tns_get_nbits ref_tns_get_nbits
#define lc3_tns_put_data ref_tns_put_data
#define lc3_tns_get_data ref_tns_get_data
#define lc3_tns_synthesize_fx ref_tns_synthesize_fx
#define lc3_tns_analyze_fx ref_tns_analyze_fx
#define dot tns_dot
#include "../../../liblc3/src/tns.c"
#undef dot
#undef lc3_tns_analyze_fx
void lc3_tns_analyze_fx(enum lc3_dt dt, enum lc3_bandwidth bw, bool nn_flag, int nbytes, struct lc3_tns_data *data, int32_t *x);

#define lc3_attdet_run ref_attdet_run
#define lc3_attdet_run_fx ref_attdet_run_fx
#include "../../../liblc3/src/attdet.c"
#undef lc3_attdet_run_fx
bool lc3_attdet_run_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes,
    struct lc3_attdet_analysis *attdet, const int16_t *h, const int16_t *x, int stride);

#define lc3_ltpf_analyse ref_ltpf_analyse
#define lc3_ltpf_synthesize ref_ltpf_synthesize
#define lc3_ltpf_synthesize_fx ref_ltpf_synthesize_fx
#define lc3_ltpf_null_gain ref_ltpf_null_gain
#define lc3_ltpf_disable ref_ltpf_disable
#define lc3_ltpf_get_nbits ref_ltpf_get_nbits
#define lc3_ltpf_put_data ref_ltpf_put_data
#define lc3_ltpf_get_data ref_ltpf_get_data
#define lc3_ltpf_analyse_fx ref_ltpf_analyse_fx
#include "../../../liblc3/src/ltpf.c"
#undef lc3_ltpf_analyse_fx
bool lc3_ltpf_analyse_fx(enum lc3_dt dt, enum lc3_srate sr, struct lc3_ltpf_analysis_fx *ltpf,
    const int16_t *x, struct lc3_ltpf_data *data, int16_t *work);

#include "xt_enc_tns_ltpf.h"

static uint32_t rnd_state;
static int16_t *a16, *b16, *c16, *d16;      /* 2048 values each, aligned on 16 bytes */
static int32_t *a32, *b32;                  /* 1024 values each, the same memory */
static int bad;

static uint32_t rnd(void);
static void fill16(int16_t *x, int n, int kind);
static void fill32(int32_t *x, int n, int bits, int kind);
static void check(const char *what, bool ok, int p0, int p1, int p2);
static void test_correlate(void);
static void test_resample_12k8(void);
static void test_ltpf_steps(void);
static void test_magnitude(void);
static void test_autocorr(void);
static void test_reflection(void);
static void test_forward_filtering(void);
static void test_attdet(void);
static void test_tns_frame(void);
static void test_ltpf_frame(void);

/* the least cycles of 6 runs: with the code in the cache, without interrupts */
#define CYCLES(code) ({ \
    uint32_t c_ = UINT32_MAX; \
    for (int i_ = 0; i_ < 6; i_++) { \
        uint32_t t_ = esp_cpu_get_cycle_count(); { code; } __asm__ volatile("" ::: "memory"); t_ = esp_cpu_get_cycle_count() - t_; if (t_ < c_) c_ = t_; } \
    (unsigned)c_; })
#define TIMES(what, c, v)   printf("  %-44s C %6u  vector %6u cycles\n", what, CYCLES(c), CYCLES(v))

int test_tns_ltpf(void)
{
    bad = 0;
    rnd_state = 1;
    a16 = heap_caps_aligned_alloc(16, 4096, MALLOC_CAP_INTERNAL);
    b16 = heap_caps_aligned_alloc(16, 4096, MALLOC_CAP_INTERNAL);
    c16 = heap_caps_aligned_alloc(16, 4096, MALLOC_CAP_INTERNAL);
    d16 = heap_caps_aligned_alloc(16, 4096, MALLOC_CAP_INTERNAL);
    if (!a16 || !b16 || !c16 || !d16)
        return 1;
    a32 = (int32_t *)a16, b32 = (int32_t *)b16;

    test_correlate();
    test_resample_12k8();
    test_ltpf_steps();
    test_magnitude();
    test_autocorr();
    test_reflection();
    test_forward_filtering();
    test_attdet();
    test_tns_frame();
    test_ltpf_frame();

    heap_caps_free(a16), heap_caps_free(b16), heap_caps_free(c16), heap_caps_free(d16);
    return bad;
}

static uint32_t rnd(void)
{
    rnd_state = rnd_state * 1664525 + 1013904223;
    return rnd_state ^ (rnd_state >> 15);
}

/* kind 0: random, 1: only the extreme values, 2: all -32768, 3: all 32767, else: random, small */
static void fill16(int16_t *x, int n, int kind)
{
    for (int i = 0; i < n; i++)
        x[i] = kind == 0 ? (int16_t)rnd() : kind == 1 ? ((rnd() & 16) ? 32767 : -32768) :
            kind == 2 ? -32768 : kind == 3 ? 32767 : (int16_t)rnd() >> (kind & 15);
}

/* values within 2^bits; kind 0: random, 1: only the extreme values, 2: the lowest, 3: the highest, 4: sparse, 5: tonal */
static void fill32(int32_t *x, int n, int bits, int kind)
{
    int32_t hi = (int32_t)((1u << bits) - 1), lo = ~hi, prev = 0;
    for (int i = 0; i < n; i++) {
        int32_t r = (int32_t)rnd() >> (31 - bits);
        prev = (prev >> 1) + (prev >> 2) + (prev >> 3) + (r >> 3);
        x[i] = kind == 0 ? r : kind == 1 ? ((rnd() & 16) ? hi : lo) : kind == 2 ? lo : kind == 3 ? hi :
            kind == 4 ? ((rnd() & 0x700) ? 0 : r) : prev;
    }
}

static void check(const char *what, bool ok, int p0, int p1, int p2)
{
    if (!ok && ++bad <= 20)
        printf("  DIFFERS: %s (%d %d %d)\n", what, p0, p1, p2);
}

static void test_correlate(void)
{
    static const int ns[] = { 48, 64, 96, 128 };
    int32_t y[100], z[100];

    for (int k = 0; k < 4*8*6; k++) {
        int n = ns[k & 3], o = (k >> 2) & 7, nc = 1 + rnd() % 98;
        fill16(a16, 1024, k >> 5);
        if ((k >> 5) == 4)
            fill16(a16, 1024, 0), memset(a16 + 512, 0, 256);
        const int16_t *x = a16 + 512 + o, *b = x - rnd() % 200;

        int16_t t[128 + 16] LC3_SIMD_ALIGNED;
        lc3_xt_correlate(t, b, xt_ltpf_align(x, t, n), z, nc, -2);
        correlate_fx(x, b, n, y, nc);
        check("correlate", !memcmp(y, z, nc * 4), n, o, nc);
        check("energy", lc3_xt_energy(x, n >> 3) == dot_fx(x, x, n), n, o, k);

        memcpy(b16, x, n * 2), memcpy(b16 + 128, b, n * 2);
        dot3_fx(b16, b16 + 128, n, y);
        lc3_xt_correlate(b16, b16 + 128, n >> 5, z, 1, 0);
        check("dot", n & 31 || y[0] == z[0], n, o, k);
    }

    int16_t t[128 + 16] LC3_SIMD_ALIGNED;
    TIMES("correlation, 98 lags of 64", correlate_fx(a16 + 512, a16 + 495, 64, y, 98),
        lc3_xt_correlate(t, a16 + 495, xt_ltpf_align(a16 + 512, t, 64), z, 98, -2));
    TIMES("correlation, 17 lags of 128", correlate_fx(a16 + 512, a16 + 412, 128, y, 17),
        lc3_xt_correlate(t, a16 + 412, xt_ltpf_align(a16 + 512, t, 128), z, 17, -2));
    TIMES("energy of 64", y[0] = dot_fx(a16 + 5, a16 + 5, 64), z[0] = lc3_xt_energy(a16 + 5, 8));
}

static const struct { const int16_t *h; int w, log2_p, step, ns; } rs[] = {
    [LC3_SRATE_8K ] = { h_8k_12k8_q15,  10, 3,  5,  80 },
    [LC3_SRATE_16K] = { h_16k_12k8_q15, 20, 2,  5, 160 },
    [LC3_SRATE_24K] = { h_24k_12k8_q15, 30, 3, 15, 240 },
    [LC3_SRATE_32K] = { h_32k_12k8_q15, 40, 1,  5, 320 },
    [LC3_SRATE_48K] = { h_48k_12k8_q15, 60, 2, 15, 480 },
};

static void test_resample_12k8(void)
{
    for (int k = 0; k < 5*8*8; k++) {
        int sr = k % 5, o = (k / 5) & 7, kind = k / 40;
        int n = rnd() & 4 ? 96 : 128;
        static struct lc3_ltpf_hp50_state s, v;
        if (!(k & 15))
            s = v = (struct lc3_ltpf_hp50_state){ 0 };

        fill16(a16, 640, kind);
        const int16_t *x = a16 + 64 + o;
        resample_12k8_fx(sr, &s, x, b16, n);
        xt_ltpf_resample_12k8(rs[sr].h, rs[sr].w, rs[sr].log2_p, rs[sr].step, (int64_t *)&v, x - (rs[sr].w - 1), c16, n, d16);
        check("resample_12k8", !memcmp(b16, c16, n * 2) && !memcmp(&s, &v, sizeof(s)), sr, o, kind);
    }

    struct lc3_ltpf_hp50_state s = { 0 };
    for (int sr = 0; sr < 5; sr++) {
        char what[40];
        sprintf(what, "resampling to 12.8 kHz, rate %d", sr);
        TIMES(what, resample_12k8_fx(sr, &s, a16 + 64, b16, 128),
            xt_ltpf_resample_12k8(rs[sr].h, rs[sr].w, rs[sr].log2_p, rs[sr].step, (int64_t *)&s, a16 + 64 - (rs[sr].w - 1), c16, 128, d16));
    }
}

static void test_ltpf_steps(void)
{
    static const int16_t c[4] __attribute__((aligned(8))) = { 8105, 15424, 18477 };

    for (int k = 0; k < 8*8*8; k++) {
        int o = k & 7, kind = (k >> 3) & 7, n = rnd() & 4 ? 178 : 162;

        fill16(a16, 1024, kind);
        uint32_t t = resample_6k4_fx(a16 + 16 + o, b16, n);
        lc3_xt_resample_6k4(a16 + 13 + o, c16, (n + 7) >> 3, c);
        uint32_t u = lc3_xt_magnitude_s16(c16, n);
        check("resample_6k4", !memcmp(b16, c16, n * 2), o, kind, n);
        check("magnitude 6k4", t ? u && __builtin_clz(t) == __builtin_clz(u) : !u, o, kind, n);

        /* the samples around the n ones may change, up to a multiple of 8 */
        n = rnd() & 4 ? 232 + 129 : 232 + 97;
        memcpy(b16, a16, 1024), memcpy(c16, a16, 1024);
        int nbits = 11 + (rnd() >> 7 & 1);
        scale_down_fx(b16 + 8 + o, n, nbits);
        xt_ltpf_shift_down(c16 + 8 + o, n, lc3_xt_magnitude_s16(c16 + 8 + o, n), nbits);
        check("scale_down", !memcmp(b16 + 8 + o, c16 + 8 + o, n * 2), o, kind, nbits);
        check("scale_down, around", !memcmp(a16, c16, 16) && !memcmp(a16 + 8*((8 + o + n + 7)/8), c16 + 8*((8 + o + n + 7)/8), 64), o, kind, n);

        /* 11 bits and the sign, with the extreme values */
        for (int i = 0; i < 160; i++)
            a16[i] = a16[i] == 32767 ? 2048 : a16[i] >> 4;
        n = rnd() & 4 ? 128 : 96;
        for (int d = 0; d < 4; d++) {
            interpolate(a16 + 8 + o, n, d, b16);
            xt_ltpf_interpolate(a16 + 8 + o, n, d, c16);
            check("interpolate", !memcmp(b16, c16, n * 2), o, kind, d);
        }
    }

    volatile uint32_t sink;
    fill16(a16, 1024, 0);
    TIMES("resampling to 6.4 kHz, 178", sink = resample_6k4_fx(a16 + 17, b16, 178),
        lc3_xt_resample_6k4(a16 + 14, c16, 23, c); sink = lc3_xt_magnitude_s16(c16, 178));
    TIMES("scaling of 361", scale_down_fx(a16 + 4, 361, 11); a16[9] = 32767,
        xt_ltpf_shift_down(a16 + 4, 361, lc3_xt_magnitude_s16(a16 + 4, 361), 11); a16[9] = 32767);
    TIMES("interpolation of 128", interpolate(a16 + 9, 128, 1, b16), xt_ltpf_interpolate(a16 + 9, 128, 1, c16));
    (void)sink;
}

static void test_magnitude(void)
{
    for (int k = 0; k < 4000; k++) {
        int o = rnd() & 3, n = 17 + rnd() % 184, bits = rnd() % 32;
        fill32(a32, 256, 31, 1);
        fill32(a32 + 8 + o, n, bits, rnd() % 5);
        int t = headroom_shift_fx(a32 + 8 + o, n);
        uint32_t m = lc3_xt_magnitude_s32(a32 + 8 + o, n);
        check("magnitude_s32", t == (m ? 9 - __builtin_clz(m) : 0), o, n, bits);

        /* one value above the others, at each end or between them */
        memset(a32 + 8 + o, 0, n * 4);
        int i = (k & 3) == 0 ? 0 : (k & 3) == 1 ? n-1 : rnd() % n;
        a32[8+o+i] = (int32_t)0x80000000 >> bits;
        t = headroom_shift_fx(a32 + 8 + o, n);
        m = lc3_xt_magnitude_s32(a32 + 8 + o, n);
        check("magnitude_s32, one value", t == (m ? 9 - __builtin_clz(m) : 0), o, n, i);
    }
    volatile int sink;
    TIMES("magnitude of 200 coefficients", sink = headroom_shift_fx(a32 + 9, 200), sink = lc3_xt_magnitude_s32(a32 + 9, 200));
    (void)sink;
}

/* autocorr_fx() of tns.c with the vector code, as the library has it */
static bool vector_autocorr(const int32_t *x, const uint8_t *len, int32_t c[3][9], uint32_t *mag)
{
    for (int s = 0; s < 3; x += len[s++])
        *mag |= xt_tns_autocorr(x, len[s], c[s]);
    return true;
}

static void test_autocorr(void)
{
    int32_t c[9], d[9];
    for (int k = 0; k < 6000; k++) {
        int o = rnd() & 3, n = 17 + rnd() % 60, bits = rnd() % 32;
        fill32(a32, 128, 31, 0);
        fill32(a32 + 8 + o, n, bits, rnd() % 6);
        const int32_t *x = a32 + 8 + o;

        /* the C code, on one subdivision */
        int16_t y[76 + 12];
        uint32_t t = 0;
        for (int i = 0; i < n; i++)
            t |= (uint32_t)(x[i] ^ (x[i] >> 31));
        int sh = t >> 12 ? 20 - __builtin_clz(t) : 0;
        int32_t r = sh ? 1 << (sh - 1) : 0;
        c[0] = 0;
        for (int i = 0; i < n; i++)
            y[i] = (int32_t)((uint32_t)x[i] + r) >> sh, c[0] += y[i] * y[i];
        for (int i = n; i < n + 12; i++)
            y[i] = 0;
        autocorr_4_fx(y, n, 1, c + 1);
        autocorr_4_fx(y, n, 5, c + 5);

        uint32_t u = xt_tns_autocorr(x, n, d);
        check("tns autocorrelation", !memcmp(c, d, sizeof(c)), o, n, bits);
        check("tns magnitude", t ? u && __builtin_clz(t) == __builtin_clz(u) : !u, o, n, bits);
    }

    static const uint8_t len[3] = { 66, 67, 67 };
    int32_t r[9], v[3][9];
    uint32_t mag = 0;
    fill32(a32, 256, 20, 5);
    TIMES("TNS autocorrelation (vector: without the mean)", autocorr_fx(a32 + 3, len, r, &mag), vector_autocorr(a32 + 3, len, v, &mag));
}

static void test_reflection(void)
{
    int32_t r[9], v[9], c[8], d[8];
    int stopped = 0;
    for (int k = 0; k < 20000; k++) {
        /* decreasing correlations, any correlations, any values */
        int kind = k & 3;
        r[0] = kind == 3 ? (int32_t)rnd() : 1 << 30;
        for (int i = 1; i < 9; i++)
            r[i] = kind == 3 ? (int32_t)rnd() : kind == 2 ? (int32_t)rnd() >> 1 :
                (int32_t)(((int64_t)r[i-1] * (1000 + (int)(rnd() % 25))) >> 10) * (kind && (rnd() & 32) ? -1 : 1);
        if ((k & 63) == 0)
            for (int i = 1; i < 9; i++)
                r[i] = k & 64 ? r[0] : (i & 1) ? -r[0] : r[0];
        memcpy(v, r, sizeof(v));
        int32_t e = reflection_fx(r, c), f = lc3_xt_reflection(v, d);
        stopped += e <= 0;
        check("reflection", e == f && !memcmp(c, d, sizeof(c)), kind, e, f);
    }
    printf("  reflection: %d of 20000 stopped early\n", stopped);
    static const int32_t q[9] = { 1 << 30, 1 << 28, 1 << 27, 1 << 26, -(1 << 27), 1 << 25, 1 << 24, 1 << 27, 1 << 26 };
    TIMES("reflection coefficients", memcpy(r, q, sizeof(r)); reflection_fx(r, c), memcpy(r, q, sizeof(r)); lc3_xt_reflection(r, d));
}

static void test_forward_filtering(void)
{
    static const uint8_t ns[] = { 51, 68, 111, 148, 171, 228, 120, 160, 141, 188, 150, 200 };
    int q[8];

    for (int k = 0; k < 4000; k++) {
        int o = rnd() & 3, n = ns[rnd() % 12], bits = rnd() % 32, kind = rnd() % 6, m0 = 0;
        int32_t s[8] = { 0 }, v[8] = { 0 };

        fill32(a32, 480, bits, kind);
        memcpy(b32, a32, 480 * 4);
        int32_t *x = a32 + 8 + o, *y = b32 + 8 + o;
        int sh = headroom_shift_fx(x, 2*n > 440 ? 440 : 2*n);

        /* the two filters of a frame, on one state */
        for (int f = 0; f < 2 && 8 + o + n*(f + 1) <= 448; f++, x += n, y += n) {
            int m = 1 + (rnd() >> 5) % 8;
            for (int i = 0; i < 8; i++)
                q[i] = i >= m ? 0 : kind == 1 || kind == 3 ? ((rnd() & 64) ? 8 : -8) : (int)(rnd() % 17) - 8;
            int32_t rc[8] = { 0 };
            static const int16_t q_inv[] = { 0x0000, 0x1785, 0x2e3d, 0x4362, 0x563c, 0x6625, 0x7295, 0x7b1d, 0x7f74 };
            for (int i = 0; i < m; i++)
                rc[i] = q[i] < 0 ? -((int32_t)q_inv[-q[i]] << 16) : (int32_t)q_inv[q[i]] << 16;

            forward_filtering_fx(x, n, q, m, s, sh);
            xt_tns_forward_filtering(y, n, rc, m, v, sh);
            for (int i = m; i < 8; i++)
                v[i] = 0;
            check("tns filter", !memcmp(a32, b32, 480 * 4), n, m, sh);
            check("tns filter state", !memcmp(s, v, sizeof(s)), n, m, m0);
            m0 = m;
        }
    }

    int32_t s[8] = { 0 }, rc[8] = { 1 << 30, 1 << 29, -(1 << 29), 1 << 28, 1 << 28, 1 << 28, 1 << 28, 1 << 28 };
    static const int q8[8] = { 3, 2, -1, 1, 1, 1, 1, 1 };
    fill32(a32, 256, 20, 0);
    TIMES("TNS filter, order 8, 200 coefficients", forward_filtering_fx(a32 + 1, 200, q8, 8, s, -2),
        xt_tns_forward_filtering(a32 + 1, 200, rc, 8, s, -2));
    TIMES("TNS filter, order 4, 200 coefficients", forward_filtering_fx(a32 + 1, 200, q8, 4, s, 2),
        xt_tns_forward_filtering(a32 + 1, 200, rc, 4, s, 2));
}

static void test_attdet(void)
{
    struct lc3_attdet_analysis s = { 0 }, v = { 0 };
    for (int k = 0; k < 2000; k++) {
        enum lc3_dt dt = rnd() & 8 ? LC3_DT_7M5 : LC3_DT_10M;
        enum lc3_srate sr = rnd() & 8 ? LC3_SRATE_32K : LC3_SRATE_48K;
        int stride = 1 + (rnd() >> 4) % 2, o = rnd() & 7, kind = rnd() & 7;
        if (!(k & 7))
            memset(&s, 0, sizeof(s)), memset(&v, 0, sizeof(v));
        fill16(a16, 1024, kind);
        bool a = ref_attdet_run_fx(dt, sr, 120, &s, a16, a16 + 8 + o, stride);
        bool b = lc3_attdet_run_fx(dt, sr, 120, &v, a16, a16 + 8 + o, stride);
        check("attdet", a == b && s.en1 == v.en1 && s.an1 == v.an1 && s.p_att == v.p_att, sr, stride, kind);
    }
    TIMES("attack detector, 48 kHz stereo, 10 ms", ref_attdet_run_fx(LC3_DT_10M, LC3_SRATE_48K, 120, &s, a16, a16 + 8, 2),
        lc3_attdet_run_fx(LC3_DT_10M, LC3_SRATE_48K, 120, &v, a16, a16 + 8, 2));
}

static void test_tns_frame(void)
{
    static const int bws[] = { LC3_BANDWIDTH_NB, LC3_BANDWIDTH_WB, LC3_BANDWIDTH_SSWB, LC3_BANDWIDTH_SWB, LC3_BANDWIDTH_FB };
    int used = 0;

    for (int k = 0; k < 4000; k++) {
        enum lc3_dt dt = k & 1 ? LC3_DT_7M5 : LC3_DT_10M;
        int bw = bws[(k >> 1) % 5], bits = 3 + rnd() % 28, nbytes = rnd() & 8 ? 40 : 120;
        fill32(a32, 480, bits, 3 + rnd() % 3 - (k & 7 ? 0 : 3));
        if (k & 16)         /* the envelope of an attack */
            for (int i = 1; i < 480; i++)
                a32[i] = (a32[i] >> 2) - (a32[i-1] >> 1);
        memcpy(b32, a32, 480 * 4);
        struct lc3_tns_data d, e;
        memset(&d, 0, sizeof(d)), memset(&e, 0, sizeof(e));
        ref_tns_analyze_fx(dt, bw, false, nbytes, &d, a32);
        lc3_tns_analyze_fx(dt, bw, false, nbytes, &e, b32);
        used += d.rc_order[0] || d.rc_order[1];
        check("tns frame", !memcmp(&d, &e, sizeof(d)) && !memcmp(a32, b32, 480 * 4), dt, bw, bits);
    }
    printf("  TNS frames that use a filter: %d of 4000\n", used);
}

static void test_ltpf_frame(void)
{
    struct lc3_ltpf_analysis_fx *s = heap_caps_calloc(2, sizeof(*s), MALLOC_CAP_INTERNAL), *v = s + 1;
    int pitch = 0, active = 0;
    if (!s) { bad++; return; }

    for (int k = 0; k < 1600; k++) {
        int i = k & 15, sr = (k >> 4) % 5;
        static int dt, kind, period, amp, o;
        if (!i) {
            memset(s, 0, 2 * sizeof(*s));
            dt = k & 256 ? LC3_DT_7M5 : LC3_DT_10M;
            kind = rnd() % 8, amp = rnd() % 14, o = 2 * (rnd() & 3);
            period = rs[sr].ns * (3 + rnd() % 20) / 40;
        }
        /* pulses with noise, noise, extreme values */
        fill16(a16, 640, kind);
        if (kind < 6)
            for (int j = 0; j < 640; j++)
                a16[j] = (((((k * rs[sr].ns + j) % period) * 65536 / period) - 32768) >> amp) * 7 / 8 + (kind < 4 ? a16[j] >> (amp + 5) : 0);
        struct lc3_ltpf_data d = { 0 }, e = { 0 };
        bool p = ref_ltpf_analyse_fx(dt, sr, s, a16 + 64 + o, &d, c16);
        bool q = lc3_ltpf_analyse_fx(dt, sr, v, a16 + 64 + o, &e, d16 + o);
        pitch += p, active += d.active;
        check("ltpf frame", p == q && d.active == e.active && d.pitch_index == e.pitch_index &&
            !memcmp(s, v, sizeof(*s)), sr, dt, kind);
    }
    printf("  LTPF frames with a pitch: %d of 1600, active: %d\n", pitch, active);

    struct lc3_ltpf_data d = { 0 };
    for (int j = 0; j < 640; j++)
        a16[j] = ((j % 100) * 400 - 20000);
    TIMES("LTPF analysis, 16 kHz, 10 ms", ref_ltpf_analyse_fx(LC3_DT_10M, LC3_SRATE_16K, s, a16 + 64, &d, c16),
        lc3_ltpf_analyse_fx(LC3_DT_10M, LC3_SRATE_16K, v, a16 + 64, &d, d16));
    TIMES("LTPF analysis, 48 kHz, 10 ms", ref_ltpf_analyse_fx(LC3_DT_10M, LC3_SRATE_48K, s, a16 + 64, &d, c16),
        lc3_ltpf_analyse_fx(LC3_DT_10M, LC3_SRATE_48K, v, a16 + 64, &d, d16));
    heap_caps_free(s);
}
