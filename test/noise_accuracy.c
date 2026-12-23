/* Noise level of the fast encoder (estimate_noise_fx) against the float one, on random spectra with zero runs.
 *
 * The spectra are of two kinds: evenly spread values, and peaks with near-zero values between them (as in tonal
 * sound), where an error of a part of a unit in the quantized values shows in the level. Both functions are static, so
 * this file includes their source.
 *
 * Gate: the same level on at least MIN_SAME of the spectra. The others have a value on the limit of the zero runs, which
 * the two quantizers round to different sides. */
#include "../liblc3/src/spec.c"
#include <stdio.h>
#include <stdlib.h>

#define N_SPECTRA 20000
#define MIN_SAME  0.995

static double rnd(void) { return rand() / (RAND_MAX + 1.0); }

static int run(enum lc3_dt dt, enum lc3_srate sr, bool tonal)
{
    static int32_t x[LC3_MAX_NE], q[LC3_MAX_NE];
    static float xf[LC3_MAX_NE];
    int ne = lc3_ne(dt, sr), same = 0, levels[8] = { 0 };

    for (int k = 0; k < N_SPECTRA; k++) {
        int h = rand() % 13, g_int = rand() % 60, n;
        double step = unquantize_gain(g_int) * (16 << h), level = rnd();

        /* below the largest spectrum the encoder gives to the quantizer */
        if (step > 1 << 20) {
            k--;
            continue;
        }

        for (int i = 0; i < ne; i++) {
            double u = rnd(), v = tonal ? pow(u, 8) * level * 2 : u * level;
            if (rand() % 40 == 0)
                v = 1 + 5 * rnd();
            x[i] = (int32_t)(v * step) * (rand() & 1 ? 1 : -1);
            xf[i] = x[i] / (float)(16 << h);
        }

        int nf_max = 0;
        bool lsb_mode;
        quantize_nbits_fx(dt, sr, 400, g_int, x, h, q, &n, 1 << 18, &lsb_mode);
        if (rand() & 1)     /* the frames that run out of bits: large values in the tail */
            n = (n / 2) & ~1;
        quantize(dt, sr, g_int, xf, &nf_max);

        int a = estimate_noise(dt, (enum lc3_bandwidth)sr, false, xf, n);
        int b = estimate_noise_fx(dt, (enum lc3_bandwidth)sr, x, h, g_int, q, n);
        same += a == b;
        levels[a]++;
    }

    int used = 0;
    for (int i = 0; i < 8; i++)
        used += levels[i] > 0;

    bool ok = same >= MIN_SAME * N_SPECTRA && used >= 5;
    printf("noise level int vs float, %s ms, %d Hz, %s: same %.2f%%, %d levels seen  %s\n",
        dt == LC3_DT_7M5 ? "7.5" : "10", lc3_ns(dt, sr) * (dt == LC3_DT_7M5 ? 400 : 300) / 3, tonal ? "tonal" : "even",
        100.0 * same / N_SPECTRA, used, ok ? "ok" : "FAIL");
    return !ok;
}

int main(void)
{
    int fail = 0;
    lc3_spec_analyze_fx_ready();

    for (int i = 0; i < 8; i++)
        fail |= run(i & 1 ? LC3_DT_10M : LC3_DT_7M5, i & 2 ? LC3_SRATE_48K : LC3_SRATE_16K, i & 4);

    printf("NOISE LEVEL GATE: %s\n", fail ? "FAIL" : "PASS");
    return fail;
}
