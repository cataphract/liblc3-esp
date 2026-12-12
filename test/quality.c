/* Quality gate for the fast (integer) LC3 encoder.
 *
 * For each signal and codec configuration: encode with the reference float encoder (lc3_fast_encode 0) and with the
 * fast encoder (lc3_fast_encode 1), decode both with the same unmodified reference decoder, and compare each against
 * the original: SNR, segmental SNR and log-spectral distance. The fast encoder FAILS the gate if it is worse than the
 * reference by more than the limits below (a result above the transparency threshold always passes). Exit 0 = pass.
 *   quality [--negative-control]
 *
 * Signals are generated here (no audio files): a music-like mix, a speech-like pulse train, white-ish noise, a sweep.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lc3.h"

extern int lc3_fast_encode;
extern int lc3_fast_decode;

/* ---- limits: how much worse than the reference encoder the fast one may be ---- */
#define MAX_SNR_LOSS_DB     2.0   /* overall SNR */
#define MAX_SEGSNR_LOSS_DB  2.5   /* segmental SNR (20 ms, clamped -10..35 dB) */
#define MAX_LSD_RISE_DB     1.0   /* log-spectral distance, 20 bands */
#define TRANSPARENT_DB      30.0  /* above this SNR the loss is not audible: a larger drop from a higher reference is fine */

#define SECONDS 5

static unsigned rng_state = 12345;
static double rnd(void) { rng_state = rng_state * 1664525u + 1013904223u; return (rng_state >> 8) / 16777216.0 - 0.5; }

static void gen_music(short *x, long n, int fs)
{
    double ph[6] = {0}, lp = 0;
    for (long i = 0; i < n; i++) {
        double t = (double)i / fs;
        double f0 = 220.0 * (1.0 + 0.01 * sin(2 * M_PI * 5.0 * t));
        double v = 0;
        for (int h = 1; h <= 6; h++) { ph[h-1] += 2 * M_PI * f0 * h / fs; v += sin(ph[h-1]) / h; }
        lp += 0.12 * (rnd() * 2 - lp);                /* low-passed noise */
        double env = 0.6 + 0.4 * (fmod(t, 0.5) < 0.05 ? 1.0 : exp(-fmod(t, 0.5) * 4));
        v = 7000 * v * env + 6000 * lp + 1500 * rnd();
        if (fmod(t, 0.7) < 0.004) v += 9000 * rnd();  /* click / transient */
        x[i] = (short)fmax(-32768, fmin(32767, v));
    }
}

static void gen_speech(short *x, long n, int fs)
{
    double s1 = 0, s2 = 0, s3 = 0, ph = 0;
    for (long i = 0; i < n; i++) {
        double t = (double)i / fs;
        double f0 = 120 + 30 * sin(2 * M_PI * 1.3 * t);
        ph += f0 / fs; if (ph >= 1) ph -= 1;
        double e = ph < 0.03 ? 1.0 : 0.0;
        e += 0.02 * rnd();
        /* three resonators (formants) */
        double F[3] = {600 + 200 * sin(t * 3), 1500, 2600}, r = 0.97;
        double y1 = e + 2 * r * cos(2 * M_PI * F[0] / fs) * s1 - r * r * s2; s2 = s1; s1 = y1;
        double y2 = y1 + 2 * r * cos(2 * M_PI * F[1] / fs) * s3 - r * r * 0; s3 = y2 * 0.0 + s3 * 0;
        double v = (y1 + 0.3 * y2) * 900 * (fmod(t, 1.2) < 0.9 ? 1 : 0.1);
        x[i] = (short)fmax(-32768, fmin(32767, v));
    }
}

static void gen_noise(short *x, long n, int fs) { (void)fs; for (long i = 0; i < n; i++) x[i] = (short)(9000 * rnd() * 2); }

static void gen_sweep(short *x, long n, int fs)
{
    double ph = 0;
    for (long i = 0; i < n; i++) {
        double t = (double)i / (fs * SECONDS), f = 100 * pow(0.45 * fs / 100.0, t);
        ph += 2 * M_PI * f / fs; x[i] = (short)(12000 * sin(ph));
    }
}

/* ---- metrics ---- */
static int best_lag(const short *a, const short *b, long n)
{
    double best = -1e30; int bl = 0;
    for (int lag = 0; lag < 1200; lag++) {
        double c = 0; for (long i = 20000; i < n - 3000; i += 5) c += (double)a[i] * b[i + lag];
        if (c > best) { best = c; bl = lag; }
    }
    return bl;
}

static double snr(const short *a, const short *b, long n)
{
    double sp = 0, np = 0;
    for (long i = 20000; i < n - 3000; i++) { double d = (double)a[i] - b[i]; sp += (double)a[i] * a[i]; np += d * d; }
    return 10 * log10(sp / (np + 1e-9));
}

static double segsnr(const short *a, const short *b, long n, int fs)
{
    int seg = fs / 50; double acc = 0; int cnt = 0;
    for (long s = 20000; s + seg < n - 3000; s += seg) {
        double sp = 0, np = 0;
        for (int i = 0; i < seg; i++) { double d = (double)a[s+i] - b[s+i]; sp += (double)a[s+i] * a[s+i]; np += d * d; }
        if (sp < 1e4 * seg * 0.01) continue;             /* skip silence */
        double v = 10 * log10(sp / (np + 1e-9)); v = fmax(-10, fmin(35, v)); acc += v; cnt++;
    }
    return cnt ? acc / cnt : 0;
}

static double lsd(const short *a, const short *b, long n, int fs)
{
    enum { N = 256, NB = 20 };
    static double win[N]; static int init;
    if (!init) { for (int i = 0; i < N; i++) win[i] = 0.5 - 0.5 * cos(2 * M_PI * i / N); init = 1; }
    static double cs[N/2][N], sn[N/2][N]; static int tinit;
    if (!tinit) { for (int k = 0; k < N/2; k++) for (int i = 0; i < N; i++) { cs[k][i] = cos(2*M_PI*k*i/N); sn[k][i] = sin(2*M_PI*k*i/N); } tinit = 1; }
    double acc = 0; long cnt = 0;
    for (long s = 20000; s + N < n - 3000; s += N * 3) {
        double ea[NB] = {0}, eb[NB] = {0};
        for (int k = 1; k < N/2; k++) {
            double ar = 0, ai = 0, br = 0, bi = 0;
            for (int i = 0; i < N; i++) { double w = win[i]; ar += w*a[s+i]*cs[k][i]; ai += w*a[s+i]*sn[k][i]; br += w*b[s+i]*cs[k][i]; bi += w*b[s+i]*sn[k][i]; }
            int band = k * NB / (N/2);
            ea[band] += ar*ar + ai*ai; eb[band] += br*br + bi*bi;
        }
        for (int q = 0; q < NB; q++) {
            if (ea[q] < 1e8) continue;                     /* below the audible floor of the signal: ignore */
            double d = 10 * log10((eb[q] + 1) / ea[q]); acc += d * d; cnt++;
        }
    }
    (void)fs;
    return cnt ? sqrt(acc / cnt) : 0;
}

/* ---- coding ---- */
/* fs = the codec rate. 44.1 kHz material runs through the 48 kHz codec on 480-sample frames (10.884 ms): that is exactly how
 * Bluetooth LC3 defines 44.1 kHz (BAP 44_2: 130 octets per 10.884 ms), so the encoder under test is the same one. */
static void run(const short *in, short *out, long n, int dt, int fs, int bytes, int fast)
{
    lc3_fast_encode = fast;
    lc3_fast_decode = 0;   /* both streams decoded by the reference decoder */
    void *em = malloc(lc3_encoder_size(dt, fs)), *dm = malloc(lc3_decoder_size(dt, fs));
    lc3_encoder_t e = lc3_setup_encoder(dt, fs, 0, em);
    lc3_decoder_t d = lc3_setup_decoder(dt, fs, 0, dm);
    if (!e || !d) { fprintf(stderr, "setup error\n"); exit(2); }
    int nf = lc3_frame_samples(dt, fs); unsigned char fr[400];
    for (long k = 0; (k + 1) * nf <= n; k++) {
        if (lc3_encode(e, LC3_PCM_FORMAT_S16, in + k * nf, 1, bytes, fr) != 0) { fprintf(stderr, "encode error\n"); exit(2); }
        if (lc3_decode(d, fr, bytes, LC3_PCM_FORMAT_S16, out + k * nf, 1) < 0) { fprintf(stderr, "decode error\n"); exit(2); }
    }
    free(em); free(dm);
}

int main(int argc, char **argv)
{
    const int negative_control = argc > 1 && !strcmp(argv[1], "--negative-control");  /* fast side gets 40 % fewer bytes: must FAIL */
    struct { int dt, fs, codec_fs, bytes; } cfg[] = {
        {10000, 48000, 48000, 120}, {10000, 48000, 48000, 100}, {10000, 44100, 48000, 130}, {10000, 44100, 48000, 100},
        {10000, 24000, 24000, 60}, {10000, 16000, 16000, 40}, {7500, 48000, 48000, 90}, {7500, 16000, 16000, 30}};
    struct { const char *name; void (*gen)(short *, long, int); } sig[] =
        {{"music", gen_music}, {"speech", gen_speech}, {"noise", gen_noise}, {"sweep", gen_sweep}};
    int failures = 0;

    printf("%-5s %-6s %-7s %-8s | %8s %8s %8s | %8s %8s %8s | verdict\n", "ms", "rate", "bytes", "signal", "SNR ref", "segSNR", "LSD", "SNR fast", "segSNR", "LSD");
    for (int c = 0; c < (int)(sizeof cfg / sizeof cfg[0]); c++) {
        long n = (long)cfg[c].fs * SECONDS;
        short *in = malloc(n * 2), *o0 = calloc(n, 2), *o1 = calloc(n, 2);
        for (int s = 0; s < 4; s++) {
            rng_state = 777; sig[s].gen(in, n, cfg[c].fs);
            memset(o0, 0, n * 2); memset(o1, 0, n * 2);
            run(in, o0, n, cfg[c].dt, cfg[c].codec_fs, cfg[c].bytes, 0);
            int starved = cfg[c].bytes * 6 / 10 < 20 ? 20 : cfg[c].bytes * 6 / 10;   /* 20 bytes: the LC3 minimum */
            run(in, o1, n, cfg[c].dt, cfg[c].codec_fs, negative_control ? starved : cfg[c].bytes, 1);
            int l0 = best_lag(in, o0, n), l1 = best_lag(in, o1, n);
            double s0 = snr(in, o0 + l0, n), g0 = segsnr(in, o0 + l0, n, cfg[c].fs), d0 = lsd(in, o0 + l0, n, cfg[c].fs);
            double s1 = snr(in, o1 + l1, n), g1 = segsnr(in, o1 + l1, n, cfg[c].fs), d1 = lsd(in, o1 + l1, n, cfg[c].fs);
            int ok = (s0 - s1 <= MAX_SNR_LOSS_DB || s1 >= TRANSPARENT_DB) && (g0 - g1 <= MAX_SEGSNR_LOSS_DB || g1 >= TRANSPARENT_DB) &&
                     (d1 - d0 <= MAX_LSD_RISE_DB);
            printf("%-5g %-6d %-7d %-8s | %8.2f %8.2f %8.2f | %8.2f %8.2f %8.2f | %s\n", cfg[c].dt / 1000.0, cfg[c].fs, cfg[c].bytes, sig[s].name, s0, g0, d0, s1, g1, d1, ok ? "ok" : "FAIL");
            failures += !ok;
        }
        free(in); free(o0); free(o1);
    }
    printf("limits: SNR loss <= %.1f dB, segSNR loss <= %.1f dB (both waived above %.0f dB), LSD rise <= %.1f dB\n", MAX_SNR_LOSS_DB, MAX_SEGSNR_LOSS_DB, TRANSPARENT_DB, MAX_LSD_RISE_DB);
    printf("%s (%d failing)\n", failures ? "QUALITY GATE: FAIL" : "QUALITY GATE: PASS", failures);
    return failures ? 1 : 0;
}
