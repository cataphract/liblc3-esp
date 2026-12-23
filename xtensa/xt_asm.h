/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Function definitions for the assembly of this directory: each function in its own section, which linker*.lf.in places. */
#ifndef LC3_XT_ASM_H
#define LC3_XT_ASM_H

    .macro  FUNC name
    .section .text.\name, "ax", @progbits
    .align  4
    .global \name
    .type   \name, @function
\name:
    .endm

    .macro  ENDFUNC name
    .size   \name, . - \name
    .endm

#endif
