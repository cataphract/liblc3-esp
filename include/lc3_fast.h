/* Copyright 2026 cataphract. Licensed under the Apache License, Version 2.0. */
#ifndef LC3_FAST_H
#define LC3_FAST_H

#ifdef __cplusplus
extern "C" {
#endif

/* Encoder selection, a global read by lc3_setup_encoder() and at every lc3_encode() call (defined in
 * liblc3/src/lc3.c). Set it before the setup and do not change it while an encoder is in use.
 *
 *   1  fast integer encoder (default): no float per frame, for chips without an FPU. 7.5 and 10 ms frames at 8 to
 *      48 kHz, also with a PCM rate above the coded rate (sr_pcm_hz). The frames signal no pitch at bitrates
 *      where the LTPF of the decoder has a null gain. lc3_setup_encoder() returns NULL for any other configuration (high-
 *      resolution mode, 2.5 and 5 ms frames, PCM rate below the coded rate) or when the tables of the integer MDCT
 *      cannot be allocated: there is no fallback to the reference encoder. Encoders share scratch buffers: calls to
 *      lc3_encode() must not run concurrently.
 *   0  reference float encoder, bit-exact with upstream liblc3. Built only with the reference paths
 *      (CONFIG_LC3_REFERENCE_PATHS=y); without them lc3_setup_encoder() returns NULL and lc3_encode() returns -1.
 *
 * See docs/fast-encoder.md for the quality and CPU measurements. The first lc3_setup_encoder() of a frame duration
 * and PCM rate builds integer tables shared with the fast decoder (heap, never freed): do not run it concurrently with
 * another encoder or decoder setup. */
extern int lc3_fast_encode;

/* Decoder selection, a global read by lc3_setup_decoder() (defined in liblc3/src/lc3.c); each decoder keeps the
 * choice made at its setup.
 *
 *   1  integer decoder (default): no float from the bitstream to 16 or 24-bit PCM (integer TNS, SNS gains, inverse
 *      MDCT, LTPF and PLC; float PCM output converts at the end). Decodes every LC3 frame (any encoder) and conceals
 *      lost frames as the reference does; its output is close to the reference decoder's but not bit-exact. Serves
 *      7.5 and 10 ms frames with the PCM rate equal to the coded rate; lc3_setup_decoder() returns NULL for any other
 *      configuration or when the tables of the integer transform cannot be allocated: there is no fallback to the
 *      reference decoder. See docs/fast-decoder.md.
 *   0  reference float decoder, bit-exact with upstream liblc3. Built only with the reference paths
 *      (CONFIG_LC3_REFERENCE_PATHS=y); without them lc3_setup_decoder() returns NULL.
 *
 * Decoders do not share state at either setting: lc3_decode() calls on different decoders may run concurrently. With
 * 1 the first lc3_setup_decoder() of a frame duration and rate builds integer tables shared with the fast encoder
 * (heap, never freed): do not run it concurrently with another decoder or encoder setup. */
extern int lc3_fast_decode;

#ifdef __cplusplus
}
#endif

#endif
