/* Copyright 2026 cataphract. Licensed under the Apache License, Version 2.0. */
/* Gate of the fast decoder (lc3_fast_decode 1) against the reference decoder (0), on the same bitstreams encoded by
 * the reference encoder from generated signals:
 *   - SNR of the fast output against the reference output >= 70 dB and max deviation <= 16 LSB, in 16-bit PCM, for
 *     7.5 and 10 ms frames at 16, 24, 32 and 48 kHz, mono and stereo, without loss and with 5 % of the frames lost
 *     (packet loss concealment); 24-bit PCM: SNR >= 70 dB
 *   - the fast output must differ from the reference output somewhere (else this gate would be blind)
 *   - the fast decoder does not serve a PCM rate other than the coded rate: its setup returns NULL
 *   - random payloads: both decoders return the same status, SNR of the fast output >= 70 dB
 * Exit status is non-zero on any failure. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "lc3.h"
#include "lc3_fast.h"

#define NFRAMES 300

static unsigned seed;
static double nz(void) { seed = seed * 1664525u + 1013904223u; return ((seed >> 8) & 0xffff) / 32768.0 - 1; }

/* signals: 0 tones and noise, 1 modulated noise, 2 sweep, 3 bursts, 4 voiced (150-220 Hz harmonics, for LTPF) */
static void gen(int sig, int16_t *x, long n, int nch, int sr)
{
    double ph = 0, ph2 = 0;
    for (long i = 0; i < n; i++) {
        double t = i / (double)sr, v;
        switch (sig) {
        case 0: v = 9000 * sin(2 * M_PI * 440 * t) + 5000 * sin(2 * M_PI * 1500 * t) * (0.5 + 0.5 * sin(t * 3))
                    + 800 * nz(); break;
        case 1: v = 14000 * nz() * (0.3 + 0.7 * sin(t * 7) * sin(t * 7)); break;
        case 2: ph += 2 * M_PI * (200 + 0.45 * sr * fmod(t, 1.0)) / sr; v = 12000 * sin(ph); break;
        case 3: v = fmod(t, 0.5) < 0.05 ? 20000 * nz() : 300 * nz(); break;
        default:
            ph2 += 2 * M_PI * (185 + 35 * sin(2 * M_PI * 0.7 * t)) / sr;
            v = 0;
            for (int k = 1; k <= 12; k++)
                v += 2500.0 / k * sin(k * ph2);
            v *= 0.6 + 0.4 * sin(2 * M_PI * 2 * t);
            break;
        }
        for (int c = 0; c < nch; c++)
            x[i * nch + c] = (int16_t)(c ? 0.7 * v : v);
    }
}

/* decodes the stream with the given decoder selection; lost frames (seeded) are passed as NULL */
static void decode_all(int fast, int dt_us, int sr, int sr_pcm, int nch, int nbytes, const uint8_t *bs,
    int nfr, int loss, enum lc3_pcm_format fmt, void *out, int *ret)
{
    lc3_fast_decode = fast;
    int ns = lc3_frame_samples(dt_us, sr_pcm), ss = fmt == LC3_PCM_FORMAT_S16 ? 2 : 4;
    lc3_decoder_t dec[2];
    void *mem[2];
    for (int c = 0; c < nch; c++) {
        mem[c] = malloc(lc3_decoder_size(dt_us, sr_pcm));
        dec[c] = lc3_setup_decoder(dt_us, sr, sr_pcm, mem[c]);
    }
    unsigned s = 777;
    for (int f = 0; f < nfr; f++) {
        s = s * 1664525u + 1013904223u;
        int lost = (int)((s >> 8) % 1000) < loss;
        for (int c = 0; c < nch; c++) {
            const uint8_t *in = bs + ((size_t)f * nch + c) * nbytes;
            int r = lc3_decode(dec[c], lost ? NULL : in, nbytes, fmt,
                (char *)out + ((size_t)f * ns * nch + c) * ss, nch);
            if (ret)
                ret[f * nch + c] = r;
        }
    }
    for (int c = 0; c < nch; c++)
        free(mem[c]);
    lc3_fast_decode = 0;
}

static int failures;

static void check(const char *what, double snr, long maxd, double snr_min, long maxd_max)
{
    int ok = snr >= snr_min && (maxd_max < 0 || maxd <= maxd_max);
    printf("  %-44s SNR %6.1f dB  max dev %5ld  %s\n", what, snr, maxd, ok ? "ok" : "FAIL");
    failures += !ok;
}

static void compare16(const int16_t *a, const int16_t *b, long n, double *snr, long *maxd, long *ndiff)
{
    double se = 0, sd = 0;
    *maxd = 0; *ndiff = 0;
    for (long i = 0; i < n; i++) {
        long d = (long)b[i] - a[i];
        se += (double)a[i] * a[i]; sd += (double)d * d;
        if (d) (*ndiff)++;
        if (labs(d) > *maxd) *maxd = labs(d);
    }
    *snr = sd ? 10 * log10(se / sd) : 200;
}

static void compare24(const int32_t *a, const int32_t *b, long n, double *snr, long *maxd)
{
    double se = 0, sd = 0;
    *maxd = 0;
    for (long i = 0; i < n; i++) {
        long d = (long)b[i] - a[i];
        se += (double)a[i] * a[i]; sd += (double)d * d;
        if (labs(d) > *maxd) *maxd = labs(d);
    }
    *snr = sd ? 10 * log10(se / sd) : 200;
}

int main(void)
{
    static const struct { int dt_us, sr, nch, nbytes; } cfg[] = {
        { 10000, 16000, 1, 40 }, { 10000, 16000, 1, 30 }, { 10000, 24000, 1, 60 }, { 10000, 32000, 2, 80 },
        { 10000, 48000, 2, 120 }, { 10000, 48000, 2, 100 }, { 10000, 48000, 1, 60 },
        { 7500, 16000, 1, 30 }, { 7500, 32000, 1, 60 }, { 7500, 48000, 2, 90 },
    };
    lc3_fast_encode = 0;   /* the streams come from the reference encoder (they carry LTPF and TNS data) */
    long ndiff_total = 0;

    for (unsigned k = 0; k < sizeof(cfg) / sizeof(*cfg); k++) {
        int dt_us = cfg[k].dt_us, sr = cfg[k].sr, nch = cfg[k].nch, nbytes = cfg[k].nbytes;
        int ns = lc3_frame_samples(dt_us, sr);
        long n = (long)NFRAMES * ns * nch;
        int16_t *x = malloc(n * 2), *a = malloc(n * 2), *b = malloc(n * 2);
        int32_t *a24 = malloc(n * 4), *b24 = malloc(n * 4);
        uint8_t *bs = malloc((size_t)NFRAMES * nch * nbytes);
        printf("%d us, %d Hz, %d ch, %d bytes\n", dt_us, sr, nch, nbytes);

        for (int sig = 0; sig < 5; sig++) {
            seed = 12345 + sig;
            gen(sig, x, (long)NFRAMES * ns, nch, sr);
            for (int c = 0; c < nch; c++) {
                void *mem = malloc(lc3_encoder_size(dt_us, sr));
                lc3_encoder_t e = lc3_setup_encoder(dt_us, sr, 0, mem);
                for (int f = 0; f < NFRAMES; f++)
                    lc3_encode(e, LC3_PCM_FORMAT_S16, x + (long)f * ns * nch + c, nch, nbytes,
                        bs + ((size_t)f * nch + c) * nbytes);
                free(mem);
            }
            for (int loss = 0; loss <= 50; loss += 50) {
                char what[64];
                double snr; long maxd, nd;
                decode_all(0, dt_us, sr, sr, nch, nbytes, bs, NFRAMES, loss, LC3_PCM_FORMAT_S16, a, NULL);
                decode_all(1, dt_us, sr, sr, nch, nbytes, bs, NFRAMES, loss, LC3_PCM_FORMAT_S16, b, NULL);
                compare16(a, b, n, &snr, &maxd, &nd);
                ndiff_total += nd;
                snprintf(what, sizeof(what), "signal %d, %2d %% lost, s16", sig, loss / 10);
                check(what, snr, maxd, 70, 16);
                if (sig == 4 && loss == 0) {
                    decode_all(0, dt_us, sr, sr, nch, nbytes, bs, NFRAMES, 0, LC3_PCM_FORMAT_S24, a24, NULL);
                    decode_all(1, dt_us, sr, sr, nch, nbytes, bs, NFRAMES, 0, LC3_PCM_FORMAT_S24, b24, NULL);
                    compare24(a24, b24, n, &snr, &maxd);
                    check("signal 4, s24", snr, maxd, 70, -1);
                }
            }
        }
        free(x); free(a); free(b); free(a24); free(b24); free(bs);
    }

    if (!ndiff_total) {
        printf("the fast decoder output equals the reference everywhere: lc3_fast_decode is not in effect\n");
        failures++;
    } else
        printf("fast output differs from the reference on %ld samples (the comparison sees the fast decoder)\n",
            ndiff_total);

    /* PCM rate other than the coded rate: the fast decoder refuses the setup */
    {
        void *mem = malloc(lc3_decoder_size(10000, 48000));
        lc3_fast_decode = 1;
        int refused = lc3_setup_decoder(10000, 16000, 48000, mem) == NULL;
        lc3_fast_decode = 0;
        printf("fast decoder, 16 kHz coded, 48 kHz PCM: %s\n", refused ? "setup refused, ok" : "FAIL (setup served)");
        failures += !refused;
        free(mem);
    }

    /* random payloads */
    {
        int nfr = 2000, nbytes = 120, ns = 480, ok = 1;
        uint8_t *bs = malloc((size_t)nfr * nbytes);
        int16_t *a = malloc((size_t)nfr * ns * 2), *b = malloc((size_t)nfr * ns * 2);
        int *ra = malloc(nfr * sizeof(int)), *rb = malloc(nfr * sizeof(int));
        seed = 99;
        for (long i = 0; i < (long)nfr * nbytes; i++)
            bs[i] = (uint8_t)(nz() * 128 + 128);
        decode_all(0, 10000, 48000, 48000, 1, nbytes, bs, nfr, 0, LC3_PCM_FORMAT_S16, a, ra);
        decode_all(1, 10000, 48000, 48000, 1, nbytes, bs, nfr, 0, LC3_PCM_FORMAT_S16, b, rb);
        int nvalid = 0;
        for (int f = 0; f < nfr; f++) {
            ok &= ra[f] == rb[f];
            nvalid += ra[f] == 0;
        }
        printf("random payloads: %d of %d decoded as valid, statuses %s\n", nvalid, nfr,
            ok ? "identical, ok" : "differ, FAIL");
        failures += !ok;
        double snr; long maxd, nd;
        compare16(a, b, (long)nfr * ns, &snr, &maxd, &nd);
        check("random payloads, s16", snr, maxd, 70, -1);
        free(bs); free(a); free(b); free(ra); free(rb);
    }

    printf(failures ? "FAST DECODER GATE: FAILED (%d)\n" : "FAST DECODER GATE: passed\n", failures);
    return failures != 0;
}
