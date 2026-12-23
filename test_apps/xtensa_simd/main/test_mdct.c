/* The MDCT of xtensa/xt_mdct.S against the C code: mdct_fx.c is compiled here a second time, without the vector code. Both
 * transforms at every rate and frame length, on random and extreme input, at every alignment of the buffers. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_cpu.h"
#include "esp_attr.h"
#include "xt_mdct.h"

/* the functions of the component, before the names of the C copy */
#include "mdct_fx.h"
static int (*const v_forward)(enum lc3_dt, enum lc3_srate, const int16_t *, int, int16_t *, int32_t *) = lc3_mdct_forward_fx_q4;
static void (*const v_inverse)(enum lc3_dt, enum lc3_srate, const int32_t *, int, int32_t *, int32_t *) = lc3_mdct_inverse_fx;
static int (*const v_forward_ready)(enum lc3_dt, enum lc3_srate) = lc3_mdct_fx_forward_ready;
static int (*const v_ready)(enum lc3_dt, enum lc3_srate) = lc3_mdct_fx_ready;

#undef LC3_XTENSA_SIMD
#define LC3_XTENSA_SIMD 0
#define lc3_mdct_forward_fx_q4 c_forward
#define lc3_mdct_inverse_fx c_inverse
#define lc3_mdct_fx_forward_ready c_forward_ready
#define lc3_mdct_fx_ready c_ready
int c_forward_ready(enum lc3_dt dt, enum lc3_srate sr);
#include "../../../liblc3/src/mdct_fx.c"

#define GUARD 8
#define MAX_NS 480
static uint32_t seed = 1;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }

static int test_forward(enum lc3_dt dt, enum lc3_srate sr);
static int test_inverse(enum lc3_dt dt, enum lc3_srate sr);
static void time_kernels(enum lc3_dt dt, enum lc3_srate sr);

int test_mdct(void)
{
    int bad = 0;
    for (int dt = LC3_DT_7M5; dt <= LC3_DT_10M; dt++)
        for (int sr = LC3_SRATE_8K; sr <= LC3_SRATE_48K; sr++) {
            if (v_forward_ready(dt, sr) || v_ready(dt, sr) || c_forward_ready(dt, sr) || c_ready(dt, sr)) {
                printf("mdct: no memory\n");
                return bad + 1;
            }
            bad += test_forward(dt, sr);
            bad += test_inverse(dt, sr);
        }
    time_kernels(LC3_DT_10M, LC3_SRATE_48K);
    time_kernels(LC3_DT_7M5, LC3_SRATE_48K);
    time_kernels(LC3_DT_10M, LC3_SRATE_16K);
    return bad;
}

/* kinds of 16-bit input: noise of any level, square waves of the largest values, impulses, silence, worst-case sums */
static int sample(int kind, int i, int amp)
{
    int r = rnd();
    switch (kind) {
    case 0: return (int16_t)r >> amp;
    case 1: return r & 1 ? 32767 : -32768;
    case 2: return i / (1 + amp) & 1 ? 32767 : -32768;
    case 3: return (r & 63) ? 0 : (int16_t)(r >> 8);
    case 4: return -32768;
    case 5: return 0;
    default: return r % 3 - 1;
    }
}

static int test_forward(enum lc3_dt dt, enum lc3_srate sr)
{
    static int16_t x[(MAX_NS + 16) * 3], dc[MAX_NS + 16], dv[MAX_NS + 16];
    static int32_t yc[MAX_NS + 2 * GUARD + 4], yv[MAX_NS + 2 * GUARD + 4];
    int ns = lc3_ns(dt, sr), nd = lc3_nd(dt, sr), bad = 0;
    uint32_t cc = 0, cv = 0, n = 0;

    for (int run = 0; run < 48; run++) {
        int stride = 1 + run % 3, xo = run % 8, d_o = (run / 3) % 8, yo = (run / 5) % 4, amp = rnd() % 16;
        int32_t *y0 = yc + GUARD + yo, *y1 = yv + GUARD + yo;
        memset(dc, 0, sizeof(dc));
        memset(dv, 0, sizeof(dv));
        dv[d_o + nd] = 0x5a5a;
        for (int f = 0; f < 4; f++) {
            int kind = rnd() % 7;
            for (int i = 0; i < ns * stride; i++)
                x[xo + i] = sample(kind, i / stride, amp);
            memset(yc, 0x33, sizeof(yc));
            memset(yv, 0x33, sizeof(yv));
            uint32_t t0 = esp_cpu_get_cycle_count();
            c_forward(dt, sr, x + xo, stride, dc, y0);
            uint32_t t1 = esp_cpu_get_cycle_count();
            v_forward(dt, sr, x + xo, stride, dv + d_o, y1);
            uint32_t t2 = esp_cpu_get_cycle_count();
            if (f && stride == 2) {
                cc += t1 - t0; cv += t2 - t1; n++;
            }
            bad += memcmp(yc, yv, sizeof(yc)) != 0 || dv[d_o + nd] != 0x5a5a;   /* the guards too */
        }
    }
    printf("mdct forward dt %d sr %d: %lu -> %lu cycles, %d differences\n", dt, sr,
        (unsigned long)(cc / n), (unsigned long)(cv / n), bad);
    return bad;
}

static int test_inverse(enum lc3_dt dt, enum lc3_srate sr)
{
    static int32_t x[MAX_NS + 4], dc[MAX_NS + 2 * GUARD + 4], dv[MAX_NS + 2 * GUARD + 4];
    static int32_t yc[MAX_NS + 2 * GUARD + 4], yv[MAX_NS + 2 * GUARD + 4];
    int ns = lc3_ns(dt, sr), bad = 0;
    uint32_t cc = 0, cv = 0, n = 0;

    for (int run = 0; run < 48; run++) {
        int xo = run % 4, d_o = (run / 4) % 4, yo = (run / 2) % 4;
        for (int i = 0; i < MAX_NS + 2 * GUARD + 4; i++)   /* any value: the additions of the window wrap */
            dc[i] = dv[i] = run & 1 ? (int32_t)rnd() : (int32_t)rnd() >> 6;
        for (int f = 0; f < 4; f++) {
            /* the caller keeps the sum of the magnitudes below 2^30 */
            int kind = rnd() % 5, e = (int)(rnd() % (f & 1 ? 50 : 16)) - (f & 1 ? 46 : 28);
            int32_t top = (1 << 30) / ns;
            for (int i = 0; i < ns; i++) {
                int32_t r = rnd();
                x[xo + i] = kind == 0 ? r % top : kind == 1 ? (r & 1 ? top - 1 : 1 - top) : kind == 2 ? top - 1 :
                    kind == 3 ? 0 : r % 8;
            }
            if (kind == 3)
                x[xo + rnd() % ns] = rnd() & 1 ? (1 << 30) - 1 : 1 - (1 << 30);
            memset(yc, 0x33, sizeof(yc));
            memset(yv, 0x33, sizeof(yv));
            uint32_t t0 = esp_cpu_get_cycle_count();
            c_inverse(dt, sr, x + xo, e, dc + GUARD + d_o, yc + GUARD + yo);
            uint32_t t1 = esp_cpu_get_cycle_count();
            v_inverse(dt, sr, x + xo, e, dv + GUARD + d_o, yv + GUARD + yo);
            uint32_t t2 = esp_cpu_get_cycle_count();
            if (e < -12 && f) {
                cc += t1 - t0; cv += t2 - t1; n++;
            }
            bad += memcmp(yc, yv, sizeof(yc)) != 0 || memcmp(dc, dv, sizeof(dc)) != 0;
        }
    }
    printf("mdct inverse dt %d sr %d: %lu -> %lu cycles, %d differences\n", dt, sr,
        (unsigned long)(cc / n), (unsigned long)(cv / n), bad);
    return bad;
}

/* cycles of the parts, second of two runs */
#define TIME(var, call) do { for (int k_ = 0; k_ < 2; k_++) { uint32_t t_ = esp_cpu_get_cycle_count(); call; \
    var = esp_cpu_get_cycle_count() - t_; } } while (0)
static __attribute__((noinline)) cx_t *c_fft(const struct fx_tab *t, cx_t *x, cx_t *z) { return fft(t, x, t->n4, x, z); }

static void time_kernels(enum lc3_dt dt, enum lc3_srate sr)
{
    static int32_t a[MAX_NS + 8] __attribute__((aligned(16))), b[MAX_NS + 8] __attribute__((aligned(16)));
    static int16_t x[2 * MAX_NS], d[MAX_NS];
    static uint16_t loc[80];
    const struct fx_tab *t = tabs[dt][sr];
    int n = t->n4, m = n / 5;
    unsigned c[5], v[12] = { 0 };

    memset(a, 0, sizeof(a));
    TIME(c[0], mdct_window(t, x, 2, d, a));
    TIME(c[1], mdct_pre_fft(t, a, 0, (cx_t *)a));
    TIME(c[2], c_fft(t, (cx_t *)a, (cx_t *)b));
    TIME(c[3], mdct_post_fft_q4(t, (cx_t *)b, 1, (i32a_t *)b));
    printf("C n %d: window %u pre %u fft %u post %u", n, c[0], c[1], c[2], c[3]);
    TIME(c[0], imdct_pre_fft(t, a, (cx_t *)b));
    TIME(c[1], imdct_post_fft(t, (cx_t *)b, a));
    TIME(c[2], imdct_window(t, a, -8, b, a));
    printf(" inverse: pre %u post %u window %u\n", c[0], c[1], c[2]);

    memset(a, 0, sizeof(a));
    int32_t mm[8] __attribute__((aligned(16))) = { 0 };
    int16_t *w = (int16_t *)b;
    TIME(v[0], lc3_xt_mdct_win2(d, w, w, a, 16, n / 8, mm));
    TIME(v[1], lc3_xt_mdct_win1(d, w, a, 16, n / 8, mm));
    TIME(v[2], lc3_xt_mdct_pre_fft(a, t->rot, n, 0));
    TIME(v[3], lc3_xt_fft5(a, m));
    if (t->nb3)
        TIME(v[4], lc3_xt_fft_bf3(a, loc, t->bf3[0], 5, m / 3));
    if (n != 180)
        TIME(v[5], lc3_xt_fft_bf4(a, loc, t->bf4[0], 24, n / 16, 4));
    TIME(v[6], lc3_xt_fft_bf4_last(a, loc, t->bf4[0], n / 4, b));
    TIME(v[7], lc3_xt_mdct_post_fft(b, t->rot, n, 1));
    TIME(v[8], lc3_xt_imdct_pre_fft(b, t->rot, n, a));
    TIME(v[9], lc3_xt_imdct_post_fft(b, t->rot, n, a));
    TIME(v[10], lc3_xt_imdct_window(a, t->iwin, 8, b, a, n, t->nd));
    printf("kernels, n %d: win2 %u win1 %u pre %u fft5 %u bf3 %u bf4 %u last %u post %u inverse: pre %u post %u window %u\n", n,
        v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10]);
}
