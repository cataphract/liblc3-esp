#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "lc3.h"
/* Prints one FNV-1a hash over the bitstreams of generated signals, 7.5 and 10 ms frames: encode_dump [FAST], FAST
 * the lc3_fast_encode value (default 0). The reference build has no lc3_fast_encode; this weak definition keeps the
 * same source buildable there (it is ignored: pristine upstream always encodes like lc3_fast_encode 0). */
int lc3_fast_encode __attribute__((weak));
static uint64_t h = 1469598103934665603ull;
static void feed(const uint8_t *p, int n) { for (int i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; } }
int main(int argc, char **argv)
{
    lc3_fast_encode = argc > 1 ? atoi(argv[1]) : 0;
    int rates[] = {48000, 24000, 16000}, sizes[][5] = {{120, 100, 80, 60, 40}, {60, 50, 40, 30, 20}, {40, 34, 30, 24, 20}};
    unsigned seed = 12345;
    for (int d = 0; d < 2; d++)
    for (int r = 0; r < 3; r++) for (int bi = 0; bi < 5; bi++) for (int sig = 0; sig < 4; sig++) {
        int dt = d ? 7500 : 10000, sr = rates[r], ns = lc3_frame_samples(dt, sr);
        int nbytes = d ? (sizes[r][bi] * 3 / 4 < 20 ? 20 : sizes[r][bi] * 3 / 4) : sizes[r][bi];
        void *mem = malloc(lc3_encoder_size(dt, sr));
        lc3_encoder_t e = lc3_setup_encoder(dt, sr, 0, mem);
        if (!e) { printf("setup failed\n"); return 1; }
        double ph = 0;
        for (int f = 0; f < 400; f++) {
            int16_t pcm[480]; uint8_t out[400];
            for (int i = 0; i < ns; i++) {
                double t = (f * ns + i) / (double)sr, v;
                seed = seed * 1664525u + 1013904223u;
                double nz = ((seed >> 16) & 0xffff) / 32768.0 - 1;
                switch (sig) {
                case 0: v = 9000 * sin(2 * M_PI * 440 * t) + 5000 * sin(2 * M_PI * 1500 * t) * (0.5 + 0.5 * sin(t * 3)) + 800 * nz; break;
                case 1: v = 14000 * nz * (0.3 + 0.7 * sin(t * 7) * sin(t * 7)); break;
                case 2: ph += 2 * M_PI * (200 + 7000 * (f % 100) / 100.0) / sr; v = 12000 * sin(ph); break;
                default: v = (f % 50 < 5) ? 20000 * nz : 300 * nz; break;
                }
                pcm[i] = (int16_t)v;
            }
            lc3_encode(e, LC3_PCM_FORMAT_S16, pcm, 1, nbytes, out);
            feed(out, nbytes);
        }
        free(mem);
    }
    printf("%016llx\n", (unsigned long long)h);
    return 0;
}
