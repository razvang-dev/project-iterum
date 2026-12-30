/* Project ITERUM: the phone's sound as the host hears it.
 *
 * The cellular DSP stand-in (mdi/audio) has no DSP program to run, so it
 * produces what ENOS asks of it directly: a tone of up to two sine waves,
 * and a stream of samples (DevSound's PCM). SoundSynth mixes them into
 * 16-bit mono samples at AUDIO_HZ, timed by the MCU's cycles, for the
 * frontend to take. An all-zero instance is a silent generator.
 *
 * Portable C99, so the same tables are produced on every host and so the
 * DSP core can share the PcmQueue resampler. */
#ifndef ITERUM_SYNTH_H
#define ITERUM_SYNTH_H

#include "audio_ints.h"

#define AUDIO_HZ        48000u
#define PCM_QUEUE_LEN   16384u /* samples kept for the frontend; more are dropped */

/* A queue of host-rate samples (AUDIO_HZ): up to PCM_QUEUE_LEN of them (more
 * are dropped), filled directly or, through pcm_put, from another rate by
 * linear interpolation. */
typedef struct PcmQueue
{
    s16 out[PCM_QUEUE_LEN];
    u32 head, n;
    u32 dropped;
    u64 phase; /* pcm_put: where the next output sample falls, 2^32 an input sample */
    s16 last;  /* the input sample before */
} PcmQueue;

void pcm_push(PcmQueue *q, s16 v);        /* one sample at AUDIO_HZ */
void pcm_put(PcmQueue *q, s16 v, u32 hz); /* one sample at hz, resampled to AUDIO_HZ */
int pcm_take(PcmQueue *q, s16 *out, int max);

#define SYNTH_STREAM_LEN 8192u /* DevSound stream samples kept, at their own rate */

typedef struct SoundSynth
{
    u8 on;
    u16 amp;     /* Q15 */
    u32 step[2]; /* phase steps per sample, 2^32 a turn */
    u32 phase[2];
    u64 at;     /* MCU cycle the samples have reached */
    u64 frac;   /* the part of a sample past it, in cycles * AUDIO_HZ */
    u8 started; /* at is set */
    /* A sample stream played with the tone, consumed at stream_hz as the
     * MCU's cycles pass; empty plays silence. */
    s16 stream[SYNTH_STREAM_LEN];
    u32 stream_head, stream_n;
    u32 stream_hz;
    u32 stream_phase; /* between stream[head] and the next, AUDIO_HZ a sample */
    PcmQueue out;
} SoundSynth;

/* Generates samples up to MCU cycle now, at an MCU clock of cpu_hz since the
 * last call: call it before the clock changes. */
void synth_run(SoundSynth *s, u64 now, u32 cpu_hz);

/* From cycle now: a tone of f1 + f2 (in quarter hertz; 0 for none) at
 * amplitude amp (Q15), or silence for on = 0. */
void synth_set_tone(SoundSynth *s, u64 now, u32 cpu_hz, int on, u16 amp, u32 f1_q2, u32 f2_q2);

/* Appends n stream samples at hz (the rate of what is queued changes to hz);
 * those that do not fit are dropped. Returns how many were taken. */
int synth_stream(SoundSynth *s, const s16 *v, int n, u32 hz);

/* Stream samples not played yet (as of the last synth_run). */
u32 synth_stream_level(const SoundSynth *s);

/* Takes up to max finished samples; returns how many. */
int synth_take(SoundSynth *s, s16 *out, int max);

#endif
