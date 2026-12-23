/* The integer TNS analysis of the fast encoder (lc3_tns_analyze_fx) against the float one (lc3_tns_analyze), on the
 * same shaped spectra of 7.5 and 10 ms frames, for every bandwidth and with and without LPC weighting: the share of
 * frames with the same bitstream data, the largest step between quantized coefficients otherwise, and on the frames
 * with the same data the SNR of the filtered spectrum. With arguments, each is a raw 16-bit 48 kHz stereo PCM file
 * (the first channel is used); else the signals are generated.
 * Gate: MIN_SAME of the frames that use a filter with the same data, SNR of the filtered spectra >= MIN_SNR. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bwdet.h"
#include "energy.h"
#include "mdct.h"
#include "sns.h"
#include "tables.h"
#include "tns.h"

#define MIN_SAME 0.97
#define MIN_SNR  60.

static long frames, used, same, max_step;
static double sig, err;

static void check_frame(enum lc3_dt dt, enum lc3_srate sr, int nbytes, const float *x, float *xd)
{
    int ns = lc3_ns(dt, sr);
    float y[480], e[LC3_MAX_BANDS];
    int32_t q[480];
    struct lc3_sns_data sns;
    struct lc3_tns_data df, dq;

    lc3_mdct_forward(dt, sr, sr, x, xd, y);
    bool nn = lc3_energy_compute(dt, sr, y, e);
    enum lc3_bandwidth bw = lc3_bwdet_run(dt, sr, e);
    lc3_sns_analyze(dt, sr, nbytes, e, false, &sns, y, y);

    /* both analyses see the same Q4 values */
    for (int i = 0; i < ns; i++) {
        q[i] = (int32_t)lrintf(y[i] * 16);
        y[i] = q[i] / 16.f;
    }

    memset(&df, 0, sizeof(df));
    memset(&dq, 0, sizeof(dq));
    lc3_tns_analyze(dt, bw, nn, nbytes, &df, y);
    lc3_tns_analyze_fx(dt, bw, nn, nbytes, &dq, q);

    frames++;
    int on = 0, eq = df.nfilters == dq.nfilters && df.lpc_weighting == dq.lpc_weighting;
    for (int f = 0; f < df.nfilters; f++) {
        int of = df.rc_order[f], oq = dq.rc_order[f];
        on |= of || oq;
        eq &= of == oq;
        for (int i = 0; i < of && i < oq; i++) {
            int d = abs(df.rc[f][i] - dq.rc[f][i]);
            eq &= !d;
            max_step = d > max_step ? d : max_step;
        }
    }
    if (!on)
        return;
    used++;
    if (!eq)
        return;
    same++;
    for (int i = 0; i < ns; i++) {
        double d = q[i] / 16. - y[i];
        sig += (double)y[i] * y[i], err += d * d;
    }
}

static void run_signal(enum lc3_dt dt, enum lc3_srate sr, int nbytes, const int16_t *pcm, long n, int stride)
{
    int ns = lc3_ns(dt, sr);
    float x[480], xd[480] = { 0 };

    for (long f = 0; (f + 1) * ns <= n; f++) {
        for (int i = 0; i < ns; i++)
            x[i] = pcm[(f * ns + i) * stride];
        check_frame(dt, sr, nbytes, x, xd);
    }
}

static void generated(enum lc3_dt dt, enum lc3_srate sr, int nbytes)
{
    enum { N = 48000 * 4 };
    static int16_t pcm[N];
    srand(11);

    for (int s = 0; s < 5; s++) {
        for (long i = 0; i < N; i++) {
            double t = i, v, noise = rand() % 20001 / 10000. - 1;
            switch (s) {
            case 0: v = 30000 * noise * exp(-(i % 3700) * 4e-3); break;
            case 1: v = 3000 * noise + (i % 1511 == 0 ? 25000 : 0); break;
            case 2: v = i % 211 == 0 ? 30000 : 5 * noise; break;
            case 3: v = 32767 * (sin(t * 0.3) > 0 ? 1 : -1) * (i % 9600 < 2000); break;
            default: v = 8000 * sin(t * 0.05) + 4000 * noise * exp(-(i % 5000) * 2e-3); break;
            }
            pcm[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        run_signal(dt, sr, nbytes, pcm, N, 1);
    }
}

/* prints the statistics gathered since the last call and clears them; returns 1 when they pass the gate */
static int report(const char *what)
{
    double share = used ? (double)same / used : 0, snr = 10 * log10(sig / (err + 1e-9));
    int ok = used > 0 && share >= MIN_SAME && snr >= MIN_SNR;
    printf("TNS int vs float, %s: %ld frames, %ld with a filter, same data %.2f%%, largest step %ld, SNR %.1f dB  %s\n",
           what, frames, used, 100 * share, max_step, snr, ok ? "ok" : "FAIL");
    frames = used = same = max_step = 0;
    sig = err = 0;
    return ok;
}

int main(int argc, char **argv)
{
    int ok = 1;

    for (enum lc3_dt dt = LC3_DT_7M5; argc < 2 && dt <= LC3_DT_10M; dt++)
        for (int w = 0; w < 2; w++) {
            for (enum lc3_srate sr = LC3_SRATE_8K; sr <= LC3_SRATE_48K; sr++)
                generated(dt, sr, w ? 40 : 120);
            char what[64];
            snprintf(what, sizeof(what), "%s, %s", dt == LC3_DT_7M5 ? "7.5 ms" : "10 ms", w ? "40 B (weighted)" : "120 B");
            ok &= report(what);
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
        for (int w = 0; w < 2; w++) {
            run_signal(LC3_DT_10M, LC3_SRATE_48K, w ? 40 : 120, pcm, n / 2, 2);
            ok &= report(argv[a]);
        }
        free(pcm);
    }

    printf("TNS ACCURACY GATE: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
