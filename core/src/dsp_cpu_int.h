/* Ported from ngage-emu, Copyright 2026 Michael Fitzmayer, MIT licence:
 * see THIRD-PARTY-NOTICES.md. */
/* Shared by dsp_cpu.c (the core) and dsp_cpu_idle.c (its idle loops); not for
 * other files. */
#ifndef ITERUM_DSP_CPU_INT_H
#define ITERUM_DSP_CPU_INT_H

#include "dsp_cpu.h"

/* What a RAM word is to the core, in DspCpuFast.mark. */
#define MARK_CODE  1u /* part of an instruction in the decode cache */
#define MARK_GUARD 2u /* the idle loop reads it and never writes it */
#define MARK_OWN   4u /* the idle loop writes it */

/* ---- dsp_cpu.c ---- */

/* Runs one instruction (pair); 0 once the core has stopped. */
int dsp_cpu_step(DspCpu *c);
/* Enabled interrupts are flagged; whether one is taken: take_interrupt. */
int dsp_cpu_interrupt_waits(const DspCpu *c);
struct DspCpuIdle *dsp_cpu_idle_of(const DspCpu *c);

/* ---- dsp_cpu_idle.c ---- */

typedef struct DspCpuIdle DspCpuIdle;

DspCpuIdle *dsp_cpu_idle_new(u8 *mark);
/* Forgets the loop known and any recording. */
void dsp_cpu_idle_drop(DspCpu *c);
/* Runs with recording on for up to the cycle end, if it is time to look
 * for a loop; returns when a loop was found, the recording ended or end
 * is reached. */
void dsp_cpu_idle_record(DspCpu *c, u64 end);
/* The core is at the instruction where it left the loop: 1 when it is
 * back in it (c->idling set). */
int dsp_cpu_idle_resume(DspCpu *c);
/* While idling: runs to the cycle end by counting. */
void dsp_cpu_idle_skip(DspCpu *c, u64 end);
/* The accesses of a recorded step: a read, a write (before it is done),
 * and one a loop must not make. */
void dsp_cpu_idle_read(DspCpu *c, u32 a);
void dsp_cpu_idle_write(DspCpu *c, u32 a, u16 v);
void dsp_cpu_idle_spoil(DspCpu *c);

#endif
