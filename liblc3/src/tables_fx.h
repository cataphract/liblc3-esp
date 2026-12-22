/* Copyright 2026 cataphract. Added file, not part of upstream liblc3. Licensed under the Apache License, Version 2.0. */
/* Compact forms of the arithmetic-coder tables of tables.h, for the fast encoder and decoder (they are in internal RAM) */
#ifndef __LC3_TABLES_FX_H
#define __LC3_TABLES_FX_H

#include <stdint.h>

/* lc3_spectrum_models: only the lows. The range of symbol s is low[s+1] - low[s], low[17] = 1024 */
extern const uint16_t lc3_spectrum_lows_fx[][18];

/* lc3_spectrum_lookup[r][h][state] is lc3_spectrum_rows_fx[lc3_spectrum_index_fx[r][h][state]] */
extern const uint8_t lc3_spectrum_index_fx[2][2][256];
extern const uint8_t lc3_spectrum_rows_fx[][4];

#endif
