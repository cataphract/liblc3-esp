/* Decoder benchmark: encodes generated signals once (with the reference encoder, lc3_fast_encode 0, so that the
 * voiced streams carry LTPF data; with the fast encoder when built without CONFIG_LC3_REFERENCE_PATHS or with
 * STREAM_FAST 1), then decodes the stored streams with the reference decoder (lc3_fast_decode 0, only with the
 * reference paths) and the fast decoder (1) on a task pinned to core 0
 * at priority 19, and prints the time per frame (mean and worst, in us and CPU cycles) for each configuration:
 * 16 kHz mono 40 bytes, 48 kHz stereo 120 and 100 bytes; 10 ms frames, no loss and 5 % of the frames lost.
 * Each run also prints a checksum of the decoded PCM (equal for equal streams and decoder).
 * Regression app for the component (see test_apps/build.sh); it is not flashed by any script. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_cpu.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lc3.h"
#include "lc3_fast.h"

#define FRAMES 300

#include "sdkconfig.h"
#ifdef CONFIG_LC3_REFERENCE_PATHS
#define FIRST_FAST 0
#define DEFAULT_STREAM_FAST 0
#else
#define FIRST_FAST 1
#define DEFAULT_STREAM_FAST 1
#endif
#ifndef STREAM_FAST
#define STREAM_FAST DEFAULT_STREAM_FAST
#endif

struct config {
    const char *name;
    int sr, nch, nbytes;
};

static const struct config configs[] = {
    { "16k mono 40 B (voiced)", 16000, 1, 40 },
    { "48k stereo 120 B (music)", 48000, 2, 120 },
    { "48k stereo 100 B (voiced)", 48000, 2, 100 },
};

static void decode_task(void *arg);
static uint8_t *make_stream(const struct config *c);
static void make_signal(int16_t *pcm, int ns, int nch, int sr, int frame, int voiced);
static void bench(const struct config *c, const uint8_t *stream, int fast, int loss_permille);

void app_main(void)
{
    xTaskCreatePinnedToCore(decode_task, "decode", 8192, NULL, 19, NULL, 0);
}

static void decode_task(void *arg)
{
    const int n = sizeof(configs) / sizeof(*configs);
    uint8_t *streams[sizeof(configs) / sizeof(*configs)];
    for (int k = 0; k < n; k++) {
        streams[k] = make_stream(&configs[k]);
        if (!streams[k]) {
            printf("C6_DECODE out of memory\n");
            vTaskDelete(NULL);
        }
    }
    for (;;) {
        for (int k = 0; k < n; k++)
            for (int loss = 0; loss <= 50; loss += 50)
                for (int fast = FIRST_FAST; fast <= 1; fast++)
                    bench(&configs[k], streams[k], fast, loss);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

/* the stream of FRAMES frames, channels interleaved frame by frame; the 48 kHz 120 B config gets the music-like
 * signal, the others the voiced one (pitched, LTPF active) */
static uint8_t *make_stream(const struct config *c)
{
    int ns = lc3_frame_samples(10000, c->sr), voiced = c->nbytes != 120;
    uint8_t *s = malloc((size_t)FRAMES * c->nch * c->nbytes);
    int16_t *pcm = malloc((size_t)ns * c->nch * sizeof(int16_t));
    void *mem[2] = { NULL, NULL };
    lc3_encoder_t enc[2];
    lc3_fast_encode = STREAM_FAST;
    for (int ch = 0; ch < c->nch; ch++) {
        mem[ch] = malloc(lc3_encoder_size(10000, c->sr));
        enc[ch] = mem[ch] ? lc3_setup_encoder(10000, c->sr, 0, mem[ch]) : NULL;
    }
    if (!s || !pcm || !mem[0] || !enc[0] || (c->nch > 1 && !enc[1])) {
        free(s);
        s = NULL;
        goto done;
    }
    for (int f = 0; f < FRAMES; f++) {
        make_signal(pcm, ns, c->nch, c->sr, f, voiced);
        for (int ch = 0; ch < c->nch; ch++)
            lc3_encode(enc[ch], LC3_PCM_FORMAT_S16, pcm + ch, c->nch, c->nbytes,
                       s + ((size_t)f * c->nch + ch) * c->nbytes);
        if ((f & 15) == 15)
            vTaskDelay(1);
    }
done:
    free(pcm);
    free(mem[0]);
    free(mem[1]);
    return s;
}

static void make_signal(int16_t *pcm, int ns, int nch, int sr, int frame, int voiced)
{
    static uint32_t seed = 12345;
    static double ph;
    for (int i = 0; i < ns; i++) {
        double t = (double)(frame * ns + i) / sr, v;
        seed = seed * 1664525u + 1013904223u;
        double noise = ((seed >> 16) & 0xffff) / 32768.0 - 1;
        if (voiced) {
            ph += 2 * M_PI * (185 + 35 * sin(2 * M_PI * 0.7 * t)) / sr;
            v = 0;
            for (int k = 1; k <= 12; k++)
                v += 2500.0 / k * sin(k * ph);
            v *= 0.6 + 0.4 * sin(2 * M_PI * 2 * t);
        } else
            v = 9000 * sin(2 * M_PI * 440 * t) + 5000 * sin(2 * M_PI * 1500 * t) * (0.5 + 0.5 * sin(3 * t))
                + 3000 * noise * (0.3 + 0.7 * sin(7 * t) * sin(7 * t));
        for (int ch = 0; ch < nch; ch++)
            pcm[i * nch + ch] = (int16_t)(ch ? 0.7 * v : v);
    }
}

/* decodes the stream once (all channels of a frame timed together), lost frames chosen by a fixed sequence */
static void bench(const struct config *c, const uint8_t *stream, int fast, int loss_permille)
{
    int ns = lc3_frame_samples(10000, c->sr);
    int16_t *pcm = malloc((size_t)ns * c->nch * sizeof(int16_t));
    void *mem[2] = { NULL, NULL };
    lc3_decoder_t dec[2];
    lc3_fast_decode = fast;
    for (int ch = 0; ch < c->nch; ch++) {
        mem[ch] = malloc(lc3_decoder_size(10000, c->sr));
        if (mem[ch])
            dec[ch] = lc3_setup_decoder(10000, c->sr, 0, mem[ch]);
    }
    if (!pcm || !mem[0] || (c->nch > 1 && !mem[1])) {
        printf("C6_DECODE out of memory\n");
        goto done;
    }
    uint64_t fnv = 1469598103934665603ull;
    int64_t sum_us = 0, max_us = 0;
    uint64_t sum_cyc = 0;
    uint32_t max_cyc = 0;
    uint32_t seed = 777;
    int nlost = 0;
    for (int f = 0; f < FRAMES; f++) {
        seed = seed * 1664525u + 1013904223u;
        int lost = (int)((seed >> 8) % 1000) < loss_permille;
        nlost += lost;
        int64_t t0 = esp_timer_get_time();
        uint32_t c0 = esp_cpu_get_cycle_count();
        for (int ch = 0; ch < c->nch; ch++)
            lc3_decode(dec[ch], lost ? NULL : stream + ((size_t)f * c->nch + ch) * c->nbytes, c->nbytes,
                       LC3_PCM_FORMAT_S16, pcm + ch, c->nch);
        uint32_t cyc = esp_cpu_get_cycle_count() - c0;
        int64_t us = esp_timer_get_time() - t0;
        for (int i = 0; i < ns * c->nch; i++) {
            fnv ^= (uint16_t)pcm[i];
            fnv *= 1099511628211ull;
        }
        sum_us += us;
        sum_cyc += cyc;
        if (us > max_us)
            max_us = us;
        if (cyc > max_cyc)
            max_cyc = cyc;
        if ((f & 31) == 31)
            vTaskDelay(1);
    }
    printf("C6_DECODE %-26s fast %d, %3d lost of %d: %5lld us per frame (worst %5lld), %8llu cycles (worst %8lu), pcm checksum %016llx\n",
           c->name, fast, nlost, FRAMES, (long long)(sum_us / FRAMES), (long long)max_us,
           (unsigned long long)(sum_cyc / FRAMES), (unsigned long)max_cyc, (unsigned long long)fnv);
done:
    lc3_fast_decode = 0;
    free(pcm);
    free(mem[0]);
    free(mem[1]);
}
