/* Times the fast encoder and decoder on the recordings of test/bench_data and prints, for every case and round, the
 * cycles per frame (all channels), a hash of the output and the memory used. The heap figures count the state of all
 * channels and every table allocated so far, those of the earlier cases included: the peak at any moment, and the use
 * after the last round (stable); from the first pass over the cases. ../bench_board.py flashes and reads it. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_cpu.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lc3.h"
#include "lc3_fast.h"

#define ROUNDS 3
#define STACK 8192
#define BIN(n) extern const uint8_t n##_start[] asm("_binary_" #n "_start"), n##_end[] asm("_binary_" #n "_end")
BIN(music_48_2_s16);
BIN(speech_48_2_s16);
BIN(speech_16_1_s16);
BIN(d48s_music_lc3);
BIN(d48s_speech_lc3);
BIN(d48s_75_music_lc3);
BIN(d16m_speech_lc3);

struct bcase {
    const char *name;
    int enc, dt, sr, ch, nb;     /* frame in us, rate, channels, bytes per channel and frame */
    const uint8_t *start, *end;
};
static const struct bcase cases[] = {
    { "enc48s_music", 1, 10000, 48000, 2, 120, music_48_2_s16_start, music_48_2_s16_end },
    { "enc48s_speech", 1, 10000, 48000, 2, 120, speech_48_2_s16_start, speech_48_2_s16_end },
    { "enc48s_75_music", 1, 7500, 48000, 2, 90, music_48_2_s16_start, music_48_2_s16_end },
    { "enc16m_speech", 1, 10000, 16000, 1, 40, speech_16_1_s16_start, speech_16_1_s16_end },
    { "dec48s_music", 0, 10000, 48000, 2, 120, d48s_music_lc3_start, d48s_music_lc3_end },
    { "dec48s_speech", 0, 10000, 48000, 2, 100, d48s_speech_lc3_start, d48s_speech_lc3_end },
    { "dec48s_75_music", 0, 7500, 48000, 2, 90, d48s_75_music_lc3_start, d48s_75_music_lc3_end },
    { "dec16m_speech", 0, 10000, 16000, 1, 40, d16m_speech_lc3_start, d16m_speech_lc3_end },
};

static void run_case(void *arg);
static int heap_figures[sizeof cases / sizeof *cases][2];   /* peak, stable */
static TaskHandle_t main_task;

void app_main(void)
{
    main_task = xTaskGetCurrentTaskHandle();
    lc3_fast_encode = 1;
    lc3_fast_decode = 1;
    vTaskDelay(pdMS_TO_TICKS(2500));
    for (;;) {
        printf("BENCH BEGIN %s %lu MHz\n", CONFIG_IDF_TARGET, (unsigned long)esp_rom_get_cpu_ticks_per_us());
        for (int i = 0; i < sizeof cases / sizeof *cases; i++) {
            xTaskCreatePinnedToCore(run_case, "case", STACK, (void *)&cases[i], 5, NULL, 0);
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            vTaskDelay(5);
        }
        printf("BENCH END\n");
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}

static void run_case(void *arg)
{
    const struct bcase *c = arg;
    static int16_t pcm[960];
    static uint8_t bs[2][120];
    static int tables;   /* heap the tables of the earlier cases hold */
    static struct { uint64_t hash; uint32_t n, mean, max; } res[ROUNDS];
    int *heap = heap_figures[c - cases];
    void *cod[2] = { 0 };
    int ns = lc3_frame_samples(c->dt, c->sr), step = c->enc ? ns * c->ch * 2 : c->nb * c->ch;
    unsigned state = c->enc ? lc3_encoder_size(c->dt, c->sr) : lc3_decoder_size(c->dt, c->sr);
    int free0 = esp_get_free_heap_size();
    heap_caps_monitor_local_minimum_free_size_start();
    for (int i = 0; i < c->ch; i++)
        cod[i] = malloc(state);
    int states = free0 - (int)esp_get_free_heap_size();
    for (int r = 0; r < ROUNDS; r++) {
        for (int i = 0; i < c->ch; i++)
            if (!cod[i] || !(c->enc ? (void *)lc3_setup_encoder(c->dt, c->sr, 0, cod[i])
                                    : (void *)lc3_setup_decoder(c->dt, c->sr, 0, cod[i]))) {
                printf("BENCH FAILED setup %s\n", c->name);
                goto done;
            }
        uint64_t h = 1469598103934665603ull, sum = 0;
        uint32_t max = 0, n = 0;
        for (const uint8_t *p = c->start; p + step <= c->end; p += step, n++) {
            memcpy(c->enc ? (void *)pcm : (void *)bs, p, step);   /* input in RAM, as from a DMA buffer */
            uint32_t t = esp_cpu_get_cycle_count();
            for (int i = 0; i < c->ch; i++)
                if (c->enc)
                    lc3_encode(cod[i], LC3_PCM_FORMAT_S16, pcm + i, c->ch, c->nb, bs[i]);
                else
                    lc3_decode(cod[i], (uint8_t *)bs + i * c->nb, c->nb, LC3_PCM_FORMAT_S16, pcm + i, c->ch);
            t = esp_cpu_get_cycle_count() - t;
            sum += t;
            if (t > max)
                max = t;
            for (int i = 0; c->enc && i < c->ch; i++)
                for (int k = 0; k < c->nb; k++)
                    h = (h ^ bs[i][k]) * 1099511628211ull;
            for (int k = 0; !c->enc && k < ns * c->ch * 2; k++)
                h = (h ^ ((uint8_t *)pcm)[k]) * 1099511628211ull;
            if ((n & 15) == 15)
                vTaskDelay(1);
        }
        res[r].hash = h;
        res[r].n = n;
        res[r].mean = sum / n;
        res[r].max = max;
    }
    int used = free0 - (int)esp_get_free_heap_size();
    unsigned stack = STACK - uxTaskGetStackHighWaterMark(NULL);
    if (!heap[0]) {
        heap[0] = tables + free0 - (int)heap_caps_get_minimum_free_size(MALLOC_CAP_DEFAULT);
        heap[1] = tables + used;
        tables += used - states;
    }
    for (int r = 0; r < ROUNDS; r++)   /* after the measurements: printf allocates */
        printf("BENCH %s round %d frames %lu mean %lu worst %lu hash %016llx state %u stack %u peak %d stable %d\n",
               c->name, r, (unsigned long)res[r].n, (unsigned long)res[r].mean, (unsigned long)res[r].max,
               (unsigned long long)res[r].hash, state, stack, heap[0], heap[1]);
done:
    heap_caps_monitor_local_minimum_free_size_stop();
    free(cod[0]);
    free(cod[1]);
    xTaskNotifyGive(main_task);
    vTaskDelete(NULL);
}
