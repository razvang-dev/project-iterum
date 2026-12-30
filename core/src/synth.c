/* Project ITERUM: the phone's sound as the host hears it; see synth.h. */
#include "synth.h"

#define SINE_BITS 10u
#define SINE_N    (1u << SINE_BITS)

static s16 sine[SINE_N];
static int sine_ready;

/* sin(x) for |x| <= pi by its series: no libm in the core, and the same
 * table on every host. */
static double sin_series(double x)
{
    double term = x, sum = x;
    int k;
    for (k = 1; k < 14; k++) {
        term *= -x * x / (double)((2 * k) * (2 * k + 1));
        sum += term;
    }
    return sum;
}

static void sine_init(void)
{
    const double pi = 3.14159265358979323846;
    u32 i;
    for (i = 0; i < SINE_N; i++) {
        double x = 2.0 * pi * (double)i / (double)SINE_N;
        double v = sin_series(x > pi ? x - 2.0 * pi : x) * 32767.0;
        sine[i] = (s16)(v < 0 ? v - 0.5 : v + 0.5);
    }
    sine_ready = 1;
}

void pcm_push(PcmQueue *q, s16 v)
{
    if (q->n == PCM_QUEUE_LEN) {
        q->dropped++;
        return;
    }
    q->out[(q->head + q->n++) % PCM_QUEUE_LEN] = v;
}

void pcm_put(PcmQueue *q, s16 v, u32 hz)
{
    const u64 one = (u64)1 << 32;
    u64 step = hz ? ((u64)hz << 32) / AUDIO_HZ : one;
    while (q->phase < one) {
        s32 d = (s32)v - q->last;
        pcm_push(q, (s16)(q->last + (s32)(((s64)d * (s64)q->phase) >> 32)));
        q->phase += step;
    }
    q->phase -= one;
    q->last = v;
}

int pcm_take(PcmQueue *q, s16 *out, int max)
{
    int k = 0;
    while (k < max && q->n) {
        out[k++] = q->out[q->head];
        q->head = (q->head + 1u) % PCM_QUEUE_LEN;
        q->n--;
    }
    return k;
}

/* The DevSound stream's next sample at AUDIO_HZ, interpolated; 0 when empty. */
static s32 stream_next(SoundSynth *s)
{
    s32 a, b, v;
    if (!s->stream_n) {
        return 0;
    }
    a = s->stream[s->stream_head];
    b = s->stream_n > 1 ? s->stream[(s->stream_head + 1u) % SYNTH_STREAM_LEN] : a;
    v = a + (s32)((s64)(b - a) * (s64)s->stream_phase / (s64)AUDIO_HZ);
    s->stream_phase += s->stream_hz;
    while (s->stream_phase >= AUDIO_HZ && s->stream_n) {
        s->stream_phase -= AUDIO_HZ;
        s->stream_head = (s->stream_head + 1u) % SYNTH_STREAM_LEN;
        s->stream_n--;
    }
    if (!s->stream_n) {
        s->stream_phase = 0;
    }
    return v;
}

static void emit(SoundSynth *s, s32 v)
{
    v += stream_next(s);
    pcm_push(&s->out, (s16)(v > 32767 ? 32767 : v < -32768 ? -32768
                                                           : v));
}

void synth_run(SoundSynth *s, u64 now, u32 cpu_hz)
{
    u64 num, samples;
    if (!s->started) {
        s->started = 1;
        s->at = now;
        return;
    }
    if (now <= s->at || !cpu_hz) {
        return;
    }
    num = (now - s->at) * AUDIO_HZ + s->frac;
    samples = num / cpu_hz;
    s->frac = num % cpu_hz;
    s->at = now;
    if (!s->on) {
        while (samples--) {
            emit(s, 0);
        }
        return;
    }
    if (!sine_ready) {
        sine_init();
    }
    while (samples--) {
        s32 wave = (s32)sine[s->phase[0] >> (32u - SINE_BITS)];
        s32 v;
        if (s->step[1]) {
            wave = (wave + (s32)sine[s->phase[1] >> (32u - SINE_BITS)]) / 2;
        }
        v = (s32)(((s64)wave * s->amp) >> 15);
        emit(s, v);
        s->phase[0] += s->step[0];
        s->phase[1] += s->step[1];
    }
}

static u32 step_for(u32 f_q2)
{
    /* f / AUDIO_HZ of a turn, f in quarter hertz */
    return (u32)(((u64)f_q2 << 32) / (4u * AUDIO_HZ));
}

void synth_set_tone(SoundSynth *s, u64 now, u32 cpu_hz, int on, u16 amp, u32 f1_q2, u32 f2_q2)
{
    synth_run(s, now, cpu_hz);
    if (on && !s->on) {
        s->phase[0] = s->phase[1] = 0;
    }
    s->on = (u8)(on && (f1_q2 || f2_q2));
    s->amp = amp > 0x7FFFu ? 0x7FFFu : amp;
    s->step[0] = step_for(f1_q2 ? f1_q2 : f2_q2);
    s->step[1] = f1_q2 ? step_for(f2_q2) : 0;
}

int synth_stream(SoundSynth *s, const s16 *v, int n, u32 hz)
{
    int k;
    s->stream_hz = hz;
    for (k = 0; k < n && s->stream_n < SYNTH_STREAM_LEN; k++) {
        s->stream[(s->stream_head + s->stream_n++) % SYNTH_STREAM_LEN] = v[k];
    }
    return k;
}

u32 synth_stream_level(const SoundSynth *s)
{
    return s->stream_n;
}

int synth_take(SoundSynth *s, s16 *out, int max)
{
    return pcm_take(&s->out, out, max);
}
