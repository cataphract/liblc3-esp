/* bench DT_US RATE CHANNELS NBYTES INPUT : runs the fast encoder (built with LC3_ENCODER) on interleaved s16 PCM, or
 * the fast decoder (built with LC3_DECODER) on frames of NBYTES per channel. The count.c plugin counts the
 * instructions between bench_start and bench_stop, one interval per frame of all channels. Prints a hash of the
 * output, the size of the state of one channel, the heap the setup allocates for tables, the stack used, and the heap
 * of all channels, state included: the peak at any moment, and the use at the end, after all frames and a second setup
 * (stable). Linked with --wrap for malloc, calloc and realloc. */
#include <malloc.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lc3.h"
#include "lc3_fast.h"

#define STACK_WORDS 8192
#define PAINT 0xa5a5a5a5u

__attribute__((noinline)) void bench_start(void) { asm volatile(""); }
__attribute__((noinline)) void bench_stop(void) { asm volatile(""); }
static void frame(void);
static void on_stack(void (*f)(void), uint32_t *top);
static int setup(int dt, int rate);
static unsigned heap_used(void);
static void feed(const void *data, int n);
static long sys(long n, long a, long b, long c, long d);

static uint8_t in[1 << 20];
static size_t heap_base, heap_peak;
static uint32_t stack[STACK_WORDS];   /* the codec runs on this painted stack */
static uint64_t hash = 1469598103934665603ull;
static void *codec[2];
static int channels, nbytes, ns;
static uint8_t *pos;
#if LC3_DECODER
static int16_t pcm[960];
#else
static uint8_t frames_out[2][400];
#endif

int main(int argc, char **argv)
{
    int dt = atoi(argv[1]), rate = atoi(argv[2]);
    channels = atoi(argv[3]);
    nbytes = atoi(argv[4]);
    ns = lc3_frame_samples(dt, rate);
    long fd = sys(56, -100, (long)argv[5], 0, 0), len = 0, r;   /* openat, read */
    while ((r = sys(63, fd, (long)in + len, sizeof in - len, 0)) > 0)
        len += r;
#if LC3_ENCODER
    int step = ns * channels * 2;
    unsigned state = lc3_encoder_size(dt, rate);
#else
    int step = nbytes * channels;
    unsigned state = lc3_decoder_size(dt, rate);
#endif
    heap_base = heap_peak = mallinfo().uordblks;
    for (int c = 0; c < channels; c++)
        codec[c] = malloc(state);
    unsigned states = heap_used();
    if (!setup(dt, rate))
        return 1;
    unsigned tables = heap_used() - states;
    for (int i = 0; i < STACK_WORDS; i++)
        stack[i] = PAINT;
    int frames = 0;
    for (pos = in; pos + step <= in + len; frames++, pos += step) {
        bench_start();
        on_stack(frame, stack + STACK_WORDS);
        bench_stop();
#if LC3_ENCODER
        for (int c = 0; c < channels; c++)
            feed(frames_out[c], nbytes);
#else
        feed(pcm, ns * channels * 2);
#endif
    }
    if (!setup(dt, rate))
        return 1;
    pos = in;
    frame();
    unsigned stable = heap_used();
    int unused = 0;
    while (stack[unused] == PAINT)
        unused++;
    printf("hash %08lx%08lx frames %d state %u tables %u stack %d peak %u stable %u\n",
           (unsigned long)(hash >> 32), (unsigned long)hash, frames, state, tables, (STACK_WORDS - unused) * 4,
           (unsigned)(heap_peak - heap_base), stable);
    return 0;
}

static int setup(int dt, int rate)
{
    for (int c = 0; c < channels; c++) {
#if LC3_ENCODER
        codec[c] = lc3_setup_encoder(dt, rate, 0, codec[c]);
#else
        codec[c] = lc3_setup_decoder(dt, rate, 0, codec[c]);
#endif
        if (!codec[c]) {
            printf("setup failed\n");
            return 0;
        }
    }
    return 1;
}

static void frame(void)
{
    for (int c = 0; c < channels; c++)
#if LC3_ENCODER
        lc3_encode(codec[c], LC3_PCM_FORMAT_S16, (int16_t *)pos + c, channels, nbytes, frames_out[c]);
#else
        lc3_decode(codec[c], pos + c * nbytes, nbytes, LC3_PCM_FORMAT_S16, pcm + c, channels);
#endif
}

static void on_stack(void (*f)(void), uint32_t *top)
{
    register void *old asm("s1");
    register void *new asm("s2") = top;
    register void (*fn)(void) asm("s3") = f;
    asm volatile("mv %0, sp\n mv sp, %1\n jalr %2\n mv sp, %0" : "=&r"(old) : "r"(new), "r"(fn)
        : "ra", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7", "memory");
}

static unsigned heap_used(void) { return mallinfo().uordblks - heap_base; }

static void *note_peak(void *p)
{
    size_t used = mallinfo().uordblks;
    if (used > heap_peak)
        heap_peak = used;
    return p;
}

void *__real_malloc(size_t n);
void *__real_calloc(size_t k, size_t n);
void *__real_realloc(void *p, size_t n);
void *__wrap_malloc(size_t n) { return note_peak(__real_malloc(n)); }
void *__wrap_calloc(size_t k, size_t n) { return note_peak(__real_calloc(k, n)); }
void *__wrap_realloc(void *p, size_t n) { return note_peak(__real_realloc(p, n)); }

static void feed(const void *data, int n)
{
    const uint8_t *p = data;
    for (int i = 0; i < n; i++)
        hash = (hash ^ p[i]) * 1099511628211ull;
}

/* start code and system calls for newlib without an operating system layer, on Linux user mode */
static long sys(long n, long a, long b, long c, long d)
{
    register long a0 asm("a0") = a, a1 asm("a1") = b, a2 asm("a2") = c, a3 asm("a3") = d, a7 asm("a7") = n;
    asm volatile("ecall" : "+r"(a0) : "r"(a1), "r"(a2), "r"(a3), "r"(a7) : "memory");
    return a0;
}

void *_sbrk_r(struct _reent *r, ptrdiff_t n)
{
    static char heap[1 << 20] __attribute__((aligned(16)));
    static size_t used;
    if (used + n > sizeof heap)
        return (void *)-1;
    used += n;
    return heap + used - n;
}

asm(".globl _start\n_start:\n.option push\n.option norelax\nla gp, __global_pointer$\n.option pop\n"
    "mv a0, sp\nandi sp, sp, -16\nj start_c\n");
void start_c(long *sp) { exit(main(sp[0], (char **)(sp + 1))); }
void _exit(int code) { for (;;) sys(94, code, 0, 0, 0); }
struct _reent *__getreent(void) { return _GLOBAL_REENT; }
int _write_r(struct _reent *r, int f, const void *p, size_t n) { return sys(64, f, (long)p, n, 0); }
int _read_r(struct _reent *r, int f, void *p, size_t n) { return -1; }
int _close_r(struct _reent *r, int f) { return -1; }
long _lseek_r(struct _reent *r, int f, long o, int w) { return -1; }
int _fstat_r(struct _reent *r, int f, void *s) { return -1; }
int _isatty_r(struct _reent *r, int f) { return 1; }
int _kill_r(struct _reent *r, int a, int b) { return -1; }
int _getpid_r(struct _reent *r) { return 1; }
