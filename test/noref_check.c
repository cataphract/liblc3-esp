/* Copyright 2026 cataphract. Licensed under the Apache License, Version 2.0. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "lc3.h"
/* Checks of LC3_REFERENCE_PATHS: noref_check is built twice from this source, against a library with the reference
 * paths (LC3_REFERENCE_PATHS 1) and one without (0), and test/noref.sh compares what it prints.
 *   1. the bitstreams of the fast encoder (lc3_fast_encode 1: 7.5 and 10 ms, 8 to 48 kHz, and 48 kHz PCM coded at
 *      16 and 32 kHz) and the PCM of the fast decoder (lc3_fast_decode 1, 5 % lost frames, random payloads as well
 *      as encoded frames) are hashed: the two builds must print the same hashes
 *   2. the configurations only the reference code serves: noref_check prints "refused" for each setup call that
 *      returned NULL and "served" for each that returned a codec, and the lc3_encode() status with lc3_fast_encode
 *      0 after a setup with 1; test/noref.sh expects all of them refused with 0, all served with 1
 *   3. configurations the fast paths do not serve: the setup returns NULL in both builds ("rejected").
 * Usage: noref_check  (LC3_REFERENCE_PATHS must be given as -D, as for the library) */
extern int lc3_fast_encode;
extern int lc3_fast_decode;

static uint64_t h = 1469598103934665603ull;
static void feed(const void *p, int n)
{
    for (int i = 0; i < n; i++) { h ^= ((const uint8_t *)p)[i]; h *= 1099511628211ull; }
}
static void feed_int(int v) { feed(&v, sizeof v); }

static void signal_frame(int16_t *pcm, int ns, int sr, int f, int sig, unsigned *seed, double *ph)
{
    for (int i = 0; i < ns; i++) {
        double t = (f * ns + i) / (double)sr, v;
        *seed = *seed * 1664525u + 1013904223u;
        double nz = ((*seed >> 16) & 0xffff) / 32768.0 - 1;
        switch (sig) {
        case 0: v = 9000 * sin(2 * M_PI * 440 * t) + 5000 * sin(2 * M_PI * 1500 * t) + 800 * nz; break;
        case 1: v = 14000 * nz * (0.3 + 0.7 * sin(t * 7) * sin(t * 7)); break;
        default: *ph += 2 * M_PI * (185 + 35 * sin(t * 4)) / sr; v = 0;
            for (int k = 1; k <= 12; k++) v += 2500.0 / k * sin(k * *ph);
            break;
        }
        pcm[i] = (int16_t)v;
    }
}

/* fast encoder bitstreams, decoded at lc3_fast_decode 1 (at the coded rate); returns nothing, feeds the hash */
static void encode_decode(void)
{
    struct { int dt, sr, pcm, nbytes; } c[] = {
        { 10000, 48000, 48000, 120 }, { 10000, 32000, 32000, 80 }, { 10000, 24000, 24000, 60 },
        { 10000, 16000, 16000, 40 }, { 10000, 8000, 8000, 20 },
        { 7500, 48000, 48000, 90 }, { 7500, 32000, 32000, 60 }, { 7500, 24000, 24000, 45 },
        { 7500, 16000, 16000, 30 }, { 7500, 8000, 8000, 20 },
        { 10000, 16000, 48000, 40 }, { 7500, 32000, 48000, 60 },
    };
    unsigned seed = 12345, ls = 777;
    lc3_fast_encode = 1;
    lc3_fast_decode = 1;
    for (int k = 0; k < (int)(sizeof(c) / sizeof(*c)); k++) for (int sig = 0; sig < 3; sig++) {
        int dt = c[k].dt, sr = c[k].sr, sp = c[k].pcm, nbytes = c[k].nbytes;
        int ns_pcm = lc3_frame_samples(dt, sp), ns = lc3_frame_samples(dt, sr);
        void *emem = malloc(lc3_encoder_size(dt, sp)), *dmem = malloc(lc3_decoder_size(dt, sr));
        lc3_encoder_t e = lc3_setup_encoder(dt, sr, sp, emem);
        lc3_decoder_t d = lc3_setup_decoder(dt, sr, 0, dmem);
        if (!e || !d) { printf("FAIL: fast configuration refused (%d us, %d Hz, PCM %d Hz)\n", dt, sr, sp); exit(1); }
        double ph = 0;
        for (int f = 0; f < 300; f++) {
            int16_t pcm[480]; uint8_t out[400];
            signal_frame(pcm, ns_pcm, sp, f, sig, &seed, &ph);
            if (lc3_encode(e, LC3_PCM_FORMAT_S16, pcm, 1, nbytes, out)) { printf("FAIL: lc3_encode\n"); exit(1); }
            feed(out, nbytes);
            ls = ls * 1664525u + 1013904223u;
            feed_int(lc3_decode(d, (ls >> 8) % 1000 < 50 ? NULL : out, nbytes, LC3_PCM_FORMAT_S16, pcm, 1));
            feed(pcm, ns * 2);
        }
        free(emem); free(dmem);
    }
}

/* the decoder on random payloads: 7.5 and 10 ms, all rates, returned statuses and PCM */
static void random_payloads(void)
{
    int dts[] = {7500, 10000}, rates[] = {48000, 32000, 24000, 16000, 8000};
    unsigned seed = 4242;
    lc3_fast_decode = 1;
    for (int d = 0; d < 2; d++) for (int r = 0; r < 5; r++) {
        int dt = dts[d], sr = rates[r], ns = lc3_frame_samples(dt, sr);
        void *dmem = malloc(lc3_decoder_size(dt, sr));
        lc3_decoder_t dec = lc3_setup_decoder(dt, sr, 0, dmem);
        if (!dec) { printf("FAIL: fast decoder refused (%d us, %d Hz)\n", dt, sr); exit(1); }
        for (int f = 0; f < 200; f++) {
            uint8_t in[400]; int16_t pcm[480];
            int nbytes = 20 + (seed >> 8) % 100;
            for (int i = 0; i < nbytes; i++) { seed = seed * 1664525u + 1013904223u; in[i] = seed >> 24; }
            seed = seed * 1664525u + 1013904223u;
            feed_int(lc3_decode(dec, (seed >> 8) % 1000 < 100 ? NULL : in, nbytes, LC3_PCM_FORMAT_S16, pcm, 1));
            feed(pcm, ns * 2);
        }
        free(dmem);
    }
}

/* setup calls only the reference code serves; prints "served" or "refused" for each */
static void reference_only(void)
{
    static char emem[40000], dmem[40000];
    struct { const char *what; int enc, dec_fast, dt, sr, pcm, dec; } c[] = {
        { "encoder lc3_fast_encode 0",   0, 1, 10000, 48000,     0, 0 },
        { "encoder lc3_fast_encode 0, 7.5 ms", 0, 1, 7500, 48000, 0, 0 },
        { "decoder lc3_fast_decode 0",   1, 0, 10000, 48000,     0, 1 },
        { "decoder lc3_fast_decode 0, resampling 16k/48k", 1, 0, 10000, 16000, 48000, 1 },
    };
    for (int i = 0; i < (int)(sizeof(c) / sizeof(*c)); i++) {
        lc3_fast_encode = c[i].enc;
        lc3_fast_decode = c[i].dec_fast;
        void *p = c[i].dec ? (void *)lc3_setup_decoder(c[i].dt, c[i].sr, c[i].pcm, dmem)
                           : (void *)lc3_setup_encoder(c[i].dt, c[i].sr, c[i].pcm, emem);
        printf("%s: %s\n", c[i].what, p ? "served" : "refused");
    }
    /* lc3_fast_encode cleared after the setup: lc3_encode() refuses without the reference paths */
    lc3_fast_encode = 1;
    lc3_encoder_t e = lc3_setup_encoder(10000, 48000, 0, emem);
    int16_t pcm[480] = { 0 };
    uint8_t out[120];
    lc3_fast_encode = 0;
    printf("encode with lc3_fast_encode 0 after a setup with 1: %s\n",
           lc3_encode(e, LC3_PCM_FORMAT_S16, pcm, 1, 120, out) ? "refused" : "served");
}

/* setup calls the fast paths do not serve: refused in every build (no fallback to the reference code) */
static void fast_unserved(void)
{
    static char emem[40000], dmem[40000];
    struct { const char *what; int dec, dt, sr, pcm; } c[] = {
        { "fast decoder, resampling 16k/48k", 1, 10000, 16000, 48000 },
        { "fast decoder, 5 ms",               1,  5000, 48000,     0 },
        { "fast encoder, 5 ms",               0,  5000, 48000,     0 },
        { "fast encoder, PCM 16k coded 48k",  0, 10000, 48000, 16000 },
    };
    lc3_fast_encode = 1;
    lc3_fast_decode = 1;
    for (int i = 0; i < (int)(sizeof(c) / sizeof(*c)); i++) {
        void *p = c[i].dec ? (void *)lc3_setup_decoder(c[i].dt, c[i].sr, c[i].pcm, dmem)
                           : (void *)lc3_setup_encoder(c[i].dt, c[i].sr, c[i].pcm, emem);
        printf("%s: %s\n", c[i].what, p ? "accepted (FAIL)" : "rejected");
    }
}

/* the LC3_ENCODER_MEM_T / LC3_DECODER_MEM_T types of lc3.h must hold what the library asks for */
static void mem_types(void)
{
    if (sizeof(lc3_encoder_mem_16k_t) < lc3_encoder_size(10000, 16000) || sizeof(lc3_encoder_mem_48k_t) < lc3_encoder_size(10000, 48000) ||
        sizeof(lc3_decoder_mem_16k_t) < lc3_decoder_size(10000, 16000) || sizeof(lc3_decoder_mem_48k_t) < lc3_decoder_size(10000, 48000)) {
        printf("FAIL: the LC3_*_MEM_T types are smaller than lc3_encoder_size() / lc3_decoder_size()\n"); exit(1);
    }
}

int main(void)
{
    mem_types();
    encode_decode();
    random_payloads();
    printf("hash %016llx\n", (unsigned long long)h);
    reference_only();
    fast_unserved();
    return 0;
}
