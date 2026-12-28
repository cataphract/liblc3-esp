/* A task that overwrites the vector registers of the core at each tick, while the caller, of lower priority, uses them. */
#ifndef CLOBBER_H
#define CLOBBER_H

#include <stdbool.h>

/* whether the registers of two tasks are kept apart at all, tried without the codec. Not so in QEMU, which does not raise the
 * coprocessor exception on which FreeRTOS saves them: the codec would then compute with those of the other task */
bool clobber_registers_saved(void);

struct clobber_result { int count, damaged; };   /* interruptions; how often the registers of the task itself changed */

void clobber_start(void);
struct clobber_result clobber_stop(void);

#endif
