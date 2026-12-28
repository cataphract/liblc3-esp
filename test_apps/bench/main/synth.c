/* The whole codec on synthetic signals, with changing frame sizes and lost, damaged and random frames, for what the
 * recordings do not reach. Plain C: ../host_hashes.c runs it on a PC. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cases.h"

#define KIND_FRAMES 20
#define FRAMES      (9 * KIND_FRAMES)   /* the kinds of sample() */

static uint32_t rnd(uint32_t *s) { return *s = *s * 1664525u + 1013904223u; }

/* KIND_FRAMES frames of each kind: noise, tones, silence, full-scale square, impulses, faint noise, loud noise, ramp, voice-like */
static int16_t sample(int kind, int t, uint32_t *seed)
{
    uint32_t r = rnd(seed) >> 16;
    int tri = abs((t * 37 & 1023) - 512) * 64 - 16384, tri2 = abs((t * 5 & 255) - 128) * 32 - 2048;
    switch (kind) {
    case 0:  return (int16_t)((int)(r & 0x3fff) - 0x2000);
    case 1:  return (int16_t)(tri / 2 + tri2);
    case 2:  return 0;
    case 3:  return t / 23 & 1 ? 32767 : -32768;
    case 4:  return t % 997 ? 0 : 30000;
    case 5:  return (int16_t)((int)(r & 7) - 4);
    case 6:  return (int16_t)r;
    case 7:  return (int16_t)(t * 3);
    default: return (int16_t)((t % 113 < 9 ? 16000 - 1500 * (t % 113) : 0) + (int)(r & 255));
    }
}

uint32_t synth_hash(int dt, int sr)
{
    int ns = lc3_frame_samples(dt, sr);
    void *em = malloc(lc3_encoder_size(dt, sr)), *dm = malloc(lc3_decoder_size(dt, sr));
    int16_t *pcm = malloc(2 * ns * sizeof(*pcm));
    int32_t *out = malloc(2 * ns * sizeof(*out));
    uint32_t h = HASH_INIT, seed = 1;

    bool ok = em && dm && pcm && out;
    lc3_encoder_t enc = ok ? lc3_setup_encoder(dt, sr, 0, em) : NULL;
    lc3_decoder_t dec = ok ? lc3_setup_decoder(dt, sr, 0, dm) : NULL;
    ok = enc && dec;
    if (ok)
        memset(pcm, 0, 2 * ns * sizeof(*pcm));

    for (int f = 0; ok && f < FRAMES; f++) {
        uint8_t data[200];
        int size = 20 + sr / 1000 + (f / 7 * 29) % 110;
        for (int i = 0; i < ns; i++)
            pcm[2 * i] = sample(f / KIND_FRAMES, f * ns + i, &seed);
        ok = lc3_encode(enc, LC3_PCM_FORMAT_S16, pcm, 2, size, data) == 0;
        h = hash(h, data, size);

        if (f % 13 == 5)
            data[rnd(&seed) % size] ^= 1 << (f & 7);
        if (f % 11 == 7)
            for (int i = 0; i < size; i++)
                data[i] = rnd(&seed) >> 24;
        enum lc3_pcm_format fmt = f & 32 ? LC3_PCM_FORMAT_S24 : LC3_PCM_FORMAT_S16;
        int stride = 1 + (f >> 4 & 1), width = fmt == LC3_PCM_FORMAT_S24 ? 4 : 2;
        memset(out, 0, 2 * ns * sizeof(*out));
        int ret = lc3_decode(dec, f % 17 == 9 ? NULL : data, size, fmt, out, stride);
        h = hash(hash(h, &ret, sizeof(ret)), out, stride * ns * width);
    }
    free(em); free(dm); free(pcm); free(out);
    return ok ? h : 0;
}
