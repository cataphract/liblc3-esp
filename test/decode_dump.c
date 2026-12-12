/* Copyright 2026 cataphract. Licensed under the Apache License, Version 2.0. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <stdint.h>
#include "lc3.h"
/* Prints one FNV-1a hash over the PCM decoded (5 % of the frames lost) from the bitstreams of generated signals,
 * encoded by the reference encoder: decode_dump [FAST], FAST the lc3_fast_decode value (default 0)
 * The reference build has no lc3_fast_encode nor lc3_fast_decode; these weak definitions keep the same source
 * buildable there. */
int lc3_fast_encode __attribute__((weak));
int lc3_fast_decode __attribute__((weak));
static uint64_t h = 1469598103934665603ull;
static void feed(const void *p, int n)
{
    for (int i = 0; i < n; i++) { h ^= ((const uint8_t *)p)[i]; h *= 1099511628211ull; }
}
int main(int argc, char **argv)
{
    lc3_fast_encode = 0;
    lc3_fast_decode = argc > 1 ? atoi(argv[1]) : 0;
    int dts[] = {10000, 7500}, rates[] = {48000, 32000, 24000, 16000}, sizes[] = {120, 80, 60, 40};
    unsigned seed = 12345, ls = 777;
    for (int d = 0; d < 2; d++) for (int r = 0; r < 4; r++) for (int sig = 0; sig < 3; sig++) {
        int dt = dts[d], sr = rates[r], nbytes = sizes[r] * (d ? 3 : 4) / 4, ns = lc3_frame_samples(dt, sr);
        void *emem = malloc(lc3_encoder_size(dt, sr)), *dmem = malloc(lc3_decoder_size(dt, sr));
        lc3_encoder_t e = lc3_setup_encoder(dt, sr, 0, emem);
        lc3_decoder_t dec = lc3_setup_decoder(dt, sr, 0, dmem);
        double ph = 0;
        for (int f = 0; f < 300; f++) {
            int16_t pcm[480]; uint8_t out[400];
            for (int i = 0; i < ns; i++) {
                double t = (f * ns + i) / (double)sr, v;
                seed = seed * 1664525u + 1013904223u;
                double nz = ((seed >> 16) & 0xffff) / 32768.0 - 1;
                switch (sig) {
                case 0: v = 9000 * sin(2 * M_PI * 440 * t) + 5000 * sin(2 * M_PI * 1500 * t) + 800 * nz; break;
                case 1: v = 14000 * nz * (0.3 + 0.7 * sin(t * 7) * sin(t * 7)); break;
                default: ph += 2 * M_PI * (185 + 35 * sin(t * 4)) / sr; v = 0;
                    for (int k = 1; k <= 12; k++) v += 2500.0 / k * sin(k * ph);
                    break;
                }
                pcm[i] = (int16_t)v;
            }
            lc3_encode(e, LC3_PCM_FORMAT_S16, pcm, 1, nbytes, out);
            ls = ls * 1664525u + 1013904223u;
            lc3_decode(dec, (ls >> 8) % 1000 < 50 ? NULL : out, nbytes, LC3_PCM_FORMAT_S16, pcm, 1);
            feed(pcm, ns * 2);
        }
        free(emem); free(dmem);
    }
    printf("%016llx\n", (unsigned long long)h);
    return 0;
}
