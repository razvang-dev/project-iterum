/* Ported from ngage-emu, Copyright 2026 Michael Fitzmayer, MIT licence:
 * see THIRD-PARTY-NOTICES.md. */
/* Project ITERUM: a TI TMS320C55x DSP core, the CPU of the audio DSP (ADSP).
 *
 * Sources:
 * [TRM] TI SPRU371F, "TMS320C55x DSP CPU Reference Guide" (Feb 2004).
 * [ISA] TI SPRU374G, "TMS320C55x DSP Mnemonic Instruction Set Reference
 *       Guide" (Oct 2002); dsp_cpu_ops.h is its Table 6-1.
 * [IMG] What the 4.03 ADSP flash image shows.
 * [HYP] Hypotheses, to be checked.
 *
 * Address spaces [TRM 3]: program space is 16 Mbytes, byte addressed (24-bit
 * PC); data space is 8M 16-bit words (23-bit addresses); the same memory is
 * seen at byte 2n and word n, the word's high byte first (big-endian).
 * Data words 00 0000h-00 005Fh are the memory-mapped CPU registers [TRM 2.2].
 * I/O space (64K words, the peripherals) is separate.
 *
 * Strict like the rest of the emulator: anything not modelled yet (an
 * instruction, an addressing mode, an access outside the modelled memory)
 * stops the core with the reason in why[]. */
#ifndef ITERUM_DSP_CPU_H
#define ITERUM_DSP_CPU_H

#include "audio_ints.h"

/* On-chip RAM: bytes 000000h-03FFFFh [SPRS205K Figure 3-1]; the image's
 * load table fills words up to 1FFA4h. */
#define DSP_CPU_RAM_WORDS 0x20000u
/* The flash is on CE1, from byte 400000h [SPRS205K Figure 3-1]: the image's
 * reset vector points at 441200h, file offset 41200h. */
#define DSP_CPU_FLASH_BYTE 0x400000u

/* Memory-mapped register addresses [TRM Table 2-2]. */
enum
{
    DSP_CPU_IER0 = 0x00,
    DSP_CPU_IFR0 = 0x01,
    DSP_CPU_ST0 = 0x02,
    DSP_CPU_ST1 = 0x03,
    DSP_CPU_ST3 = 0x04,
    DSP_CPU_AC0L = 0x08,
    DSP_CPU_AC1L = 0x0B,
    DSP_CPU_TRN0 = 0x0F,
    DSP_CPU_AR0 = 0x10,
    DSP_CPU_BK03 = 0x19,
    DSP_CPU_BRC0 = 0x1A,
    DSP_CPU_XPC = 0x1E,
    DSP_CPU_T0 = 0x20,
    DSP_CPU_AC2L = 0x24,
    DSP_CPU_CDP = 0x27,
    DSP_CPU_AC3L = 0x28,
    DSP_CPU_DPH = 0x2B,
    DSP_CPU_MDP05 = 0x2C, /* first revision only, see dsp_cpu_rev1 */
    DSP_CPU_MDP67 = 0x2D,
    DSP_CPU_DP = 0x2E,
    DSP_CPU_PDP = 0x2F,
    DSP_CPU_BK47 = 0x30,
    DSP_CPU_BKC = 0x31,
    DSP_CPU_BSA01 = 0x32,
    DSP_CPU_BSAC = 0x36,
    DSP_CPU_ST3_REV1 = 0x37, /* ST3 in the first revision */
    DSP_CPU_TRN1 = 0x38,
    DSP_CPU_BRC1 = 0x39,
    DSP_CPU_BRS1 = 0x3A,
    DSP_CPU_CSR = 0x3B,
    DSP_CPU_RSA0H = 0x3C,
    DSP_CPU_RSA0L = 0x3D,
    DSP_CPU_REA0H = 0x3E,
    DSP_CPU_REA0L = 0x3F,
    DSP_CPU_RSA1H = 0x40,
    DSP_CPU_RSA1L = 0x41,
    DSP_CPU_REA1H = 0x42,
    DSP_CPU_REA1L = 0x43,
    DSP_CPU_RPTC = 0x44,
    DSP_CPU_IER1 = 0x45,
    DSP_CPU_IFR1 = 0x46,
    DSP_CPU_DBIER0 = 0x47,
    DSP_CPU_DBIER1 = 0x48,
    DSP_CPU_IVPD = 0x49,
    DSP_CPU_IVPH = 0x4A,
    DSP_CPU_ST2 = 0x4B,
    DSP_CPU_SSP = 0x4C,
    DSP_CPU_SP = 0x4D,
    DSP_CPU_SPH = 0x4E,
    DSP_CPU_CDPH = 0x4F,
    DSP_CPU_MMRS = 0x60
};

/* Status bits [TRM Figure 2-16]. */
#define DSP_CPU_ST0_ACOV2  (1u << 15)
#define DSP_CPU_ST0_ACOV3  (1u << 14)
#define DSP_CPU_ST0_TC1    (1u << 13)
#define DSP_CPU_ST0_TC2    (1u << 12)
#define DSP_CPU_ST0_CARRY  (1u << 11)
#define DSP_CPU_ST0_ACOV0  (1u << 10)
#define DSP_CPU_ST0_ACOV1  (1u << 9)
#define DSP_CPU_ST1_BRAF   (1u << 15)
#define DSP_CPU_ST1_CPL    (1u << 14)
#define DSP_CPU_ST1_XF     (1u << 13)
#define DSP_CPU_ST1_HM     (1u << 12)
#define DSP_CPU_ST1_INTM   (1u << 11)
#define DSP_CPU_ST1_M40    (1u << 10)
#define DSP_CPU_ST1_SATD   (1u << 9)
#define DSP_CPU_ST1_SXMD   (1u << 8)
#define DSP_CPU_ST1_C16    (1u << 7)
#define DSP_CPU_ST1_FRCT   (1u << 6)
#define DSP_CPU_ST1_C54CM  (1u << 5)
#define DSP_CPU_ST2_ARMS   (1u << 15)
#define DSP_CPU_ST2_CDPLC  (1u << 8)
#define DSP_CPU_ST2_EALLOW (1u << 11)
#define DSP_CPU_ST2_DBGM   (1u << 12)

typedef enum
{
    DSP_CPU_STOP_BUDGET = 0, /* ran its budget */
    DSP_CPU_STOP_UNMODELLED, /* met something not modelled yet: see why */
    DSP_CPU_STOP_BUS,        /* an access outside the modelled memory: see why */
    DSP_CPU_STOP_IDLE        /* executed IDLE with nothing to wake it */
} DspCpuStop;

/* I/O space (64K words): return 1 when the port exists, 0 to stop. */
typedef int (*DspCpuIoRead)(void *ctx, u16 port, u16 *v);
typedef int (*DspCpuIoWrite)(void *ctx, u16 port, u16 v);

/* External data space (word addresses past the RAM): return 1 when the
 * access is served, 0 to stop (with io_why set for a reason). */
typedef int (*DspCpuExtRead)(void *ctx, u32 word, u16 *v);
typedef int (*DspCpuExtWrite)(void *ctx, u32 word, u16 v);

#define DSP_CPU_JUMPS 32

struct DspCpuFast; /* the decode cache and the idle loop known, see dsp_cpu.c */

typedef struct DspCpu
{
    u16 mmr[DSP_CPU_MMRS]; /* by canonical address; aliases fold onto these */
    u8 arh[8];          /* AR0H-AR7H: only reachable through XARn */
    u32 reta;           /* fast-return address register (24 bits) */
    u8 cfct;            /* control-flow context register */
    u32 pc;             /* byte address of the next instruction */
    u32 insn_pc;        /* the one being executed */
    u64 cycles;

    u16 *ram;               /* ram_words words */
    u32 ram_words;          /* DSP_CPU_RAM_WORDS unless changed after dsp_cpu_init */
    int asleep;             /* IDLE stopped the CPU until an interrupt */
    int rev1;               /* the core's first revision, see dsp_cpu_rev1 */
    const u8 *flash;        /* the ADSP's flash, at DSP_CPU_FLASH_BYTE */
    u32 flash_size;         /* bytes */
    int fast_return;        /* stack configuration from the reset vector [TRM 4.2] */
    u16 dbstat;             /* the debug status register, saved on interrupts */
    DspCpuExtRead ext_read;   /* NULL: the flash image reads as it is */
    DspCpuExtWrite ext_write; /* NULL: every external write stops */
    DspCpuIoRead io_read;     /* NULL: every I/O access stops */
    DspCpuIoWrite io_write;
    void *io_ctx;

    /* single repeat (RPT, RPTCC): 1 armed for the next instruction, 2 on */
    int rpt_state;
    int rpt_cond; /* RPTCC's condition, -1 for RPT */
    /* block repeat (RPTB, RPTBLOCAL): bit n set while level n runs */
    u8 loops;
    /* XCC/XCCPART: 1 skip the next instruction (pair), 2 only its address
     * phase runs */
    int skip;
    int stopped; /* a DspCpuStop once stopped, else 0 */
    char why[160];
    char io_why[160]; /* set by an I/O hook that refuses an access */
    int yield;        /* set by an I/O hook: dsp_cpu_run returns after this step */
    /* The last DSP_CPU_JUMPS changes of flow (branches, calls, returns,
     * interrupts, loop ends): from, to; jump_n counts all of them. */
    u32 jump_from[DSP_CPU_JUMPS], jump_to[DSP_CPU_JUMPS];
    u32 jump_n;

    /* Running faster without changing what is computed; all 0 without
     * dsp_cpu_fast (every instruction is then decoded each time). */
    struct DspCpuFast *fast;
    u8 *mark;      /* MARK_* bits per RAM word (dsp_cpu_int.h) */
    u8 logging;    /* a step is being recorded (dsp_cpu_idle.c) */
    u8 recording;  /* a recording is under way */
    u8 idling;     /* in the idle loop known: registers and memory are those
                      of idle_at, see dsp_cpu_settle */
    u32 watch;     /* where the idle loop was left, else DSP_CPU_NO_PC */
    u64 idle_at;   /* the cycle idling began */
    u64 idle_next; /* the cycle to look for an idle loop at */
} DspCpu;

#define DSP_CPU_NO_PC 0xFFFFFFFFu

/* The core in its hardware-reset state [TRM 2.10, Figure 2-16] over the
 * given RAM and flash (both stay the caller's). */
void dsp_cpu_init(DspCpu *c, u16 *ram, const u8 *flash, u32 flash_size);

/* Makes the core one of the first revision, as the cellular DSP is, with
 * ram_words words of RAM; after dsp_cpu_init, before dsp_cpu_fast. [IMG: the
 * cellular DSP's code] AR0-AR5 share one page register (MDP05, 2Ch) and
 * AR6-AR7 another (MDP67, 2Dh) in place of ARnH; its ST3_55 bits 0-1 are
 * acknowledged in 37h; a program fetch outside the RAM uses ext_read. */
void dsp_cpu_rev1(DspCpu *c, u32 ram_words);

/* Gives the core its decode cache and the tracking of idle loops, after
 * dsp_cpu_init: f is from an earlier call, to use again, or NULL. The caller
 * keeps what it returns (NULL when out of memory: the core runs without)
 * and frees it with dsp_cpu_fast_free. From then on RAM may only change
 * through dsp_cpu_write, and a change of the flash has to be told
 * (dsp_cpu_code_changed). */
struct DspCpuFast *dsp_cpu_fast(DspCpu *c, struct DspCpuFast *f);
void dsp_cpu_fast_free(struct DspCpuFast *f);
/* The word at program byte address a, in the flash, changed. */
void dsp_cpu_code_changed(DspCpu *c, u32 a);
/* While the core idles its registers and memory lag behind its cycles;
 * this brings them up to date. dsp_cpu_read and dsp_cpu_write do so themselves
 * where it matters; needed before looking at the DspCpu directly. */
void dsp_cpu_settle(DspCpu *c);

/* Takes the reset vector at program byte address vec: its 24 low bits are
 * the entry, its bits 29-28 the stack configuration [TRM Table 4-2].
 * Returns 0 if the configuration is one not modelled. */
int dsp_cpu_reset_to(DspCpu *c, u32 vec);
/* Flag hardware interrupt k (2-26) in IFR0/IFR1. */
void dsp_cpu_raise(DspCpu *c, int k);

/* Runs about budget cycles. */
DspCpuStop dsp_cpu_run(DspCpu *c, u64 budget);

/* Disassembles one instruction at program byte address pc into out;
 * returns its length (with operand extension and qualifier bytes) or 0 if
 * it does not decode. */
int dsp_cpu_disasm(DspCpu *c, u32 pc, char *out, int cap);
/* Logs the last changes of flow, oldest first (after a stop). */
void dsp_cpu_log_jumps(const DspCpu *c);

/* Data space, by 23-bit word address; 0 when outside the modelled memory. */
int dsp_cpu_read(DspCpu *c, u32 addr, u16 *v);
int dsp_cpu_write(DspCpu *c, u32 addr, u16 v);

/* The 40-bit accumulators and extended auxiliary registers. */
u64 dsp_cpu_ac(const DspCpu *c, int n);
u32 dsp_cpu_xar(const DspCpu *c, int n);

#endif
