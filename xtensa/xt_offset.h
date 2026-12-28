/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
#ifndef LC3_XT_OFFSET_H
#define LC3_XT_OFFSET_H

#include <stddef.h>

/* Member m of s is at the offset o that the assembly uses */
#define AT(s, m, o) _Static_assert(offsetof(s, m) == (o), "offset of " #m)

#endif
