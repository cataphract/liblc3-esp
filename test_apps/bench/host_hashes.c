/* Prints the hashes that the app must print, from the C code of the codec on this machine: "name hash" for the recordings
 * in the directory argv[1], "rate-duration hash" for the synthetic signals. ../bench.py builds and runs it. */
#include <stdio.h>
#include <stdlib.h>
#include "main/cases.h"

#define CASE(name, enc, dt, sr, ch, nb, file, ext) { { #name, enc, dt, sr, ch, nb }, #file "." #ext },
static const struct { struct bcase c; const char *file; } cases[] = { CASES(CASE) };

int main(int argc, char **argv)
{
    for (unsigned k = 0; argc == 2 && k < sizeof cases / sizeof *cases; k++) {
        const struct bcase *c = &cases[k].c;
        char path[1000];
        snprintf(path, sizeof path, "%s/%s", argv[1], cases[k].file);
        FILE *in = fopen(path, "rb");
        void *codec[2] = { 0 };
        for (int i = 0; i < c->ch; i++)
            codec[i] = setup(c, malloc(state_size(c)));
        if (!in || !codec[0])
            return 1;
        static struct frame f;
        uint32_t h = HASH_INIT;
        while (fread(frame_input(c, &f), frame_input_size(c), 1, in) == 1) {
            code_frame(c, codec, &f);
            h = hash_frame(c, h, &f);
        }
        printf("%s %08x\n", c->name, h);
    }
    for (int i = 0; i < SYNTH_CASES; i++)
        printf("%d-%d %08x\n", synth_sr(i), synth_dt(i), synth_hash(synth_dt(i), synth_sr(i)));
    return argc != 2;
}
