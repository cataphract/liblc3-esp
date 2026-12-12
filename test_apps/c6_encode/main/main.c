/* Encodes a synthetic 48 kHz signal with the fast encoder (lc3_fast_encode 1) on a task pinned to core 0 and prints the time per frame and a checksum of the bitstreams (the encoder restarts
 * from a cleared state in every round, so it is the same every time).
 * Regression app for the component (see test_apps/build.sh); it is not flashed by any script. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lc3.h"
#include "lc3_fast.h"

#define SAMPLE_RATE 48000
#define FRAME_SAMPLES 480
#define FRAME_BYTES 120
#define FRAMES 400

static void encode_task(void *arg);
static void make_frame(int16_t *pcm, int frame);
#define FNV_INIT 1469598103934665603ull

void app_main(void)
{
    xTaskCreatePinnedToCore(encode_task, "encode", 6144, NULL, 5, NULL, 0);
}

static void encode_task(void *arg)
{
    lc3_fast_encode = 1;
    void *mem = malloc(lc3_encoder_size(10000, SAMPLE_RATE));
    lc3_encoder_t enc = NULL;
    int16_t pcm[FRAME_SAMPLES];
    uint8_t out[FRAME_BYTES];
    for (;;) {
        enc = lc3_setup_encoder(10000, SAMPLE_RATE, 0, mem);
        if (!enc) {
            printf("ENCODE FAILED: lc3_setup_encoder returned NULL\n");
            vTaskDelete(NULL);
        }
        uint64_t fnv = FNV_INIT;
        int64_t sum = 0, max = 0;
        for (int f = 0; f < FRAMES; f++) {
            make_frame(pcm, f);
            int64_t t0 = esp_timer_get_time();
            int rc = lc3_encode(enc, LC3_PCM_FORMAT_S16, pcm, 1, FRAME_BYTES, out);
            int64_t dt = esp_timer_get_time() - t0;
            if (rc != 0) {
                printf("ENCODE FAILED rc=%d\n", rc);
                break;
            }
            for (int i = 0; i < FRAME_BYTES; i++) {
                fnv ^= out[i];
                fnv *= 1099511628211ull;
            }
            sum += dt;
            if (dt > max)
                max = dt;
            if ((f & 31) == 31)
                vTaskDelay(1);
        }
        printf("C6_ENCODE %d frames, fast encoder: %lld us per frame, worst %lld us, checksum %016llx\n", FRAMES,
               (long long)(sum / FRAMES), (long long)max, (unsigned long long)fnv);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

static void make_frame(int16_t *pcm, int frame)
{
    static uint32_t seed = 12345;
    if (frame == 0)
        seed = 12345;
    for (int i = 0; i < FRAME_SAMPLES; i++) {
        double t = (double)(frame * FRAME_SAMPLES + i) / SAMPLE_RATE;
        seed = seed * 1664525u + 1013904223u;
        double noise = ((seed >> 16) & 0xffff) / 32768.0 - 1;
        pcm[i] = (int16_t)(9000 * sin(2 * M_PI * 440 * t) + 5000 * sin(2 * M_PI * 1500 * t) + 800 * noise);
    }
}
