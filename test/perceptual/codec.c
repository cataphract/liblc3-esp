/* Copyright 2026 cataphract. Licensed under the Apache License, Version 2.0.
 *
 * Encodes and decodes a stereo 16-bit PCM file as two mono LC3 streams (left, right), the same frame
 * duration and size on both channels, the two encoders called one after the other in each interval (they share the
 * fast encoder's scratch buffers, so they must not run concurrently).
 *
 *   codec ENCODE DECODE OCTETS IN.raw OUT.raw [DITHER_SEED [LOSS_PERCENT [FRAME_US [RATE]]]]
 *
 * ENCODE and DECODE are the values of lc3_fast_encode and lc3_fast_decode (1 fast integer path, 0 reference float
 * path; 0 needs a build with LC3_REFERENCE_PATHS=1). IN and OUT are interleaved s16le stereo; OUT has the length of
 * IN and is time-aligned with it (the codec delay is removed). DITHER_SEED > 0 adds +-1 LSB of triangular noise to
 * the input first (to measure the noise of the metrics). LOSS_PERCENT > 0 drops that share of the frames, chosen by
 * a fixed pseudo-random sequence (the same frames for every ENCODE and DECODE), and the decoder conceals them.
 * FRAME_US is the frame duration, 10000 (default) or 7500. RATE is the sampling rate of the files and of the codec,
 * 48000 by default.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "lc3.h"

extern int lc3_fast_encode;
extern int lc3_fast_decode;

static short *read_pcm(const char *path, long *frames);
static void dither(short *x, long n, unsigned seed);

int main(int argc, char **argv)
{
    if (argc < 6) {
        fprintf(stderr, "usage: codec ENCODE DECODE OCTETS IN.raw OUT.raw [DITHER_SEED [LOSS_PERCENT [FRAME_US [RATE]]]]\n");
        return 2;
    }
    int fast_enc = atoi(argv[1]), fast_dec = atoi(argv[2]), octets = atoi(argv[3]);
    unsigned seed = argc > 6 ? (unsigned)atoi(argv[6]) : 0;
    int loss = argc > 7 ? atoi(argv[7]) : 0;
    int dt_us = argc > 8 ? atoi(argv[8]) : 10000;
    int sr = argc > 9 ? atoi(argv[9]) : 48000;
    if (dt_us != 7500 && dt_us != 10000) {
        fprintf(stderr, "FRAME_US must be 7500 or 10000\n");
        return 2;
    }
    int ns = dt_us / 100 * sr / 10000;
    long n;
    short *in = read_pcm(argv[4], &n);
    if (seed)
        dither(in, 2 * n, seed);

    int delay = lc3_delay_samples(dt_us, sr);
    long nfr = (n + delay + ns - 1) / ns;
    short *pad = calloc((size_t)nfr * ns * 2, sizeof(short));
    short *out = calloc((size_t)nfr * ns * 2, sizeof(short));
    for (long i = 0; i < 2 * n; i++)
        pad[i] = in[i];

    lc3_encoder_t enc[2];
    lc3_decoder_t dec[2];
    for (int c = 0; c < 2; c++) {
        lc3_fast_encode = fast_enc;
        enc[c] = lc3_setup_encoder(dt_us, sr, 0, malloc(lc3_encoder_size(dt_us, sr)));
        lc3_fast_decode = fast_dec;
        dec[c] = lc3_setup_decoder(dt_us, sr, 0, malloc(lc3_decoder_size(dt_us, sr)));
        if (!enc[c] || !dec[c]) {
            fprintf(stderr, "setup refused: the selected path is not built (needs LC3_REFERENCE_PATHS=1 for 0)\n");
            return 1;
        }
    }
    lc3_fast_encode = fast_enc;

    uint8_t frame[400];
    unsigned lcg = 1;
    for (long f = 0; f < nfr; f++)
        for (int c = 0; c < 2; c++) {
            lcg = lcg * 1664525u + 1013904223u;
            int lost = (int)((lcg >> 8) % 100) < loss;
            if (lc3_encode(enc[c], LC3_PCM_FORMAT_S16, pad + f * ns * 2 + c, 2, octets, frame) != 0 ||
                lc3_decode(dec[c], lost ? NULL : frame, octets, LC3_PCM_FORMAT_S16, out + f * ns * 2 + c, 2) < 0) {
                fprintf(stderr, "codec error at frame %ld\n", f);
                return 1;
            }
        }

    FILE *fo = fopen(argv[5], "wb");
    if (!fo || fwrite(out + 2 * delay, 2 * sizeof(short), (size_t)n, fo) != (size_t)n) {
        fprintf(stderr, "cannot write %s\n", argv[5]);
        return 1;
    }
    fclose(fo);
    return 0;
}

static short *read_pcm(const char *path, long *frames)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "cannot open %s\n", path);
        exit(2);
    }
    fseek(f, 0, SEEK_END);
    long bytes = ftell(f);
    fseek(f, 0, SEEK_SET);
    *frames = bytes / 4;
    short *x = malloc((size_t)*frames * 4);
    if (fread(x, 4, (size_t)*frames, f) != (size_t)*frames) {
        fprintf(stderr, "short read %s\n", path);
        exit(2);
    }
    fclose(f);
    return x;
}

static void dither(short *x, long n, unsigned seed)
{
    for (long i = 0; i < n; i++) {
        seed = seed * 1664525u + 1013904223u;
        int a = (int)(seed >> 31);
        seed = seed * 1664525u + 1013904223u;
        int v = x[i] + a - (int)(seed >> 31);
        x[i] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
}
