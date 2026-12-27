/* The whole codec: encodes and decodes synthetic signals at every rate and frame duration, with changing frame sizes,
 * lost and damaged frames, and prints a hash of all bytes and samples for each case. The C code on a PC must print the
 * same hashes: host_codec.sh builds this file with it. On the board, but not in QEMU, every case runs a second time while
 * a task of higher priority overwrites the vector registers at each tick; the hash must not change. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lc3.h"

#define FRAMES 180
static const int rates[] = { 8000, 16000, 24000, 32000, 48000 };

static uint32_t run_case(int dt, int sr);

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if !CONFIG_TEST_IN_QEMU
static volatile int stop, preempted, damaged;
static void clobber(void *arg);
#endif

int test_codec(void)
{
    int bad = 0;
    for (int i = 0; i < 10; i++) {
        int dt = i & 1 ? 7500 : 10000, sr = rates[i / 2];
        uint32_t h = run_case(dt, sr);
        printf("CODEC %d %d %08lx\n", dt, sr, (unsigned long)h);

#if CONFIG_TEST_IN_QEMU
        bad += h <= 1;   /* run_case failed */
#else
        stop = 0;
        xTaskCreatePinnedToCore(clobber, "clobber", 4096, NULL, uxTaskPriorityGet(NULL) + 1, NULL, 1);
        bad += run_case(dt, sr) != h;
        stop = 1;
        while (stop)
            vTaskDelay(1);
#endif
    }
#if CONFIG_TEST_IN_QEMU
    return bad;
#else
    printf("preempted %d times, vector registers of the other task damaged %d times\n", preempted, damaged);
    return bad + damaged + !preempted;
#endif
}

#if !CONFIG_TEST_IN_QEMU
static void clobber(void *arg)
{
    static uint32_t in[4] __attribute__((aligned(16))), out[4] __attribute__((aligned(16)));
    while (!stop) {
        for (int i = 0; i < 4; i++)
            in[i] = 0x9e3779b9u * (preempted * 4 + i + 1);
        uint32_t *p = in, *q = out;
        __asm__ volatile (
            "ee.vld.128.ip q0, %0, 0\n ee.vld.128.ip q1, %0, 0\n ee.vld.128.ip q2, %0, 0\n ee.vld.128.ip q3, %0, 0\n"
            "ee.vld.128.ip q4, %0, 0\n ee.vld.128.ip q5, %0, 0\n ee.vld.128.ip q6, %0, 0\n ee.vld.128.ip q7, %0, 0\n"
            "ee.zero.accx\n ee.vmulas.s16.accx q0, q1\n ee.zero.qacc\n ee.vmulas.s16.qacc q2, q3\n"
            : "+a"(p) : : "memory");
        vTaskDelay(1);
        __asm__ volatile ("ee.vst.128.ip q5, %0, 0\n" : "+a"(q) : : "memory");
        damaged += memcmp(in, out, sizeof(in)) != 0;
        preempted++;
    }
    stop = 0;
    vTaskDelete(NULL);
}
#endif
#else
int main(void)
{
    for (int i = 0; i < 10; i++)
        printf("CODEC %d %d %08lx\n", i & 1 ? 7500 : 10000, rates[i / 2],
            (unsigned long)run_case(i & 1 ? 7500 : 10000, rates[i / 2]));
}
#endif

static uint32_t rnd(uint32_t *s) { return *s = *s * 1664525u + 1013904223u; }

static uint32_t hash(uint32_t h, const void *p, int n)
{
    for (const uint8_t *b = p; n-- > 0; b++)
        h = (h ^ *b) * 16777619u;
    return h;
}

/* 20 frames of each kind: noise, tones, silence, full-scale square, impulses, faint noise, loud noise, ramp, voice-like */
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

static uint32_t run_case(int dt, int sr)
{
    int ns = lc3_frame_samples(dt, sr);
    void *em = malloc(lc3_encoder_size(dt, sr)), *dm = malloc(lc3_decoder_size(dt, sr));
    int16_t *pcm = malloc(2 * ns * sizeof(*pcm));
    int32_t *out = malloc(2 * ns * sizeof(*out));
    uint32_t h = 2166136261u, seed = 1;

    if (!em || !dm || !pcm || !out)
        return 0;
    lc3_encoder_t enc = lc3_setup_encoder(dt, sr, 0, em);
    lc3_decoder_t dec = lc3_setup_decoder(dt, sr, 0, dm);
    memset(pcm, 0, 2 * ns * sizeof(*pcm));

    for (int f = 0; f < FRAMES; f++) {
        uint8_t data[200];
        int size = 20 + sr / 1000 + (f / 7 * 29) % 110;
        for (int i = 0; i < ns; i++)
            pcm[2 * i] = sample(f / 20, f * ns + i, &seed);
        if (lc3_encode(enc, LC3_PCM_FORMAT_S16, pcm, 2, size, data) != 0)
            return 1;
        h = hash(h, data, size);

        if (f % 13 == 5)
            data[rnd(&seed) % size] ^= 1 << (f & 7);
        enum lc3_pcm_format fmt = f & 32 ? LC3_PCM_FORMAT_S24 : LC3_PCM_FORMAT_S16;
        int stride = 1 + (f >> 4 & 1), width = fmt == LC3_PCM_FORMAT_S24 ? 4 : 2;
        memset(out, 0, 2 * ns * sizeof(*out));
        int ret = lc3_decode(dec, f % 17 == 9 ? NULL : data, size, fmt, out, stride);
        h = hash(hash(h, &ret, sizeof(ret)), out, stride * ns * width);
    }
    free(em); free(dm); free(pcm); free(out);
    return h;
}
