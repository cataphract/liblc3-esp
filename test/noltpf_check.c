/* Encodes generated signals with the fast encoder and prints, for each configuration, the size of the encoder state and
 * a hash of the bitstreams. Exits with 1 if a setup, an encoding or the decoding of a frame fails. Used by noltpf.sh. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "lc3.h"

static void config(int dt, int sr, int sr_pcm, int nbytes);
static int16_t signal_at(int kind, double t, unsigned *seed);

int main(void)
{
    static const int sr[] = { 8000, 16000, 24000, 32000, 48000 };
    for (int d = 0; d < 2; d++) {
        int dt = d ? 7500 : 10000;
        for (int r = 0; r < 5; r++)
            config(dt, sr[r], sr[r], d ? 30 : 40);
        config(dt, 16000, 48000, d ? 30 : 40);
        config(dt, 48000, 48000, d ? 82 : 109);
        config(dt, 48000, 48000, d ? 83 : 110);
        config(dt, 48000, 48000, d ? 90 : 120);
    }
    return 0;
}

static void config(int dt, int sr, int sr_pcm, int nbytes)
{
    uint64_t h = 1469598103934665603ull;
    unsigned seed = 1, size = lc3_encoder_size(dt, sr_pcm);
    int ns = lc3_frame_samples(dt, sr_pcm);
    for (int kind = 0; kind < 3; kind++) {
        void *em = malloc(size), *dm = malloc(lc3_decoder_size(dt, sr));
        lc3_encoder_t enc = lc3_setup_encoder(dt, sr, sr_pcm, em);
        lc3_decoder_t dec = lc3_setup_decoder(dt, sr, 0, dm);
        if (!enc || !dec)
            exit(1);
        for (int f = 0; f < 200; f++) {
            int16_t pcm[480];
            uint8_t out[400];
            for (int i = 0; i < ns; i++)
                pcm[i] = signal_at(kind, (f * ns + i) / (double)sr_pcm, &seed);
            if (lc3_encode(enc, LC3_PCM_FORMAT_S16, pcm, 1, nbytes, out) != 0 ||
                lc3_decode(dec, out, nbytes, LC3_PCM_FORMAT_S16, pcm, 1) != 0)
                exit(1);
            for (int i = 0; i < nbytes; i++)
                h = (h ^ out[i]) * 1099511628211ull;
        }
        free(em);
        free(dm);
    }
    printf("%d us %d Hz PCM %d Hz %d B: %016llx state %u\n", dt, sr, sr_pcm, nbytes, (unsigned long long)h, size);
}

/* voiced sound (harmonics of a gliding pitch), noise, attacks */
static int16_t signal_at(int kind, double t, unsigned *seed)
{
    *seed = *seed * 1664525u + 1013904223u;
    double noise = (*seed >> 16) / 32768.0 - 1, v = 0;
    if (kind == 0)
        for (int k = 1; k < 16; k++)
            v += 5000.0 / k * sin(2 * M_PI * k * (150 * t + 5 * sin(3 * t)));
    else if (kind == 1)
        v = 9000 * noise;
    else
        v = fmod(t, 0.21) < 0.01 ? 20000 * noise : 60 * noise;
    return (int16_t)v;
}
