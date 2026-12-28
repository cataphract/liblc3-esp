/* The recordings that the app codes, and what it does with a frame: shared with ../host_hashes.c, which computes the hashes
 * of the output on a PC. */
#ifndef CASES_H
#define CASES_H

#include <stdint.h>
#include "lc3.h"
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#else
#define CONFIG_LC3_ENCODER 1
#define CONFIG_LC3_DECODER 1
#endif

/* what the library was built with */
#ifdef CONFIG_LC3_ENCODER
#define ENCODER 1
#else
#define ENCODER 0
#endif
#ifdef CONFIG_LC3_DECODER
#define DECODER 1
#else
#define DECODER 0
#endif

/* name, encoder, frame in us, rate, channels, bytes per channel and frame, file of test/bench_data and its extension */
#define CASES(X) \
    X(enc48s_music,     1, 10000, 48000, 2, 120, music_48_2, s16) \
    X(enc48s_speech,    1, 10000, 48000, 2, 120, speech_48_2, s16) \
    X(enc48s_75_music,  1,  7500, 48000, 2,  90, music_48_2, s16) \
    X(enc32m_music,     1, 10000, 32000, 1,  80, music_32_1, s16) \
    X(enc24m_speech,    1, 10000, 24000, 1,  60, speech_24_1, s16) \
    X(enc16m_speech,    1, 10000, 16000, 1,  40, speech_16_1, s16) \
    X(enc16m_75_speech, 1,  7500, 16000, 1,  30, speech_16_1, s16) \
    X(enc8m_speech,     1, 10000,  8000, 1,  30, speech_8_1, s16) \
    X(dec48s_music,     0, 10000, 48000, 2, 120, d48s_music, lc3) \
    X(dec48s_speech,    0, 10000, 48000, 2, 100, d48s_speech, lc3) \
    X(dec48s_cast,      0, 10000, 48000, 2, 120, d48s_cast, lc3) \
    X(dec48s_75_music,  0,  7500, 48000, 2,  90, d48s_75_music, lc3) \
    X(dec32m_music,     0, 10000, 32000, 1,  80, d32m_music, lc3) \
    X(dec24m_speech,    0, 10000, 24000, 1,  60, d24m_speech, lc3) \
    X(dec16m_speech,    0, 10000, 16000, 1,  40, d16m_speech, lc3) \
    X(dec16m_75_speech, 0,  7500, 16000, 1,  30, d16m_75_speech, lc3) \
    X(dec8m_speech,     0, 10000,  8000, 1,  30, d8m_speech, lc3)

struct bcase {
    const char *name;
    int enc, dt, sr, ch, nb;
};

/* input and output of a frame, all channels */
struct frame { int16_t pcm[2 * 480]; uint8_t bs[2 * 120]; };

static inline int frame_input_size(const struct bcase *c)
{
    return c->enc ? lc3_frame_samples(c->dt, c->sr) * c->ch * (int)sizeof(int16_t) : c->nb * c->ch;
}

static inline void *frame_input(const struct bcase *c, struct frame *f) { return c->enc ? (void *)f->pcm : f->bs; }

/* the encoder or decoder of a channel in the memory mem */
static inline void *setup(const struct bcase *c, void *mem)
{
    return ENCODER && c->enc ? (void *)lc3_setup_encoder(c->dt, c->sr, 0, mem) :
           DECODER && !c->enc ? (void *)lc3_setup_decoder(c->dt, c->sr, 0, mem) : 0;
}

static inline unsigned state_size(const struct bcase *c)
{
    return ENCODER && c->enc ? lc3_encoder_size(c->dt, c->sr) : DECODER && !c->enc ? lc3_decoder_size(c->dt, c->sr) : 0;
}

static inline void code_frame(const struct bcase *c, void *const codec[2], struct frame *f)
{
    for (int i = 0; i < c->ch; i++)
        if (ENCODER && c->enc)
            lc3_encode(codec[i], LC3_PCM_FORMAT_S16, f->pcm + i, c->ch, c->nb, f->bs + i * c->nb);
        else if (DECODER && !c->enc)
            lc3_decode(codec[i], f->bs + i * c->nb, c->nb, LC3_PCM_FORMAT_S16, f->pcm + i, c->ch);
}

/* FNV-1a */
#define HASH_INIT 2166136261u
static inline uint32_t hash(uint32_t h, const void *p, int n)
{
    for (const uint8_t *b = p; n-- > 0; b++)
        h = (h ^ *b) * 16777619u;
    return h;
}

static inline uint32_t hash_frame(const struct bcase *c, uint32_t h, const struct frame *f)
{
    return c->enc ? hash(h, f->bs, c->nb * c->ch)
                  : hash(h, f->pcm, lc3_frame_samples(c->dt, c->sr) * c->ch * (int)sizeof(int16_t));
}

/* synth.c: the hash of the coded and decoded synthetic signals, 0 if the codec refuses to run */
uint32_t synth_hash(int dt, int sr);

/* the configurations for it: every rate and frame duration */
#define SYNTH_CASES 10
static inline int synth_dt(int i) { return i & 1 ? 7500 : 10000; }
static inline int synth_sr(int i) { static const int sr[] = { 8000, 16000, 24000, 32000, 48000 }; return sr[i >> 1]; }

#endif
