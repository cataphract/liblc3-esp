/* A task that overwrites the vector registers of the core at each tick, while the caller, of lower priority, uses them. */
#ifndef CLOBBER_H
#define CLOBBER_H

struct clobber_result { int count, damaged; };   /* interruptions; how often the registers of the task itself changed */

void clobber_start(void);
struct clobber_result clobber_stop(void);

#endif
