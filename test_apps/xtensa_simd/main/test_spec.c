/* The vector code of xtensa/enc_*.S against the C code it replaces, on generated spectra: the results of lc3_spec_analyze_fx(),
 * lc3_spec_encode_fx() and lc3_sns_analyze_fx() of the library and of the copies in test_spec_ref_*.c. */
#define LC3_PLUS 0
#define LC3_PLUS_HR 0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_cpu.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sns.h"
#include "spec.h"
#include "tables.h"
#include "tns.h"
#include "xt_enc_bands.h"

void ref_spec_analyze_fx_ready(void);
void ref_spec_analyze_fx(enum lc3_dt dt, enum lc3_srate sr, enum lc3_bandwidth bw, int nbytes, bool pitch,
    const lc3_tns_data_t *tns, struct lc3_spec_analysis *spec, const int32_t *x, int h, int32_t *q, struct lc3_spec_side *side);
void ref_spec_encode_fx(lc3_bits_t *bits, enum lc3_dt dt, enum lc3_srate sr, int nbytes, const lc3_spec_side_t *side, int32_t *q);

void ref_sns_analyze_fx(enum lc3_dt dt, enum lc3_srate sr, int nbytes, const uint64_t *eb, bool att,
    struct lc3_sns_data *data, int32_t *gq);
uint32_t ref_energy_fx(enum lc3_dt dt, enum lc3_srate sr, const int32_t *x, uint64_t *Eb);
int ref_apply_band_gains(enum lc3_dt dt, enum lc3_srate sr, const int32_t *gq, int32_t *X, uint32_t t_all);

int ref_sns_compare_levels(enum lc3_srate sr, const uint64_t *e);
int ref_spec_compare_noise(enum lc3_dt dt, const int32_t *x, int h, int g, int end, int bw_stop, int *large);

static uint32_t seed = 1;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
static int range(int lo, int hi) { return lo + (int)(rnd() % (unsigned)(hi - lo + 1)); }

static struct { int32_t x[480], q[480]; } a __attribute__((aligned(16))), b __attribute__((aligned(16)));
static uint32_t cycles[5][2];     /* least cycles of a typical frame: what, C or kernel */

static void least(uint32_t *c, uint32_t t) { if (!*c || t < *c) *c = t; }

/* a spectrum of n values below 2^top: noise with a slope, sparse lines, one line, a constant, extremes or silence */
static void spectrum(int32_t *x, int n, int top)
{
    int kind = range(0, 9), slope = range(0, 24);
    uint32_t m = (1u << top) - 1;
    for (int i = 0; i < n; i++) {
        int down = i * slope / n;
        uint32_t v = (rnd() & m) >> (down > 31 ? 31 : down);
        if (kind == 5 && rnd() % 16) v >>= 12;
        if (kind == 6) v = i == n / 3 ? m : 0;
        if (kind == 7) v = m;
        if (kind == 8) v = rnd() & 1 ? m : 0;
        if (kind == 9) v = top == 1 ? 0 : v >> (rnd() % (unsigned)top);
        x[i] = rnd() & 1 ? -(int32_t)v : (int32_t)v;
    }
}

static int test_frames(int count)
{
    int bad = 0, lsb = 0, seen_h = 0;
    ref_spec_analyze_fx_ready();
    lc3_spec_analyze_fx_ready();
    for (int c = 0; c < count; c++) {
        enum lc3_dt dt = rnd() & 1 ? LC3_DT_10M : LC3_DT_7M5;
        enum lc3_srate sr = range(LC3_SRATE_8K, LC3_SRATE_48K);
        int ne = lc3_ne(dt, sr), nbytes = range(20, rnd() & 1 ? 400 : 120);
        int h = rnd() & 1 ? 0 : range(0, 16), typical = c >= count - 50;
        if (typical) dt = LC3_DT_10M, sr = LC3_SRATE_48K, nbytes = 120, h = 0, ne = 400;
        enum lc3_bandwidth bw = range(0, sr);
        struct lc3_spec_analysis sa = { .nbits_off_fx = range(-40, 40) * (1 << 24), .nbits_spare = range(-200, 200) }, sb = sa;
        lc3_tns_data_t tns = { 0 };
        lc3_spec_side_t da = { 0 }, db = { 0 };
        static uint8_t oa[400], ob[400];
        lc3_bits_t ba, bb;
        uint32_t t[5];

        memset(&a, 0x55, sizeof a);
        spectrum(a.x, ne, typical ? 21 : h ? range(1, 19) : range(1, 29));
        if (typical)
            for (int i = 0; i < ne; i++)
                a.x[i] = (int32_t)(rnd() >> (11 + i / 40)) * (rnd() & 1 ? 1 : -1) >> (rnd() & 3);
        b = a;
        memset(oa, 0, sizeof oa);
        memset(ob, 0, sizeof ob);
        for (int r = 0; r < (typical ? 2 : 1); r++) {
            struct lc3_spec_analysis s0 = sa, s1 = sb;
            portDISABLE_INTERRUPTS();
            t[0] = esp_cpu_get_cycle_count();
            ref_spec_analyze_fx(dt, sr, bw, nbytes, false, &tns, &s0, a.x, h, a.q, &da);
            t[1] = esp_cpu_get_cycle_count();
            lc3_spec_analyze_fx(dt, sr, bw, nbytes, false, &tns, &s1, b.x, h, b.q, &db);
            t[2] = esp_cpu_get_cycle_count();
            portENABLE_INTERRUPTS();
            if (typical) least(&cycles[0][0], t[1] - t[0]), least(&cycles[0][1], t[2] - t[1]);
            if (r == (typical ? 1 : 0)) sa = s0, sb = s1;
        }
        int d = da.g_idx != db.g_idx || da.nq != db.nq || da.lsb_mode != db.lsb_mode || da.nf != db.nf ||
            sa.nbits_off_fx != sb.nbits_off_fx || sa.nbits_spare != sb.nbits_spare || memcmp(a.x, b.x, ne * sizeof *a.x);
        for (int i = 0; i < da.nq && !d; i++)
            d = a.q[i] != b.q[i] && !(abs(a.q[i]) < 10 && abs(b.q[i]) < 10);
        for (int r = 0; r < 2; r++) {
            lc3_setup_bits(&ba, LC3_BITS_MODE_WRITE, oa, nbytes);
            lc3_setup_bits(&bb, LC3_BITS_MODE_WRITE, ob, nbytes);
            static int32_t qa[480], qb[480];
            memcpy(qa, a.q, sizeof qa);
            memcpy(qb, b.q, sizeof qb);
            portDISABLE_INTERRUPTS();
            t[0] = esp_cpu_get_cycle_count();
            ref_spec_encode_fx(&ba, dt, sr, nbytes, &da, qa);
            t[1] = esp_cpu_get_cycle_count();
            lc3_spec_encode_fx(&bb, dt, sr, nbytes, &db, qb);
            t[2] = esp_cpu_get_cycle_count();
            portENABLE_INTERRUPTS();
            if (typical) least(&cycles[1][0], t[1] - t[0]), least(&cycles[1][1], t[2] - t[1]);
        }
        d |= ba.ac.low != bb.ac.low || ba.ac.range != bb.ac.range || ba.accu.v != bb.accu.v || ba.accu.n != bb.accu.n;
        lc3_flush_bits(&ba);
        lc3_flush_bits(&bb);
        d |= memcmp(oa, ob, nbytes) != 0;
        lsb += da.lsb_mode;
        seen_h += h != 0;
        if (d && bad++ < 5)
            printf("  dt %d sr %d nbytes %d h %d: g %d %d nq %d %d lsb %d %d nf %d %d spare %d %d\n", dt, sr, nbytes, h,
                da.g_idx, db.g_idx, da.nq, db.nq, da.lsb_mode, db.lsb_mode, da.nf, db.nf, (int)sa.nbits_spare, (int)sb.nbits_spare);
        if (c % 100 == 99)
            vTaskDelay(1);
    }
    printf("  spectrum: %d frames, %d in LSB mode, %d with h > 0, %d differ\n", count, lsb, seen_h, bad);
    return bad;
}

/* energy_fx(), lc3_sns_analyze_fx() and apply_band_gains(), each on the results of the one before */
static int test_bands(int count)
{
    int bad[3] = { 0 }, wide = 0;
    for (int c = 0; c < count; c++) {
        enum lc3_dt dt = rnd() & 1 ? LC3_DT_10M : LC3_DT_7M5;
        enum lc3_srate sr = range(LC3_SRATE_8K, LC3_SRATE_48K);
        int typical = c >= count - 50;
        if (typical) dt = LC3_DT_10M, sr = LC3_SRATE_48K;
        int nb = lc3_num_bands[dt][sr], ns = lc3_ns(dt, sr), top = range(1, 26);
        const int *lim = lc3_band_lim[dt][sr];
        uint64_t ea[64], eb[64];
        uint32_t t[7], ta, tb;
        static int32_t ab[480] __attribute__((aligned(16)));
        for (int i = 0; i < 480; i++) a.x[i] = rnd();
        spectrum(a.x, ns, typical ? 20 : top);
        if (!typical && rnd() % 8 == 0)     /* powers of two and their neighbours, of both signs */
            for (int i = 0; i < ns; i++) {
                int32_t v = (1 << range(0, top)) - range(0, 1);
                a.x[i] = rnd() & 1 ? v : -v;
            }
        b = a;
        for (int r = 0; r < 2; r++) {
            portDISABLE_INTERRUPTS();
            t[0] = esp_cpu_get_cycle_count();
            ta = ref_energy_fx(dt, sr, a.x, ea);
            t[1] = esp_cpu_get_cycle_count();
            tb = lc3_xt_energies(b.x, lim, nb, eb, ab, lim[nb] / 4);
            t[2] = esp_cpu_get_cycle_count();
            portENABLE_INTERRUPTS();
            if (typical) least(&cycles[2][0], t[1] - t[0]), least(&cycles[2][1], t[2] - t[1]);
        }
        bad[0] += ta != tb || memcmp(ea, eb, nb * sizeof *ea);

        int32_t ga[64], gb[64];
        lc3_sns_data_t da = { 0 }, db = { 0 };
        bool att = rnd() % 4 == 0;
        int kind = typical ? 0 : range(0, 3);
        if (kind == 1)                      /* energies of any size, zeros too */
            for (int i = 0; i < nb; i++) {
                ea[i] = ((uint64_t)rnd() << 32 | rnd()) >> range(4, 63);
                if (rnd() % 8 == 0) ea[i] = 0;
            }
        if (kind == 2)
            for (int i = 0, k = range(4, 63); i < nb; i++) ea[i] = ((uint64_t)rnd() << 32 | rnd()) >> k;
        for (int r = 0; r < 2; r++) {
            portDISABLE_INTERRUPTS();
            t[0] = esp_cpu_get_cycle_count();
            ref_sns_analyze_fx(dt, sr, 120, ea, att, &da, ga);
            t[1] = esp_cpu_get_cycle_count();
            lc3_sns_analyze_fx(dt, sr, 120, ea, att, &db, gb);
            t[2] = esp_cpu_get_cycle_count();
            portENABLE_INTERRUPTS();
            if (typical) least(&cycles[3][0], t[1] - t[0]), least(&cycles[3][1], t[2] - t[1]);
        }
        bad[1] += memcmp(ga, gb, nb * sizeof *ga) || da.lfcb != db.lfcb || da.hfcb != db.hfcb || da.shape != db.shape ||
            da.gain != db.gain || da.idx_a != db.idx_a || da.idx_b != db.idx_b || da.ls_a != db.ls_a || da.ls_b != db.ls_b;

        /* as apply_band_gains() chooses the shifts */
        uint32_t g_all = 1;
        for (int i = 0; i < nb; i++) g_all |= ga[i];
        int bx = 32 - __builtin_clz(ta | 1), bg = 32 - __builtin_clz(g_all), h = 39 - bx - bg;
        h = h < 0 ? 0 : h > 16 ? 16 : h;
        int sx = 31 - bx < 13 + h ? 31 - bx : 13 + h, sg = 13 + h - sx;
        if (sg > 31 - bg) { wide++; continue; }
        portDISABLE_INTERRUPTS();
        t[0] = esp_cpu_get_cycle_count();
        int h1 = ref_apply_band_gains(dt, sr, ga, a.x, ta);
        t[1] = esp_cpu_get_cycle_count();
        lc3_xt_gains(b.x, ga, lim, nb, sx, sg);
        t[2] = esp_cpu_get_cycle_count();
        portENABLE_INTERRUPTS();
        if (typical) least(&cycles[4][0], t[1] - t[0]), least(&cycles[4][1], t[2] - t[1]);
        bad[2] += h != h1 || memcmp(a.x, b.x, lim[nb] * sizeof *a.x) || memcmp(a.x + ns, b.x + ns, (480 - ns) * sizeof *a.x);
        if (c % 100 == 99)
            vTaskDelay(1);
    }
    printf("  bands: %d frames (%d without vector gains); energies %d, SNS %d, gains %d differ\n", count, wide, bad[0], bad[1], bad[2]);
    return bad[0] + bad[1] + bad[2];
}

/* intermediate values that the coded data shows only after coarse rounding */
static int test_values(int count)
{
    int bad[2] = { 0 }, large = 0;
    for (int c = 0; c < count; c++) {
        static uint64_t e[65];
        int k = range(3, 63), same = rnd() & 1;
        for (int i = 0; i < 64; i++)
            e[i] = rnd() % 8 ? ((uint64_t)rnd() << 32 | rnd()) >> (same ? k : range(3, 63)) : 0;
        if (c % 16 == 0) memset(e, 0, sizeof e);
        e[64] = e[63];
        bad[0] += ref_sns_compare_levels(range(LC3_SRATE_8K, LC3_SRATE_48K), e) != 0;

        enum lc3_dt dt = rnd() & 1 ? LC3_DT_10M : LC3_DT_7M5;
        enum lc3_srate sr = range(LC3_SRATE_8K, LC3_SRATE_48K);
        int ne = lc3_ne(dt, sr), bw_stop = lc3_ne(dt, range(LC3_SRATE_8K, sr)), top = range(1, 30);
        memset(&a, 0x55, sizeof a);
        spectrum(a.x, ne, top);
        /* gains 10^(g/28) around the size of the spectrum: 28 log10(2) = 8.43 per bit, Q4 */
        int g = (top - 4) * 843 / 100 + range(-60, 30), end = rnd() & 1 ? bw_stop : range(0, bw_stop / 2) * 2;
        g = g < -100 ? -100 : g > 145 ? 145 : g;
        bad[1] += ref_spec_compare_noise(dt, a.x, 0, g, end, bw_stop, &large);
        if (c % 100 == 99)
            vTaskDelay(1);
    }
    printf("  values: %d sets; SNS levels %d, noise sums %d differ (%d sums left to C)\n", count, bad[0], bad[1], large);
    return bad[0] + bad[1];
}

int test_spec(void)
{
    int bad = test_frames(6000);
    bad += test_bands(6000);
    bad += test_values(6000);
    static const char *const name[] = { "analyze", "encode", "energies", "SNS", "gains" };
    for (int i = 0; i < 5; i++)
        printf("  %-10s C %lu, kernel %lu cycles\n", name[i], (unsigned long)cycles[i][0], (unsigned long)cycles[i][1]);
    return bad;
}
