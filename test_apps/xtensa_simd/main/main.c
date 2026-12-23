/* Compares the vector code of xtensa/ with C on random and extreme input, and prints the cycles of both. Each test_<part>.c
 * defines int test_<part>(void), which returns the number of differences. */
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PARTS(X) X(tns_ltpf) X(mdct) X(spec) X(dec) X(codec)
#define DECLARE(p) int test_##p(void) __attribute__((weak));
PARTS(DECLARE)

static void run(void *arg);

void app_main(void)
{
    xTaskCreatePinnedToCore(run, "tests", 24576, NULL, 5, NULL, 1);
}

static void run(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(1500));
    for (;;) {
        int bad = 0, ran = 0;
        printf("BENCH BEGIN\n");
        #define RUN(p) if (test_##p) { int n = test_##p(); printf("TEST %s: %s (%d differences)\n", #p, n ? "FAIL" : "ok", n); bad += n; ran++; }
        PARTS(RUN)
        printf("XTENSA SIMD TESTS: %s (%d parts ran)\nBENCH END\n", bad || !ran ? "FAIL" : "PASS", ran);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
