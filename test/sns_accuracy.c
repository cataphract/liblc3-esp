/* The integer SNS analysis of the fast encoder (lc3_sns_analyze_fx) against the float one (lc3_sns_analyze), on the
 * same band energies of 7.5 and 10 ms frames: the share of frames with the same bitstream data, and on those frames
 * the largest relative error of the band gains. With no argument the signals are generated; with arguments, each is a
 * raw 16-bit 48 kHz PCM file (channels interleaved, the first channel is used), coded with 10 ms frames.
 * Gate: at least MIN_SAME (MIN_SAME_QUIET in near silence) of the frames with the same data, gains within MAX_GAIN_ERR on those frames. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "mdct.h"
#include "energy.h"
#include "sns.h"
#include "tables.h"

#define EB_ONE       65536   /* 1.0 in the format of the band energies */
#define MIN_SAME     0.97
#define MIN_SAME_QUIET 0.90 /* in near silence, where the energies have few significant bits */
#define MAX_GAIN_ERR 2e-4

static long frames, same, diff_shape, diff_cb;
static double max_err, sum_err;
static long n_err;

static void check_frame(enum lc3_dt dt, enum lc3_srate sr, const float *x, float *xd, bool att)
{
    int nb = lc3_num_bands[dt][sr];
    float y[480], e[LC3_MAX_BANDS], ones[480], shape[480], g[LC3_MAX_BANDS];
    uint64_t eb[LC3_MAX_BANDS];
    int32_t gq[LC3_MAX_BANDS];

    lc3_mdct_forward(dt, sr, sr, x, xd, y);
    lc3_energy_compute(dt, sr, y, e);

    /* the integer path sees the energies in Q16. The float path keeps its own: the rounding is part of the error */
    for (int i = 0; i < nb; i++) {
        double v = (double)e[i] * EB_ONE;
        eb[i] = v > 4.6e18 ? (uint64_t)4.6e18 : (uint64_t)llround(v);
    }

    struct lc3_sns_data df, dq;
    int nbytes = dt == LC3_DT_7M5 ? 90 : 120;

    /* the float gain of each band: the shaping of a spectrum of ones */
    for (int i = 0; i < lc3_ns(dt, sr); i++)
        ones[i] = 1.f;
    memset(&df, 0, sizeof(df));
    memset(&dq, 0, sizeof(dq));
    lc3_sns_analyze(dt, sr, nbytes, e, att, &df, ones, shape);
    for (int i = 0; i < nb; i++)
        g[i] = shape[lc3_band_lim[dt][sr][i]];

    lc3_sns_analyze_fx(dt, sr, nbytes, eb, att, &dq, gq);

    frames++;
    if (df.lfcb != dq.lfcb || df.hfcb != dq.hfcb) {
        diff_cb++;
        return;
    }
    if (memcmp(&df, &dq, sizeof(df))) {
        diff_shape++;
        return;
    }
    same++;

    for (int i = 0; i < nb; i++) {
        double ref = (double)g[i] * 1048576;
        if (ref > 2147483520.0)
            ref = 2147483520.0;
        if (ref < 64)
            continue;
        double err = fabs(gq[i] - ref) / ref;
        max_err = err > max_err ? err : max_err;
        sum_err += err, n_err++;
    }
}

static void run_signal(enum lc3_dt dt, enum lc3_srate sr, const int16_t *pcm, long n, int stride)
{
    int ns = lc3_ns(dt, sr);
    float x[480], xd[480];
    memset(xd, 0, sizeof(xd));

    for (long f = 0; (f + 1) * ns <= n; f++) {
        for (int i = 0; i < ns; i++)
            x[i] = pcm[(f * ns + i) * stride];
        check_frame(dt, sr, x, xd, f % 7 == 3);
    }
}

static void generated(enum lc3_dt dt, enum lc3_srate sr)
{
    enum { N = 48000 * 4 };
    static int16_t pcm[N];
    srand(11);

    for (int s = 0; s < 4; s++) {
        for (long i = 0; i < N; i++) {
            double t = i, v;
            switch (s) {
            case 0: v = 9000 * sin(t * 0.05) + 5000 * sin(t * 0.71) + 2500 * sin(t * 2.1); break;
            case 1: v = (rand() % 20000 - 10000) * (0.5 + 0.5 * sin(t * 1e-4)); break;
            case 2: v = (i % 4800 < 300 ? 20000 : 50) * sin(t * (0.01 + 1e-6 * t)); break;
            default: v = 30000 * sin(t * 0.3) * exp(-(i % 9600) * 4e-4) + (rand() % 9 - 4); break;
            }
            pcm[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        run_signal(dt, sr, pcm, N, 1);
    }
}

/* near silence: slow steps of 1 LSB, whose band energies are mostly far below 1 */
static void quiet(enum lc3_dt dt, enum lc3_srate sr)
{
    enum { N = 48000 * 4 };
    static int16_t pcm[N];
    srand(13);

    for (long i = 0, v = 0; i < N; i++) {
        if (rand() % 700 == 0)
            v = rand() % 3 - 1;
        pcm[i] = (int16_t)v;
    }
    run_signal(dt, sr, pcm, N, 1);
}

/* prints the statistics gathered since the last call and clears them; returns 1 when they pass the gate */
static int report(const char *what, double min_same)
{
    double share = (double)same / frames;
    int ok = share >= min_same && max_err <= MAX_GAIN_ERR;
    printf("SNS int vs float, %s: %ld frames, same data %.2f%% (codebooks differ %ld, shape/gain/pulses differ %ld); "
           "band gains on those frames: mean rel err %.2e, max %.2e  %s\n",
           what, frames, 100 * share, diff_cb, diff_shape, n_err ? sum_err / n_err : 0, max_err, ok ? "ok" : "FAIL");
    frames = same = diff_shape = diff_cb = n_err = 0;
    max_err = sum_err = 0;
    return ok;
}

int main(int argc, char **argv)
{
    int ok = 1;

    if (argc < 2) {
        for (enum lc3_dt dt = LC3_DT_7M5; dt <= LC3_DT_10M; dt++) {
            generated(dt, LC3_SRATE_16K);
            generated(dt, LC3_SRATE_32K);
            generated(dt, LC3_SRATE_48K);
            ok &= report(dt == LC3_DT_7M5 ? "7.5 ms" : "10 ms", MIN_SAME);
            quiet(dt, LC3_SRATE_16K);
            quiet(dt, LC3_SRATE_32K);
            quiet(dt, LC3_SRATE_48K);
            ok &= report(dt == LC3_DT_7M5 ? "7.5 ms, near silence" : "10 ms, near silence", MIN_SAME_QUIET);
        }
    }

    for (int a = 1; a < argc; a++) {
        FILE *fp = fopen(argv[a], "rb");
        if (!fp) {
            perror(argv[a]);
            return 1;
        }
        fseek(fp, 0, SEEK_END);
        long n = ftell(fp) / 2;
        fseek(fp, 0, SEEK_SET);
        int16_t *pcm = malloc(n * 2);
        if (fread(pcm, 2, n, fp) != (size_t)n)
            return 1;
        fclose(fp);
        run_signal(LC3_DT_10M, LC3_SRATE_48K, pcm, n / 2, 2);
        free(pcm);
    }
    if (argc >= 2)
        ok &= report("files", MIN_SAME);

    printf("SNS ACCURACY GATE: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
