/* Ported from ngage-emu, Copyright 2026 Michael Fitzmayer, MIT licence:
 * see THIRD-PARTY-NOTICES.md. */
/* Project ITERUM: the GSM air interface's bits and waveform, for the radio side
 * of the cellular DSP running its real program (radio_dsp_core.c). See gsm.c. */
#ifndef ITERUM_GSM_BURST_H
#define ITERUM_GSM_BURST_H

#include "audio_ints.h"

#define GSM_BURST 148u /* bits of a burst without its guard period */
#define GSM_BLOCK 23u  /* octets of a control channel block */
#define GSM_SLOT  625u /* quarter bits of a timeslot */

/* Bits are octets 0 or 1; bursts begin with their first tail bit. */
void gsm_frequency_burst(u8 b[GSM_BURST]);
void gsm_dummy_burst(u8 b[GSM_BURST]);

/* A synchronisation burst with the 25 bits of SCH information as
 * the cell lays them out. */
void gsm_sync_burst(u8 b[GSM_BURST], const u8 sch[4]);

/* The four normal bursts of a control channel block (BCCH, CCCH, SDCCH,
 * SACCH, and CS-1 packet blocks), training sequence tsc. */
void gsm_block_bursts(u8 b[4][GSM_BURST], const u8 block[GSM_BLOCK], u32 tsc);

/* The block four received normal bursts carry; 0 if its parity is wrong. */
int gsm_block_decode(u8 block[GSM_BLOCK], u8 b[4][GSM_BURST]);

/* The phase of a slot carrying burst b at each quarter bit from the slot's
 * start, 65536 a turn, modulated as 45.004 says (GMSK, BT 0.3). */
void gsm_modulate(u16 phase[GSM_SLOT], const u8 b[GSM_BURST]);

/* The bits of n samples from the phone's modulator, I in the upper byte and
 * Q in the lower, four a bit; returns how many. first is the sample the
 * first one is centred two after. */
u32 gsm_demodulate(u8 *b, u32 *first, const u16 *iq, u32 n);

/* Where a normal burst begins among n such bits, or the coded data of an
 * access burst; -1 if there is none. Both set the polarity right. */
int gsm_find_normal(u8 *b, u32 n, u32 tsc);
int gsm_find_access(u8 *b, u32 n);

/* The octet an access burst carries; 0 if its parity is wrong for a cell
 * with this identity code. */
int gsm_access_decode(u8 *ra, const u8 b[36], u32 bsic);

#endif
