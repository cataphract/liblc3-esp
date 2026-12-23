/* The integer LTPF analysis of the fast encoder (lc3_ltpf_analyse_fx) against the float one (lc3_ltpf_analyse), on the
 * same samples, 7.5 and 10 ms frames at every rate: the share of frames with the same pitch flag, with the same
 * activation, and with the same pitch index among the frames where both have a pitch. With arguments, each is a raw
 * 16-bit 48 kHz stereo PCM file (the first channel is used); else the signals are generated.
 * Only the frames above MIN_RMS at 12.8 kHz count: the float analysis rounds its correlations by 6 bits, which decides
 * between lags in quieter frames, where the integer one keeps those bits.
 * Gate: MIN_FLAG of the frames with the same pitch flag and with the same activation, MIN_PITCH of the pitch indexes at
 * most 1 away. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ltpf.h"
#include "tables.h"

#define MIN_RMS    100.
#define MIN_FLAG   0.99
#define MIN_PITCH  0.98

static long frames, present, active, both, same_present, same_active, same_pitch, near_pitch;

static void run_signal(enum lc3_dt dt, enum lc3_srate sr, const int16_t *pcm, long n, int stride)
{
    static lc3_ltpf_analysis_t a;
    static lc3_ltpf_analysis_fx_t b;
    int16_t work[LC3_LTPF_ANALYSE_FX_WORK];
    int32_t mem[(480 + 60) / 2] = { 0 };
    int16_t *x = (int16_t *)mem + 60;
    int ns = lc3_ns(dt, sr);

    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));

    for (long f = 0; (f + 1) * ns <= n; f++) {
        lc3_ltpf_data_t da = { 0 }, db = { 0 };
        for (int i = 0; i < ns; i++)
            x[i] = pcm[(f * ns + i) * stride];

        bool pa = lc3_ltpf_analyse(dt, sr, &a, x, &da);
        bool pb = lc3_ltpf_analyse_fx(dt, sr, &b, x, &db, work);
        memmove((int16_t *)mem, (int16_t *)mem + ns, 60 * sizeof(int16_t));

        int n = (1 + dt) * 32;
        const int16_t *y = a.x_12k8 + 384 - n - (dt == LC3_DT_7M5 ? 44 : 24);
        double e = 0;
        for (int i = 0; i < n; i++)
            e += (double)y[i] * y[i];
        if (e < MIN_RMS * MIN_RMS * n)
            continue;

        frames++, present += pa, active += da.active;
        same_present += pa == pb;
        same_active += da.active == db.active;
        if (pa && pb) {
            both++;
            same_pitch += da.pitch_index == db.pitch_index;
            near_pitch += abs(da.pitch_index - db.pitch_index) <= 1;
        }
    }
}

static void generated(enum lc3_dt dt, enum lc3_srate sr, int hz)
{
    enum { N = 48000 * 4 };
    static int16_t pcm[N];
    srand(7);

    for (int s = 0; s < 5; s++) {
        double ph = 0;
        for (long i = 0; i < N; i++) {
            double t = (double)i / hz, noise = rand() % 20001 / 10000. - 1, v;
            double f0 = 70 + 150 * (1 + sin(t * (1 + s)));
            ph += 2 * M_PI * f0 / hz;
            switch (s) {
            case 0: v = 6000 * (sin(ph) + sin(2*ph) + sin(3*ph)) + 300 * noise; break;
            case 1: v = 12000 * pow(0.5 + 0.5 * sin(ph), 8) * (0.5 + 0.5 * sin(9 * t)) + 400 * noise; break;
            case 2: v = 9000 * noise; break;
            case 3: v = 30000 * (sin(ph) > 0.7) * (fmod(t, 1.) < 0.6) + 20 * noise; break;
            default: v = 40 * sin(ph) + 6 * noise; break;
            }
            pcm[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        run_signal(dt, sr, pcm, N, 1);
    }
}

/* prints the statistics gathered since the last call and clears them; returns 1 when they pass the gate */
static int report(const char *what)
{
    int ok = (both > 0 || !frames) && same_present >= MIN_FLAG * frames && same_active >= MIN_FLAG * frames &&
             near_pitch >= MIN_PITCH * both;
    printf("LTPF int vs float, %s: %ld frames, %ld with a pitch, %ld active; same pitch flag %.2f%%, same activation "
           "%.2f%%, same index %.2f%%, within 1 %.2f%%  %s\n", what, frames, present, active,
           100. * same_present / frames, 100. * same_active / frames, both ? 100. * same_pitch / both : 0,
           both ? 100. * near_pitch / both : 0, ok ? "ok" : "FAIL");
    frames = present = active = both = same_present = same_active = same_pitch = near_pitch = 0;
    return ok;
}

int main(int argc, char **argv)
{
    static const int hz[] = { 8000, 16000, 24000, 32000, 48000 };
    int ok = 1;

    for (enum lc3_dt dt = LC3_DT_7M5; argc < 2 && dt <= LC3_DT_10M; dt++)
        for (enum lc3_srate sr = LC3_SRATE_8K; sr <= LC3_SRATE_48K; sr++) {
            char what[64];
            generated(dt, sr, hz[sr]);
            snprintf(what, sizeof(what), "%s, %d Hz", dt == LC3_DT_7M5 ? "7.5 ms" : "10 ms", hz[sr]);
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
        run_signal(LC3_DT_10M, LC3_SRATE_48K, pcm, n / 2, 2);
        ok &= report(strrchr(argv[a], '/') ? strrchr(argv[a], '/') + 1 : argv[a]);
        free(pcm);
    }

    printf("LTPF ACCURACY GATE: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
