/* QEMU plugin for bench.c. Counts guest instructions between the entry of bench_start and bench_stop: per function (symbol) and per class,
 * and the largest count of one start/stop interval. Single-threaded guest. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include "qemu-plugin.h"
QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;
enum { C_ALU, C_LOAD, C_STORE, C_MUL, C_DIV, C_BRANCH, C_JUMP, C_N };
static const char *const cname[C_N] = { "alu", "load", "store", "mul", "div", "branch", "jump" };
typedef struct { char *name; uint64_t n; } fn_t;
typedef struct { fn_t *f; int cls; } ins_t;
static GHashTable *fns;
static bool on;
static uint64_t total, start_at, worst, intervals, cls[C_N];
static const char *outpath;

static int classify(uint32_t w)
{
    if ((w & 3) == 3) {
        uint32_t op = w & 0x7f, f3 = (w >> 12) & 7, f7 = w >> 25;
        switch (op) {
        case 0x03: return C_LOAD;
        case 0x23: return C_STORE;
        case 0x2f: return C_STORE;
        case 0x63: return C_BRANCH;
        case 0x6f: case 0x67: return C_JUMP;
        case 0x33: return f7 == 1 ? (f3 < 4 ? C_MUL : C_DIV) : C_ALU;
        default: return C_ALU;
        }
    }
    uint32_t q = w & 3, f3 = (w >> 13) & 7;
    if (q == 0) return f3 >= 5 ? C_STORE : f3 == 0 ? C_ALU : C_LOAD;
    if (q == 1) return f3 == 1 || f3 == 5 ? C_JUMP : f3 >= 6 ? C_BRANCH : C_ALU;
    if (f3 == 2) return C_LOAD;
    if (f3 == 6) return C_STORE;
    if (f3 == 4 && !((w >> 2) & 31) && ((w >> 7) & 31)) return C_JUMP;
    return C_ALU;
}
static void on_exec(unsigned int c, void *u)
{
    ins_t *i = u;
    if (on) { i->f->n++; cls[i->cls]++; total++; }
}
static void on_start(unsigned int c, void *u) { on = true; start_at = total; }
static void on_stop(unsigned int c, void *u)
{
    if (!on) return;
    on = false; intervals++;
    uint64_t d = total - start_at;
    if (d > worst) worst = d;
}
static void tb(qemu_plugin_id_t id, struct qemu_plugin_tb *t)
{
    for (size_t k = 0; k < qemu_plugin_tb_n_insns(t); k++) {
        struct qemu_plugin_insn *in = qemu_plugin_tb_get_insn(t, k);
        const char *s = qemu_plugin_insn_symbol(in);
        if (!s) s = "?";
        fn_t *f = g_hash_table_lookup(fns, s);
        if (!f) { f = g_new0(fn_t, 1); f->name = g_strdup(s); g_hash_table_insert(fns, f->name, f); }
        uint32_t w = 0; qemu_plugin_insn_data(in, &w, 4 < qemu_plugin_insn_size(in) ? 4 : qemu_plugin_insn_size(in));
        ins_t *i = g_new0(ins_t, 1); i->f = f; i->cls = classify(w);
        if (!strcmp(s, "bench_start"))
            qemu_plugin_register_vcpu_insn_exec_cb(in, on_start, QEMU_PLUGIN_CB_NO_REGS, NULL);
        else if (!strcmp(s, "bench_stop"))
            qemu_plugin_register_vcpu_insn_exec_cb(in, on_stop, QEMU_PLUGIN_CB_NO_REGS, NULL);
        else
            qemu_plugin_register_vcpu_insn_exec_cb(in, on_exec, QEMU_PLUGIN_CB_NO_REGS, i);
    }
}
static gint cmp(gconstpointer a, gconstpointer b)
{
    uint64_t x = ((const fn_t *)a)->n, y = ((const fn_t *)b)->n;
    return x < y ? 1 : x > y ? -1 : 0;
}
static void fini(qemu_plugin_id_t id, void *p)
{
    FILE *o = fopen(outpath, "w");
    uint64_t n = intervals ? intervals : 1;
    fprintf(o, "frames %lu mean %lu worst %lu\n", intervals, total / n, worst);
    fprintf(o, "classes");
    for (int i = 0; i < C_N; i++) fprintf(o, " %s %lu", cname[i], cls[i] / n);
    fprintf(o, "\n");
    GList *l = g_list_sort(g_hash_table_get_values(fns), cmp);
    for (; l; l = l->next) { fn_t *f = l->data; if (f->n) fprintf(o, "fn %s %lu\n", f->name, f->n / n); }
    fclose(o);
}
QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t *info, int argc, char **argv)
{
    outpath = argc && !strncmp(argv[0], "out=", 4) ? g_strdup(argv[0] + 4) : "/tmp/prof.txt";
    fns = g_hash_table_new(g_str_hash, g_str_equal);
    qemu_plugin_register_vcpu_tb_trans_cb(id, tb);
    qemu_plugin_register_atexit_cb(id, fini, NULL);
    return 0;
}
