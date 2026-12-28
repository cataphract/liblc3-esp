/* Runs the fast encoder and decoder on the recordings of test/bench_data and prints, for every case and round, the
 * cycles per frame (all channels), a hash of the output and the memory used. The heap figures count the state of all
 * channels and every table allocated so far, those of the earlier cases included: the peak at any moment, and the use
 * after the last round (stable); from the first pass over the cases. Then the hashes of synth.c, and with the Xtensa
 * vector code those signals again while another task uses the vector registers (clobber.c). ../bench.py runs the app
 * and checks what it prints. */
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
#include "cases.h"
#include "clobber.h"

#define ROUNDS 2
#define STACK 8192
#define LOOP_INSTRUCTIONS 1000000

#define EMBEDDED(name, enc, dt, sr, ch, nb, file, ext) \
    extern const uint8_t name##_start[] asm("_binary_" #file "_" #ext "_start"), \
                         name##_end[] asm("_binary_" #file "_" #ext "_end");
CASES(EMBEDDED)

#define CASE(name, enc, dt, sr, ch, nb, file, ext) { { #name, enc, dt, sr, ch, nb }, name##_start, name##_end },
static const struct embedded_case { struct bcase c; const uint8_t *start, *end; } cases[] = { CASES(CASE) };

static uint32_t loop_cycles(void);
static void run_task(TaskFunction_t f, void *arg);
static void run_case(void *arg);
static void run_synth(void *arg);
static int heap_figures[sizeof cases / sizeof *cases][2];   /* peak, stable */
static TaskHandle_t main_task;

void app_main(void)
{
    main_task = xTaskGetCurrentTaskHandle();
#if CONFIG_LC3_REFERENCE_PATHS
    lc3_fast_encode = lc3_fast_decode = 0;
#endif
    vTaskDelay(pdMS_TO_TICKS(2500));
    for (;;) {
        printf("BENCH BEGIN %s %lu MHz, %lu cycles for %d instructions\n", CONFIG_IDF_TARGET,
               (unsigned long)esp_rom_get_cpu_ticks_per_us(), (unsigned long)loop_cycles(), LOOP_INSTRUCTIONS);
        for (int i = 0; i < sizeof cases / sizeof *cases; i++)
            if (cases[i].c.enc ? ENCODER : DECODER)
                run_task(run_case, (void *)&cases[i]);
        if (ENCODER && DECODER)
            run_task(run_synth, NULL);
        printf("BENCH END\n");
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}

/* cycles of LOOP_INSTRUCTIONS: the scale of the cycle counter in an emulator that counts instructions */
static uint32_t loop_cycles(void)
{
    uint32_t n = LOOP_INSTRUCTIONS / 2, t = esp_cpu_get_cycle_count();
    __asm__ volatile ("1: addi %0, %0, -1\n bnez %0, 1b\n" : "+r"(n));
    return esp_cpu_get_cycle_count() - t;
}

/* each in a new task, for its stack use */
static void run_task(TaskFunction_t f, void *arg)
{
    xTaskCreatePinnedToCore(f, "case", STACK, arg, 5, NULL, 0);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    vTaskDelay(5);
}

static void run_case(void *arg)
{
    const struct embedded_case *ec = arg;
    const struct bcase *c = &ec->c;
    static struct frame f;
    static int tables;   /* heap the tables of the earlier cases hold */
    static struct { uint32_t hash, n, mean, max; } res[ROUNDS];
    int *heap = heap_figures[ec - cases];
    void *cod[2] = { 0 };
    int step = frame_input_size(c);
    unsigned state = state_size(c);
    int free0 = esp_get_free_heap_size();
    heap_caps_monitor_local_minimum_free_size_start();
    for (int i = 0; i < c->ch; i++)
        cod[i] = malloc(state);
    int states = free0 - (int)esp_get_free_heap_size();
    for (int r = 0; r < ROUNDS; r++) {
        for (int i = 0; i < c->ch; i++)
            if (!cod[i] || !setup(c, cod[i])) {
                printf("BENCH FAILED setup %s\n", c->name);
                goto done;
            }
        uint64_t sum = 0;
        uint32_t h = HASH_INIT, max = 0, n = 0;
        for (const uint8_t *p = ec->start; p + step <= ec->end; p += step, n++) {
            memcpy(frame_input(c, &f), p, step);   /* input in RAM, as from a DMA buffer */
            uint32_t t = esp_cpu_get_cycle_count();
            code_frame(c, cod, &f);
            t = esp_cpu_get_cycle_count() - t;
            sum += t;
            if (t > max)
                max = t;
            h = hash_frame(c, h, &f);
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
        printf("BENCH %s round %d frames %lu mean %lu worst %lu hash %08lx state %u stack %u peak %d stable %d\n",
               c->name, r, (unsigned long)res[r].n, (unsigned long)res[r].mean, (unsigned long)res[r].max,
               (unsigned long)res[r].hash, state, stack, heap[0], heap[1]);
done:
    heap_caps_monitor_local_minimum_free_size_stop();
    free(cod[0]);
    free(cod[1]);
    xTaskNotifyGive(main_task);
    vTaskDelete(NULL);
}

static void run_synth(void *arg)
{
    uint32_t h[SYNTH_CASES];
    for (int i = 0; i < SYNTH_CASES; i++) {
        h[i] = synth_hash(synth_dt(i), synth_sr(i));
        printf("SYNTH %d-%d hash %08lx\n", synth_sr(i), synth_dt(i), (unsigned long)h[i]);
    }

#if CONFIG_LC3_XTENSA_SIMD
    if (clobber_registers_saved()) {
        int differ = 0;
        clobber_start();
        for (int i = 0; i < SYNTH_CASES; i++)
            differ += synth_hash(synth_dt(i), synth_sr(i)) != h[i];
        struct clobber_result r = clobber_stop();
        printf("CLOBBER interruptions %d damaged %d\n", r.count, differ + r.damaged);
    } else
        printf("CLOBBER registers not saved\n");
#endif

    xTaskNotifyGive(main_task);
    vTaskDelete(NULL);
}
