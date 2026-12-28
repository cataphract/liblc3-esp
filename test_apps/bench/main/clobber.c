#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "clobber.h"

static void clobber(void *arg);
static volatile bool stop;
static struct clobber_result result;

bool clobber_registers_saved(void)
{
    static uint32_t in[4] __attribute__((aligned(16))) = { 1, 2, 3, 4 }, out[4] __attribute__((aligned(16)));
    uint32_t *p = in, *q = out;
    clobber_start();
    TickType_t end = xTaskGetTickCount() + 3;
    __asm__ volatile ("ee.vld.128.ip q5, %0, 0\n" : "+a"(p) : : "memory");
    while (xTaskGetTickCount() < end);
    __asm__ volatile ("ee.vst.128.ip q5, %0, 0\n" : "+a"(q) : : "memory");
    return clobber_stop().damaged == 0 && memcmp(in, out, sizeof(in)) == 0;
}

void clobber_start(void)
{
    stop = false;
    result = (struct clobber_result){ 0 };
    xTaskCreatePinnedToCore(clobber, "clobber", 4096, NULL, uxTaskPriorityGet(NULL) + 1, NULL, xPortGetCoreID());
}

struct clobber_result clobber_stop(void)
{
    stop = true;
    while (stop)
        vTaskDelay(1);
    return result;
}

static void clobber(void *arg)
{
    static uint32_t in[4] __attribute__((aligned(16))), out[4] __attribute__((aligned(16)));
    while (!stop) {
        for (int i = 0; i < 4; i++)
            in[i] = 0x9e3779b9u * (result.count * 4 + i + 1);
        uint32_t *p = in, *q = out;
        __asm__ volatile (
            "ee.vld.128.ip q0, %0, 0\n ee.vld.128.ip q1, %0, 0\n ee.vld.128.ip q2, %0, 0\n ee.vld.128.ip q3, %0, 0\n"
            "ee.vld.128.ip q4, %0, 0\n ee.vld.128.ip q5, %0, 0\n ee.vld.128.ip q6, %0, 0\n ee.vld.128.ip q7, %0, 0\n"
            "ee.zero.accx\n ee.vmulas.s16.accx q0, q1\n ee.zero.qacc\n ee.vmulas.s16.qacc q2, q3\n"
            : "+a"(p) : : "memory");
        vTaskDelay(1);
        __asm__ volatile ("ee.vst.128.ip q5, %0, 0\n" : "+a"(q) : : "memory");
        result.damaged += memcmp(in, out, sizeof(in)) != 0;
        result.count++;
    }
    stop = false;
    vTaskDelete(NULL);
}
