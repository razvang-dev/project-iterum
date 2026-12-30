# Project ITERUM: N-Gage Once More

## Cumulative development history

RazvanG

The numbered increments below are a retrospective breakdown of the recorded implementation, research and validation stages. They describe individual areas of work within the original milestone checkpoints, not separately released versions. Earlier limitations and test counts are retained as historical evidence.

**Current MMC behavior (M9.10 onward):** ITERUM calculates a CID from supported
ECP data, independently recovers supported non-ECP identities from verified
`nokia.dat` data, and generates persistent synthetic identities for ordinary
cards without identity data. The physical-card CID is an optional manual
override; it is requested only when automatic identity selection cannot be
verified. Historical entries describing manual-only mounting apply to the
milestones in which they originated, not the current build.

## v0.50: Desktop About and portable paths

- Correct Markdown link rendering and single author link. Special thanks follows Android's About, while third-party attribution is retained separately.
- Generate platform-specific complete READMEs; remove self-referential Help instructions.
- Independent firmware and ROM Browse directories, saved relative to the program where possible; native file I/O uses resolved paths.
- Preserve the tested v0.47 Android APK and all emulator binaries. Release the complete project in one organized archive.

## v0.48: Desktop launcher and integrated documentation

- Native Windows GUI entry point, private CPython/Tcl/Tk runtime, and console-free core subprocess creation.
- Consolidated Help into About, rendering the complete current README including its release changelog. The Windows distribution excludes research, development-only tools, unneeded documentation and Tk demos; required notices remain included.
- Windows and Linux distribution folders separated; Windows includes rom and firmware placeholder folders. Android remains at v0.47. Native emulation code and binaries unchanged.

## M1.1: Firmware foundation and independent core

### Increment 001: Firmware importer and board profiles

- Implemented private independent dual-board firmware importer, bounded A2
  record checks, device bank mapping, MCU/PPM layering and Bluetooth payload
  separation.

### Increment 002: DSP decode and original ROM integrity

- Qualified supplied stock DSP decode data against all four original ROM
  MD5 entries. Kept original checksum tables unchanged.

### Increment 003: ARM execution, strict bus and boot harness

- Added native ARM subset, strict bus, firmware boot harness, optional
  provisional memory-controller storage and 18 initial CPU/profile checks.

### Increment 004: Reset-vector execution

- Ran both stock firmware reset vectors to first unsupported hardware write.

### Increment 005: Remaining early-stage hardware work

- Next: memory controller/flash bus behavior, actual reset/clock state,
  complete ARM/Thumb and CP15 before kernel entry.

## M4.0: Board bus and privileged ARM execution

### Increment 006: Flash command states and early hardware latches

- New exploratory hardware bus: separate board-specific flash command states,
  empty chip-select behavior, explicit clock/GENIO latches, QD on-chip RAM
  hypothesis, LCD transfer capture, and initial CBUS framing and responses.

### Increment 007: Banked registers, exceptions, Thumb and MMU

- Added ARM CPU banked mode state, SPSR, exception entry/return, long multiply,
  Thumb instruction subset and short-descriptor MMU page walks.

### Increment 008: Timer countdown and interrupt routing

- Implemented functional countdown/reload/served timer semantics and
  timer-to-IRQ/FIQ routing with an explicitly approximate time base.

### Increment 009: Guest-generated page tables and kernel entry

- Both genuine firmwares enable their own page tables at 0x0A074000 and reach
  kernel code after one timer interrupt in bringup mode.

### Increment 010: First strict CBUS stop

- Both halt at unsupported CBUS write to address 0x26; no firmware patch or
  PC-specific hack. No home screen, no Android export.

### Increment 011: CPU and bus regression checks

- 34 native assertions passed, including MMU domain/permission checks,
  timer IRQ acknowledge, banked states, Thumb, NOR autoselect and multiply.

## M5.1: System control and NOR behavior

### Increment 012: CBUS addressing, UEM and interrupt masks

- Extended CBUS frame widths and extended addressing, nominal ADC/Zocus/RTC,
  UEM test identity, GPIO/GENIO/MBUS line behavior, and the seven interrupt
  group masks with W1C acknowledgments.

### Increment 013: Sleep clock and ARM atomic/block transfers

- Added functional sleep-clock frame counting and provisional group routing,
  ARM SWP and privileged block transfers including IRQ exception return.

### Increment 014: Trace capture and early companion interfaces

- Added diagnostic trace capture, disconnected FBUS, DSP download memory
  storage, idle keypad ports, and empty SIM socket configuration.

### Increment 015: Bounded mask-ROM hypotheses

- Added two bringup-only mask-ROM behavioral substitutes: +CF4 for an erased
  factory record, and +CFE with a logged unverified success hypothesis.
  No real phone record is decrypted, no other ROM entry is assumed valid.

### Increment 016: Volatile NOR programming and erasure

- NOR lock/status probing, word programming and sector erasure now operate
  on volatile copy-on-write flash. Timings and protection are not accurate.

### Increment 017: RTC and StartNos progress on genuine firmware

- Both original firmware images went beyond the prior kernel stop, emitted
  genuine RTC queue traces, and ran NOR programming. RH-29 additionally
  emitted genuine StartNos flash-type messages. Both stop at MCU-to-DSP
  mailbox initialization (physical 0x0C1003EA).

### Increment 018: Firmware integrity and native validation

- 58 unit checks and all four original MCU/PPM digest checks passed.
  No completed OS boot or Android test release.

## M5.2: LCD and network identity

### Increment 019: LCD filter integration and native framebuffer

- Integrated RazvanG's unchanged C99 LCD filter implementation with a
  serialized host-side wrapper. Four modes, independent grid/tone controls;
  default LCD at grid 60, tone 40. Native RGB444 framebuffer stays unchanged.

### Increment 020: Board-specific panel decoding

- Board-specific classic and QD display command/window decoding and
  CPU-driven two-pixel RGB444 writes. Host PPM capture added; DMA pending.

### Increment 021: Cold-boot frame evidence

- Both original cold boots write exactly 36,608 panel pixels (one complete
  176 x 208 frame), produce 528 x 624 filtered captures and reach the same
  M5.1 MDI stop at 0x0C1003EA without a regression.

### Increment 022: Virtual GSM identity configuration

- Configured IT CELL virtual GSM identity, MCC 001 and MNC 01 (two digits),
  shared PLMN, test IMSI and EF_SPN record. Guest GSM/SIM services pending.

### Increment 023: Display-stage regression checks

- 70 checks passed and all four stock firmware integrity digests match.
  No OS home screen or Android build.

## M6.0: Mailbox, storage and startup services

### Increment 024: LCD source consolidation

- Merged RazvanG's LCD filters into the project tree with one root notice.

### Increment 025: MCU/DSP mailbox registration and interrupts

- Implemented bounded MCU/DSP mailbox rings, functional registration, link
  check and interrupt signaling. Unrecognized requests remain unhandled.

### Increment 026: MMC timeout, DMA and MMU abort entry

- Added empty MMC timeout, initial LCD DMA scheduling, interrupt register
  semantics, additional memory-controller latches and guest MMU abort entry.

### Increment 027: NEM-4 first-boot provisioning

- Added guarded NEM-4 first-boot PMM provisioning on a volatile overlay.
  The stock firmware itself reports auxstart 105. QD remains at 100;
  its distinct first-boot state remains unresolved.

### Increment 028: NOR erase timing and suspend/resume

- Added nominal NOR sector-erase duration, DQ polling, suspend and resume.
  Word programming remains immediate.

### Increment 029: Boot-trace and integrity validation

- 89 native checks pass; all four stock integrity digests match.
  See M6_BOOT_TRACE.txt for actual guest results. No verified home screen.

## M7.0: First-boot storage research

### Increment 030: NEM-4 extended cold-boot trace

- Extended NEM-4 cold boot to 3.43 billion instructions: 70 flash erase
  requests, 41,331 flash word programs, three complete LCD frames and a
  completed guest DMA transfer. Stops at Bluetooth serial bus register A6.

### Increment 031: RH-29 PMM catalogue geometry

- Identified RH-29 native PMM catalogue spacing and region roles from its own
  NOR programming trace. Corrected erased-media factory metadata to use all
  eight 8 KiB catalogue headers, including active area 2 at +C000.

### Increment 032: Guest-driven QD storage initialization

- RH-29 firmware independently reports auxstart 105, completes 16 C: sector
  erases before a 1.2 billion instruction limit. The original firmware
  performs its own storage initialization.

### Increment 033: Storage and abort diagnostic instrumentation

- Added per-C: erase/program counts, optional PMM tracing, bounded user-mode
  instruction history on guest MMU abort, and explicit reset-request diagnosis.

### Increment 034: Checkpoint validation and remaining services

- 92 native checks pass; all four stock integrity digests match. The genuine
  home screen has not been verified. Virtual SIM and Bluetooth startup
  services remain to be implemented.

## M8.0 to M8.2: Persistence and companion interfaces

### Increment 035: Persistent NOR delta and identity verification

- Added persistent NOR copy-on-write bank deltas tied to the board and decoded
  firmware identity, with checked block offsets and checksums.

### Increment 036: Bluetooth HCI and RH-29 registers

- Extended Bluetooth companion interface and HCI startup commands; added
  RH-29 post-format register storage. Behavior remains functional and provisional.

### Increment 037: SIM T=0 card and scheduled UART

- Implemented a functional virtual SIM T=0 transport and card files using
  IT CELL 001 01; scheduled SIM UART and IRQ behavior. Real GSM protocol and
  network registration remain pending.

### Increment 038: CP15-aware translation acceleration

- Added an optional functional instruction/data translation cache with CP15
  invalidation handling. It is not a model of physical cache data or latency.

### Increment 039: NEM-4 cold-boot milestone

- NEM-4 M8.0 cold run: 5.5 billion retired instructions; 117 completed C:
  erasures, 229,242 C: programs, three frames, one DMA, HCI startup traffic.

### Increment 040: RH-29 cold-boot milestone

- RH-29 M8.0 cold run: 3.62 billion retired; 71 completed C: erasures,
  60,800 C: programs, three frames and one DMA. Register stop addressed in M8.2.

### Increment 041: RH-29 warm-boot milestone

- RH-29 M8.2 warm run: 3.5 billion retired, 34 guest SIM APDUs, three HCI
  commands with zero unsupported, 70 completed C: erasures, 126,167 C: programs.
  Repeated storage erasure and successful mounting/boot remain unresolved.

### Increment 042: Handoff regression and unresolved boot state

- 122 native checks passed in the handoff validation; all four original ROM
  MD5 results match. No verified home screen, real GSM registration or APK.

## M9.0: First genuine home screen on both models

### Increment 043: Genuine Series 60 boot and navigation

- NEM-4 and RH-29 cold boot the unmodified firmware from the reset vector to
  the real Series 60 first-boot Time and Date dialogs, the home screen, the
  menu and Contacts, driven through the emulated key matrix.

### Increment 044: Guest data persistence across power cycles

- A contact saved in the guest survives the guest's own switch off and a new
  boot on both models. Warm boots mount C: with zero sector erases.

### Increment 045: First-boot idle-loop interpretation

- M8 runs had not hung. Both ended in the guest's documented idle poll loop
  while the first-boot format was still in progress; they were stopped early.

### Increment 046: QD NOR erase-sector geometry correction

- Fixed RH-29 boot sector geometry: the last 64 KiB of the 8 MiB part is
  eight 8 KiB sectors. Each small erase used to destroy its neighbours.

### Increment 047: QD panel frame-memory reads

- Added QD panel frame memory read (command 2E), as lcd.ldd decodes it.

### Increment 048: NEM-4 audio DSP link

- Added the NEM-4 audio DSP serial link and a functional peer (audio_dsp).
  Its link traffic is correct frame for frame through startup.

### Increment 049: Both keypad matrices and NEM-4 rocker

- Added the keypad matrix for both boards, NEM-4 rocker, GPIO 19 column and
  interrupts (keypad). The power key no longer reads as held forever.

### Increment 050: UEM power, watchdog and persistent clock

- Added UEM interrupt status and line, watchdog, guest switch off and the
  battery-backed clock domain (STATE.clock beside the flash state).

### Increment 051: Additional bounded mask-ROM hypotheses

- Mask-ROM +CF6 and the matching guest use of +CF4 return with the buffer
  unchanged. Both remain logged hypotheses.

### Increment 052: Core optimization and identical guest state

- Core about 2.7 times faster: remembered host pages, scheduled interrupt
  evaluation, ARM class table. Proven neutral by equal end-state digests at
  3 billion instructions on both boards before other behavior changed.

### Increment 053: Translation-cache default and verification

- Translation cache is now on by default; ITERUM_NO_TLB disables it. Both
  settings give equal digests at 2.2 billion instructions on both boards.

### Increment 054: Live boot observation tools and captures

- New: ITERUM_KEYS, ITERUM_SHOT_EVERY, ITERUM_TRACE_FLASH, ITERUM_TRACE_ABORT,
  a STATE DIGEST line and tools/evidence_run.sh.

### Increment 055: Sanitizer and deterministic boot validation

- 155 checks pass, also under address and undefined behavior sanitizers.
  A sanitized 2 billion instruction boot matches the release build digest.

### Increment 056: Open hardware and frontend work

- Open: no GSM cell (no signal bars or operator name), the clock prompt on
  every boot, no DSP execution, uncalibrated timing, no frontend or APK.

## M9.1: MMC hardware and FAT16 tools

### Increment 057: MMC host, state machine, DMA and regulator

- Added the MMC host controller, a MultiMediaCard state machine, card-paced DMA
  and the QD slot regulator on GENIO 12.

### Increment 058: Card mount modes

- Card images mount read-only (default) or writable, ITERUM_CARD_MODE=ro|rw.

### Increment 059: Guest Memory app and write protection

- Both phones mount the card in their own Memory app with the right name, size
  and use. Backup device mem. completes on a writable card and the file reads
  back from the saved image; on a read-only card both phones report an error
  and the image stays byte for byte unchanged.

### Increment 060: Physical CID and CSD register input

- The owner can supply the CID and CSD of a physical card. They are checked and
  reach the firmware through the normal card registers.

### Increment 061: FAT16 image utilities

- tools/make_card.py builds, lists and extracts FAT16 card images.

### Increment 062: Network implementation scope

- IT CELL is complete for its purpose by owner decision and leaves the work list.

## M9.2: Retail games, live control, cellular and hot-swap

### Increment 063: Retail game launch and gameplay

- Memory card now carries real games: the card controller, ROM-card type and
  card-paced DMA let both phones mount a retail game card. Glimmerati from an
  image of its own card (CID via ITERUM_CARD_CID) reaches its menu, character
  creation, game-mode select and an in-game race on both NEM-4 and RH-29.
  At M9.2, this gameplay test used the original card CID supplied manually.
  M9.10 later introduced automatic ECP token and CID calculation for supported
  game-card data, so an original physical card CID is no longer mandatory
  for supported ECP titles.

### Increment 064: Read-only card-driver tracing

- Added a read-only trace of the card driver (GD1DRV.ldd DoControl) for study:
  ITERUM_TRACE_CARD logs each call and, for DoControl(6), the 20-byte card
  information the game reads (the CID reversed, then the CSD command classes).

### Increment 065: Interactive control and script driver

- Live control mode (ITERUM_CONTROL=1): the headless runner takes commands on
  stdin (run, key, hold/release, card eject|insert, shot, quit) so a person or
  another program can play the phone interactively. tools/drive.py scripts it.

### Increment 066: Virtual cell synchronization and registration

- Simulated IT CELL: the MDI DSP peer now answers ENOS layer 1 (PhoNet F0),
  so the phone synchronises, camps, does its location update and registers,
  and the home screen shows signal and the operator name. Band scan answered.

### Increment 067: Roaming and firmware operator names

- Roaming: the SIM and home network are fixed to IT CELL 001 01 on an unlocked
  phone. ITERUM_ROAMING="226 01" makes the cell a visited network; the phone
  shows that operator from the list in its own firmware (CONNEX, vodafone UK,
  3 ITA, ...). tools/networks.json pairs common codes with the firmware's exact
  names for a GUI picker. No SIM-identity or SIM-lock option: the phone rejects
  any SIM that is not the test card, so only the visited cell can change.

### Increment 068: QD card removal and slot behavior

- RH-29 memory-card hot-swap: card eject/insert at run time. The firmware's own
  "Remove mem. card" power-menu item unmounts and says the card can be removed;
  a raw pull triggers its "Unsafe to remove" warning. NEM-4 refuses a runtime
  swap because its slot is under the battery.

### Increment 069: Prior board features retained

- Audio DSP link, keypad with key scripts, UEM watchdog and guest power-off,
  battery-backed clock, QD panel frame read and the ~2.7x core speed-up all
  carried forward from M9.0/M9.1.

### Increment 070: Validation and remaining capabilities

- 190 native checks pass, also under address and undefined-behaviour sanitizers.
  No verified change to the firmware-visible machine from the speed work
  (equal end-state digests). Still open: no SIM identity change, uncalibrated
  timing, no sound output, no Android build yet.

## M9.3: Audio and DSP work

### Increment 071: PCM synthesizer and MCU/DSP audio front end

- Added the audio front end: synth.{c,h} (PcmQueue, SoundSynth) is the
  resampling synthesizer; audio.{hpp,cpp} (PhoneAudio) decodes the MCU/DSP
  mailbox's audio traffic.

### Increment 072: Key tones, volume and DevSound stream

- Key and alert tones (PhoNet resource 0xF3, message 0x29) and their volume
  sub-block now play, and the DevSound PCM stream (resource 0xE8:
  open/start/data/stop/close) is read from guest SDRAM, gained and mixed. Both
  are produced directly, the cellular DSP having no program to run here; MP3/AAC
  through the real audio DSP is the next stage.

### Increment 073: Host PCM output and optional WAV capture

- Output is 16-bit mono at 48 kHz, taken by the frontend. ITERUM_AUDIO=<file>
  writes a WAV of a run; it is off by default and does not affect state.

### Increment 074: Measured key tones and determinism

- Verified: a cold boot with six key presses produces six 1760 Hz key tones at
  exactly the press times on both boards. The NEM-4 firmware also requests one
  brief 1760 Hz tone during start-up; the RH-29 does not. Determinism holds
  (two 2.0e9-cycle NEM-4 cold boots: bc84115c08e581ec, identical). 197 checks,
  up from 190: synth tone/silence and the DevSound open/start/data path.

### Increment 075: Audio behavior regression baseline

- Note: making the DSP answer tone/DevSound traffic that it previously ignored
  changes the firmware's path, so the full-boot digests move from M9.2 by
  design; the handoff re-baselines them.

### Increment 076: NEM-4 TMS320DA250 execution and serial link

- Audio DSP (NEM-4): added a model of the real TMS320DA250 - dsp_cpu.{c,h}
  (the DSP CPU, DspCpu), dsp_chip.{c,h} (the chip peripherals, DspChip),
  audio_dsp_core.{c,h} (AudioDspCore), dsp_log.{c,h}. The audio_dsp wrapper now
  runs the real DSP when its flash image is provided (ITERUM_ADSP_FIRMWARE),
  bridging the ADSPComm serial link across the MCU/DSP clock domains, and falls
  back to the functional peer otherwise. Validated: the DSP boots its firmware,
  handshakes with the MCU over a full boot (432/447 link bytes, 0 bad), and
  powers down cleanly; determinism holds.
  Decoded MP3/AAC output is wired to the same 48 kHz sink but not yet captured
  from a confirmed playback scenario.

### Increment 077: Milestone-specific card identity behavior

- Manual CID input was the available mount-time identity mechanism at M9.3.
  Automatic MMC identity selection and ECP token calculation were introduced
  at M9.10; manual CID input remains an optional override in the current build.

## M9.3b: SIM identity investigation

### Increment 078: Firmware-side SIM acceptance criteria

- Characterised why the phone rejects non-test SIMs. The rejection is inside the
  unmodified firmware (the "SIM card rejected" screen), not the emulator's SIM or
  cell: the cell accepts the location update without checking identity, and a
  fully consistent identity is still refused. Verified acceptance rule: MCC must
  be 001 (the reserved test-network MCC) and MNC must be 00..09. Registered:
  001-00, 001-01, 001-02, 001-09. Rejected: 001-10, 002-01, 226-10 (all show
  "SIM card rejected"). So this firmware is a field-test build gated to test
  SIMs; a real-operator identity cannot attach without retail firmware, which is
  out of scope (no firmware patches).

### Increment 079: Configurable home identity and guardrails

- Added a configurable SIM/home identity: NetworkProfile::identity() and the
  ITERUM_SIM="mcc mnc" option set it (and camp there). isTestAccepted() reports
  whether an identity is within the firmware's gate; the frontend warns when a
  set identity is outside it (it will be rejected by the phone). The visited-cell
  roaming name list is unchanged. 203 checks (+6).

## M9.5: ARM920T instruction timing

### Increment 080: Per-instruction cycle costs

- Replaced the 1-instruction-per-tick time base with real per-instruction
  ARM920T cycle costs (ITERUM_TIMING=cycles): base one cycle, +2 for a taken
  branch or any PC write (pipeline refill, detected generically as the next PC
  differing from sequential), one cycle per register for LDM/STM, the ARM9
  early-termination multiply penalty (2-5 cycles by multiplier magnitude),
  SWP as its read+write, and SWI exception entry at three. Data-access cost is
  counted in CPU::read/write; instruction fetch stays folded into the base.

### Increment 081: Measured pipeline timing and guest pacing

- Measured average over a NEM-4 cold boot: 1.63 cycles/instruction (QD 1.55),
  so the guest now does ~64 MIPS of work per emulated second rather than the
  flat model's implausible 104 MIPS - the correction that stops the UI and
  games feeling faster than the real phone. Timers and the RTC are unchanged;
  they already read the tick, which is now a true 104 MHz cycle.

### Increment 082: Cycle timing default and flat-mode regression

- Cycle timing is the default (accuracy over bit-exact continuity). The new
  default NEM-4 cold-boot digest is e37e0cf3d79473c5 (deterministic: a repeat
  2.0e9-instruction boot matches). ITERUM_TIMING=flat restores the legacy 1:1
  base and its bit-exact digest d7085259b2cba7a, kept for regression diffing.
  Both boards boot to the same Nokia logo at a matched emulated-time point,
  landing on the same firmware PC.

### Increment 083: Timing-stage native assertions

- 216 native checks pass (+13): per-class cycle costs and the flat-mode guard.

### Increment 084: Remaining memory and audio work

- Still open: memory-system timing (I/D cache model, SDRAM and peripheral wait
  states) for Stage 2 accuracy; capturing a real MP3/AAC decode through the DSP.

## M9.6: Memory-system timing

### Increment 085: Separate instruction/data cache timing

- Added an ARM920T memory model on top of the instruction timing: separate
  16 KiB I and D caches (32-byte lines, 64-way, 8 sets, MVA-tagged, round-robin)
  predict hit/miss from the page descriptor's C/B bits and the CP15 cache-enable
  bits; a miss pays a line fill. Uncacheable reads and non-bufferable writes pay
  a wait state; bufferable writes post to the write buffer and don't stall. The
  firmware's own c7 invalidate/clean ops flush the tag model. Latencies are
  calibratable (ITERUM_MEM_LINEFILL/UNCACHED/DEVICE).

### Increment 086: Region-specific waits and sequential fetch

- Latency is region-aware: a cache line fill and an uncacheable SDRAM/NOR access
  are cheap; only true CBUS/UEM/ASIC peripheral registers pay the big cost. This
  matters - a flat 8-cycle uncached penalty powered the QD off mid-boot (its
  boot-time delay calibration is sensitive) and suppressed the Nokia logo. Two
  fixes make it faithful and robust: (1) uncached memory is a few cycles, not a
  peripheral's; (2) sequential instruction fetch streams through the prefetch
  buffer, so only a new 32-byte burst or a branch pays the latency, matching how
  MMU-off boot code actually runs. Both boards then boot to the logo cleanly.

### Increment 087: Cold-boot pacing and deterministic digests

- Average over a cold boot rises from 1.63 (pipeline only) to ~2.2 cycles per
  instruction (NEM-4 2.18, QD 2.15), i.e. ~47 effective MIPS - the memory stalls
  the real hardware takes. Deterministic (NEM-4 393ba6f96c2647c6, QD
  bb71be74c7241f64, each repeated). ITERUM_TIMING=flat still bypasses the whole
  model and reproduces d7085259b2cba7a bit-for-bit.

### Increment 088: Memory-stage assertions and open refinements

- 295 native checks (+2 over M9.5's cache-geometry set): region classification
  and fetch streaming. Still open: write-buffer depth and drain, distinct SDRAM
  vs NOR fill latencies, and TLB-walk memory accesses.

## M9.7: MMU page-walk timing

### Increment 089: Descriptor-read timing on TLB misses

- A TLB miss now charges its hardware page-table walk: one descriptor read for
  a section, two for a coarse/fine second-level page (ITERUM_MEM_WALK, default 4
  cycles each). Previously the walk's memory reads were free. Only charged when
  the modelled TLB actually misses, so the ITERUM_NO_TLB debug path is untouched.

### Increment 090: Page-walk and boot validation

- Both boards still boot to the Nokia logo; 298 native checks (+3): section walk,
  two-level walk, and TLB-hit-no-walk.

## M9.7: Physical hardware calibration

### Increment 091: Owner-measured QD boot comparison

- Calibration check against a working QD (owner-measured, cold boot): real device
  shows the Nokia logo ~4.6 s after power (minus stopwatch reaction time). The
  emulator draws the logo between 4.05 s (absent) and 4.44 s (present) of emulated
  time - a match within reaction-time error, with no constants tuned to it.

### Increment 092: Instruction count versus emulated time

- The instruction count to the logo (~330 M) is firmware-fixed; only the time base
  converts it to seconds. Flat 1:1 gives 3.2 s (too fast); the full cycle+memory
  model gives 4.4 s. The memory-system timing is what closes the ~1.4 s gap, so
  this is direct evidence the timing work makes the phone run at hardware speed.

### Increment 093: Second hardware timing anchor

- Open follow-up: owner also measured panel/backlight on at ~2.2 s; correlating
  that to the emulated first-LCD-power event would add a second anchor.

## M9.8: Game-card identity and cycle timing

### Increment 094: Game loader identity-check diagnosis

- Established that the launch-time "phone restarts" seen on game cards is the
  loader's own card-identity check: it hashes the card's manufacturer and
  product-name fields (with a key from the firmware) and compares to the card's
  nokia.dat, shutting the app down and restarting on a mismatch - the same gate
  real hardware applies. The earlier reading of this as a game-mode reboot to
  follow was wrong; an experimental warm-reset-on-power-off hook was reverted, so
  a rejected card correctly restarts as hardware does.

### Increment 095: Physical-card CID verification

- With the original card's 16-byte CID the check passes and retail titles run.
  Decoded the owner's recorded card-ID string to the CID and confirmed it against
  the card's own nokia.dat (matching hash and valid CRC7) before any run.

### Increment 096: Game execution at default cycle timing

- Cycle-accurate timing is correct for games, not only boot: a non-protected
  title runs to its menus under the default cycle model, and a copy-protected
  (ECP) title does too once mounted read-only (write-protected), which such
  titles require. An apparent cycle-timing crash was in fact a writable mount
  failing that write-protect check, not the timing model. ITERUM_TIMING=flat
  stays available as a separate option; no timing compromise was needed.

### Increment 097: Ordinary-card preparation tool

- tools/synth_card_id.py: for a non-protected card whose CID cannot be read
  without special MMC hardware, mint a self-consistent CID + nokia.dat from the
  firmware key table so the loader check passes. Mints a fresh synthetic identity;
  does not recover any real or protected one, and is for non-protected titles only.

### Increment 098: Blank FAT16 card creation

- tools/make_card.py gains a `blank` mode: empty pre-formatted FAT16 cards at
  preset 8/16/32/64/128 MiB sizes, mountable rw or ro.

### Increment 099: Frame-rate observation command

- Added a `mark` control command logging cycles and pixels drawn, for measuring
  on-screen frame rate across a run interval.

## M9.10: Automatic MMC identity integration

### Increment 100: Native MMC identity selection

- Integrated the automatic CID selection and independent nokia.dat recovery
  into the updated project. The selected identity is exposed by the native MMC
  state machine before guest commands; no changes to firmware or game files.

### Increment 101: Opt-in physical CID override

- Manual override remains opt-in (ITERUM_CARD_CID_ENABLED=1). A valid nonempty
  manually supplied CID takes precedence over ECP, digest recovery and cache;
  a disabled saved CID is ignored.

### Increment 102: Automatic ECP and ordinary digest recovery

- Automatic ECP calculation uses supported ECP file sets, checks the root
  nokia.dat against the loaded firmware when present, and retains verified
  recorded CID metadata when available. Non-ECP nokia.dat cards use verified
  recorded metadata, revalidated cache, or bounded manufacturer/product hash
  recovery. Unrecoverable digest data requests a manual CID rather than
  silently inventing a matching identity.

### Increment 103: Synthetic identity and incomplete-inspection guardrails

- Ordinary non-ECP cards lacking nokia.dat receive a deterministic CRC-valid
  synthetic identity; writable cards retain it in an adjacent sidecar. Blank
  erased/unformatted media also receives an ordinary identity. Nonblank media
  with incomplete identity inspection (including incomplete ECP sets) requests
  a manual CID instead of falling back to an ordinary synthetic identity.

### Increment 104: Preservation of existing native functionality

- Preserved the uploaded source's existing timing, CPU, bus, memory, audio,
  firmware, display, network, blank-card creation and FPS mark command. The
  existing explicit non-ECP offline card preparation tool remains available;
  its output now also includes the manual override enable setting.

### Increment 105: Native and portable identity validation

- Native Linux x86-64 build succeeded; 298 existing core checks and 122 CID/MMC
  checks passed. All 122 identity checks also passed without OpenSSL. Blank
  FAT16 image creation and empty-directory listing passed. Firmware and retail
  images were not bundled with the updated input, so real-board firmware mount
  and guest-side game launch tests were not repeated in this checkpoint.

## M9.11: Optional CPU overclock and expanded SDRAM

### Increment 106: Performance mode prototype

- RazvanG prototyped an optional CPU overclock through ITERUM_OC and the live oc command. Stock operation remains the default. The user-reported Call of Duty prototype benchmark measured 9.2 FPS at x1, 21.4 FPS at x3, 21.3 FPS at x6, and 9.2 FPS after switching back to x1. These are reported prototype observations, not an independently reproduced game benchmark for this integrated build.

### Increment 107: Independent CPU and board time

- Implemented a nominal 104 MHz board clock separate from the CPU cycle counter. Timer IRQs, RTC, audio/DSP, UEM watchdog, Bluetooth, SIM, MMC, DMA and keypad continue to use the single stock-rate board timeline. Stock x1 without a mode change preserves the original scheduling path.

### Increment 108: Live clock changes without elapsed-time jumps

- Added exact rational phase preservation across integer factors 1..64, including fractional board ticks. Reverting to x1 keeps the accumulated board time and existing device deadlines. No firmware, game or MMC identity changes are involved.

### Increment 109: Overclock configuration and diagnostics

- ITERUM_OC selects the startup factor; oc MULTIPLIER changes the running CPU multiplier. Invalid factors and malformed input are rejected. FPSMARK retains retired/pixels and adds oc and board_ticks; equal board-time intervals can be compared even across multiplier changes. Pixel writes are a framebuffer-equivalent throughput estimate, not a guaranteed count of distinct displayed frames.

### Increment 110: Expanded SDRAM and aperture protection

- ITERUM_RAM accepts 16..32 MiB, default 16 MiB. The maximum mapped extent stops before the ASIC aperture at 0x0C000000. Larger mappings are rejected rather than masking device registers. Retail firmware may still expose only its stock usable RAM.

### Increment 111: Validation and follow-up

- Native Linux x86-64 compilation succeeded. All 298 original core checks, 122 ECP/MMC identity checks and 403 new OC/SDRAM checks passed (823 total). The new checks exercise all 64 integer multipliers, exact fractional live switching, nominal timer, sound, SIM, Bluetooth, MMC, DMA, keypad and watchdog deadlines, RTC persistence, and the expanded SDRAM boundary. Genuine firmware/game inputs were not bundled, so integrated game performance, full-boot clock-domain compatibility and OS recognition of expanded RAM remain follow-up validation.


## M9.12: Automatic IMEI checksum

### Increment 112: Custom IMEI normalization

- Added a shared native IMEI helper accepting 14 identity digits or a complete
  15-digit input. The final Luhn check digit is always calculated from the
  first 14 digits. An incorrect supplied check digit is replaced, leading
  zeros are preserved, and malformed lengths/non-decimal input are rejected.

### Increment 113: Frontend integration interface

- Added the firmware-independent `iterum --imei` command, which returns the
  canonical 15-digit IMEI. Graphical frontends can use the shared helper in
  `src/imei.hpp` to present an automatically calculated, read-only final digit.
  The native package remains headless; no frontend is replaced or added.

### Increment 114: Guest device identity compatibility

- Integrated IMEI normalization into ITERUM_IMEI at startup. The original
  security record retains its 14 identity digits and nibble-swapped A/F
  framing; the display checksum is not inserted into the guest record.
  The separate raw ITERUM_DEVICE_ID override remains unchanged and retains
  precedence. Neither the OC path nor automatic MMC CID selection was modified.

### Increment 115: Validation and documentation

- Native Linux x86-64 compilation succeeded. All 817 core checks (including 403 OC/SDRAM checks and 116 IMEI checksum/encoding checks) and 122 ECP/MMC identity checks passed, for 939 total. Ten additional standalone IMEI CLI checks passed without firmware. The README documents 14/15-digit input, automatic checksum calculation, frontend integration, the unmodified guest identity record, and raw device-ID precedence. No firmware or game runs were repeated.

## M9.13: Current DSP cores and measured timing

The work below was first built on M9.4 and is merged here into M9.12. All
M9.12 features are kept: overclock, expanded SDRAM, IMEI, SIM identity,
automatic card identity, blank cards and the ARM920T timing model.

### Increment 116: Audio DSP

- The ported DSP core, chip peripherals and audio DSP follow the current
  ngage-emu, under the ITERUM names. The codec clock no longer stops while the
  firmware plays, and the DSP reaches the memory card slot. The Music player
  plays an MP3 from the card (NEM-4), which closes the open item of M9.3.

### Increment 117: Cellular DSP

- ITERUM_RADIO_DSP=1 runs the cellular DSP's own program from the phone's
  firmware on both boards, in place of the functional peer. IT CELL is sent as
  modulated bursts; the phone finds it, registers and shows full signal.
- The functional peer answers with the access value ENOS sends (F0/0x0C byte 2)
  instead of drawing one.

### Increment 118: Measured timing

- ITERUM_TIMING=measured, the default, uses published cycle measurements of a
  real NEM-4: load delays, 16 KiB instruction and 8 KiB data caches (2-way, 16
  byte lines), write buffer, SDRAM rows, flash, peripheral bus and TLBs. RH-29
  is assumed to be alike. ITERUM_TIMING=cycles is the M9.12 model, unchanged:
  the first 120 M instructions of both boards end with M9.12's digests. flat is
  as before.
- Nokia logo on RH-29: 4.35 s measured, 4.27 s cycles, about 4.6 s on the
  owner's phone by stopwatch.
- With measured timing the instruction limit and run count board ticks.
- Aborts part way through a multiple transfer keep the registers. Unaligned
  accesses, LDRT/STRT and undefined instructions in user code behave as on the
  processor.

### Increment 119: Devices as measured

- Timer flags, interrupt acknowledgement, DMA channel enable, interrupt level
  and memory copies, memory card times, NOR word program time and status.

### Increment 120: Idle skip and phone restart

- With measured timing, passes of the firmware's idle loop that cannot differ
  are counted instead of run. The end state is identical with
  ITERUM_NO_IDLE_SKIP=1. A cold boot demonstration takes about half the time.
- A restart asked for by the guest restarts the phone instead of stopping the
  run. The restart command does the same.

### Increment 121: Sound mixing

- Sources are mixed by board time. The earlier mixer inserted a zero sample
  about once a second, and long runs in live control lost sound.

### Increment 122: Windows build and notices

- `make windows` cross-builds iterum.exe with MinGW-w64.
- THIRD-PARTY-NOTICES.md: the ported DSP files carry ngage-emu's MIT notice.

### Increment 123: Validation

- 871 core checks (all of M9.12's, two DMA and card deadlines updated to the
  measured times), 122 identity checks and 836 DSP checks: 1829 in total.
- Both boards: cold boot, setup, contact, switch off and warm boot; restart at
  the home screen with OC x3 and back to x1; both DSPs with their own programs.
- Not run: a retail game, AAC, and the game benchmark of M9.11.


## M9.19: Combined experimental hardware integration checkpoint

M9.14 through M9.18 are not separate releases. This combined increment set
starts directly from M9.13 and preserves its historical validation evidence.
New optional modes should be evaluated independently before being enabled
together. These are implementations for testing, not claims of completed
hardware conformance.

### Increment 124: Functional cache contents

- Introduced actual 16 KiB I-cache and 8 KiB D-cache line data (16-byte lines,
  two ways), write-back with physical backing, write-no-allocate and
  CP15 clean/invalidate, opt-in with measured timing.
- Actual guest MOV/LDR/STR/MCR instructions test stale instruction/data cache,
  dirty write-back and externally modified memory. The M9.13 timing-only
  model remains the default. Write-buffer and cache-lockdown behavior still
  need qualification.

### Increment 125: UEM, battery and peripheral clocks

- Battery state/current/voltage, charger injection, charge switch, ADC conversion
  latency, VBAT gate, CBUS completion flags and optional guest timer divider.
  Battery auto-load estimates skipped-idle time only; hardware sleep and the
  actual DPLL frequency changes remain unresolved.

### Increment 126: MMC and service UART

- CMD15 (GO_INACTIVE_STATE) suppresses card responses until reset/power-cycle;
  CID and existing automatic/manual/synthetic selection are retained.
- Optional FBUS transmit/receive queues with fractional baud divisor, TX/RX
  event flags and wake interrupt, isolated from the host's serial devices.
- Full MMC erase/password and stock guest Format qualification are outstanding.

### Increment 127: Companion firmware and native JIT foundation

- Added ARMv4T companion execution and Bluetooth firmware/module integration
  from supplied MIT-licensed material, including x86-64 and AArch64 backends.
- x86-64 interpreter/JIT randomized differential regression; no original
  module firmware run or RF/host pairing test in this checkpoint. The main
  handset ARM920T interpreter remains unchanged.

### Increment 128: Isolated packet connectivity

- Added a functional GPRS cell peer and bounded manual IP packet injection
  and retrieval, opt-in on the default home network with functional DSP.
  Existing test-network and roaming options remain in the default mode.
- Packet protocol unit tests, not a Symbian browser/Internet demonstration.
  Real cellular DSP GPRS and any host network integration remain outstanding.

### Increment 129: Research evidence and validation

- Preserved supplied physical benchmark source, measurements and hardware
  notes in research/ with original licence. These are not new M9.19 hardware
  measurements.
- Full source and fresh Linux x86-64 binary; MinGW build recipe retained,
  Windows binary not available in this checkpoint.
- 909 core, 122 ECP/MMC identity, 836 DSP and 169 companion checks passed,
  2,036 total. The 169 include one aggregate comparison of 400 randomized JIT
  programs against the interpreter. Five blank FAT16 capacities also parsed.
- New synthetic regression evidence in validation/. Firmware and game
  images were not available, so M9.13 hardware/firmware evidence is historical
  only, and no new OS boot or retail game validation is claimed.

## v0.19: Native MMC format path and new release numbering

### Increment 130: Guest-owned MMC filesystem creation

- Retired the M naming convention for new releases. v0.19 starts directly
  from M9.19; main ARM920T JIT development remains deferred.
- Added `tools/make_card.py raw` for the five standard virtual MMC sizes.
  Creates only FF-filled sectors and refuses to overwrite an existing image.
  Folder import remains available. The old host formatter is explicit
  `generic-blank`; native `blank` now copies qualified guest captures.
- MMC CMD35/36/38 supports CSD-derived erase groups, R1b programming busy,
  status polling, reset cancellation in the atomic model and read-only
  protection. No host-generated Nokia folder structures are created.
- Added low-level command logging and erase counters. Existing automatic ECP
  CID, non-ECP digest recovery, manual override, and ordinary synthetic CID
  logic remain unchanged. Writable image saves now reject an existing
  conflicting temporary file.
- Added `inspect_card.py` for read-only FAT12/16 geometry, metadata, file
  hashes, directory structure, and comparison of physical and emulated MMC
  images. Synthetic test fixtures are not claimed to be Nokia output.
- 987 core checks, 122 identity checks, 836 DSP checks, 169 companion checks
  plus 30 card-tool checks, 2,144 total. The new controller tests exercise
  erase and subsequent DMA filesystem-sector writes on NEM-4 and RH-29.
- Timing of erase is nominal and FF/atomic erase behavior is uncalibrated;
  password locking, FAT32 identity/inspection and comparison against actual
  physically formatted cards remain outstanding.

### Increment 131: Genuine Nokia-formatted MMC presets

- Independently booted original NEM-4 4.03 and RH-29 4.10 firmware and
  completed the native Memory card Format process on fresh 8, 16, 32, 64
  and 128 MiB media. Captured all ten complete sector images.
- Native EPOC superfloppy layouts, FAT12 on 8 MiB and FAT16 at larger
  sizes, stock geometry, two matching FAT tables, serials, attributes,
  timestamps and all nine native directories are preserved byte for byte.
- Native `blank` now clones the selected board-specific compressed raw
  image and checks exact length and SHA-256. Missing or corrupt presets
  fail explicitly; no generic fallback. The optional explicit
  `generic-blank` fixture and folder import remain available.
- Both 128 MiB formats completed their full writes before the screensaver
  obscured the name dialogue. Accepted "Memory card" with the original
  name option on cold remount; compared before and after and verified that
  only the 11 volume-label bytes at offsets 43-53 changed on each board.
- Updated list/extract to use bounded FAT12/FAT16 parsing so it handles the
  authentic native 8 MiB FAT12 cards. Added capture, registration and mount
  verification helpers. Captures retain their original timestamps/serials.
- Both 8 MiB preset clones were cold-booted on matching stock firmware:
  correct Memory card info screen, no writes/erases, identical SHA-256.
  All ten clones accepted with read-only and writable settings at zero
  guest instructions. No game launching or physical format comparison in
  this qualification.
- Final regression: 987 core, 122 ECP/MMC identity, 836 DSP, 169 companion
  and 122 card-tool checks passed (2,236 total), plus 20 native-preset
  mount-mode checks and two real guest cold-remount runs. Main CPU and
  identity selection implementations remain unchanged. No Windows binary;
  fresh Linux x86-64 build and Windows build recipe included.

## v0.20: Persistent handset and battery-backed RTC

### Increment 132: Persistent virtual phone profiles

- Normal `bringup` launches now select an automatically persistent device
  profile, separated by board, firmware content and optional handset name.
  Preserve the original firmware's NOR writes and its native first-boot
  initialization rather than recreating C: each launch.
- Retain compatible explicit `ITERUM_FLASH_STATE` files. Add an explicit
  disposable `ITERUM_FRESH=1` mode for research fixtures, a configurable
  private state root and independent named profiles.
- Refuse mismatched/corrupt state, conflicting output paths, orphaned
  clock files, stale or active profile locks and incomplete temporary
  saves. Never erase storage to recover automatically.

### Increment 133: UEM backup clock and native RTC setting

- Save the UEM hardware counter, subsecond phase, RTC status and alarm
  registers separately from the main-battery and NOR domains. Advance
  by nonnegative elapsed host time while powered off without injecting
  a host calendar value. Add deterministic offline timing for replay.
- Retain legacy clock state without inventing unavailable elapsed time.
  A missing clock state does not require C: formatting.
- Trace and model the genuine RTC driver's interrupt-driven time-setting
  sequence, including second-boundary interrupts, UEM status and mask,
  guest day-counter reset and the hour/minute load strobe. The firmware
  sets its own validity marker and stores its own date.
- RTC periodic subevents, alarm compare and exact oscillator/latch timing
  are inferred; physical-device qualification remains outstanding.
- Regression: 1,005 core, 122 ECP/MMC identity, 836 DSP, 169 companion
  and 122 card-tool checks (2,254 total); 11 additional profile-selection
  checks and 20 native MMC preset mount-mode checks. No main CPU JIT
  development or changes to MMC identity selection.
- Both original firmware cold-to-warm runs passed with explicitly set
  calendar/time, the test contact retained, genuine guest power-off,
  and no time/date prompts on restart. C: sector erases: NEM-4 140/0,
  RH-29 142/0 (cold/warm). An isolated NEM-4 test fixture simulating
  more than 24 hours of shutdown advanced the guest to the next day with
  no C: erases. Factory reset UI path and physical RTC remain unqualified.

## v0.21: Host Browse and optional native clock bridge

- Host-side MMC Browse edits an unmounted FAT12/FAT16 image directly
  without adding a utility to the phone. Supports Explorer file clipboard
  paste, file/folder import/export, rename, delete and new folders.
- Atomic verified image updates, shared mount/editor lock, unchanged
  boot geometry, existing metadata and CID sidecar. Import/export and
  rollback tests on all ten board-specific native-format presets passed.
- Optional native RFs service tested from a disposable card. C: connection
  requests it through an automatic maintenance session verified on the two
  stock menu layouts, not an installed internal-flash utility. No startup recognizer is included.
- Optional native PC local time/date synchronization tested while the
  helper runs. Automatic background sync in a normal session without a
  helper remains incomplete. The QD also displayed a date one day ahead
  after a confirmed native setting and subsequent normal reboot.
- Preserved v0.20 profile persistence, 8/16/32/64/128 MiB presets,
  automatic MMC identities and the main ARM interpreter. No main CPU
  JIT added. Windows GUI execution and protected-game sessions not tested.

## v0.22: QD live MMC Browse

- QD E: Browse now prompts the stock power menu safe-removal sequence,
  verifies the genuine firmware confirmation, flushes and releases the
  MMC image, opens the host-side editor and reloads/reinserts the card
  when Browse closes. No guest restart or helper installation is required.
- Runtime media reload shares the existing mount and automatic CID/CSD
  identity logic, preserving the synthetic sidecar policy and manual
  overrides. The slot retains its controller registers, clock and counters.
- Added guards for image ownership, stale-write prevention and reinsertion
  failure recovery. The frontend pauses the running virtual handset while
  the unmounted image is edited; firmware resumes and detects reinsertion.
- Added separate short-press and hold power controls. The QD flow is
  verified for the stock English RH-29 4.10 power menu and safe notice;
  other layouts are refused rather than clicked blindly.
- C: maintenance, NEM-4 behavior, native MMC preset images, RTC and ARM
  interpreter remain unchanged. Windows launcher source is included but
  not executed on Windows; protected games have not been tested.


## v0.23: Optional host date and time at startup

- The saved launcher checkbox now applies on normal phone startup, without
  a helper, MMC, storage bridge or additional guest boot. Off by default.
- Recognizes the firmware-written PMM clock catalogue, sets the two native
  active calendar payloads in the private flash overlay, and initializes
  the battery RTC time with a zero day anchor. The optional host service
  provisioning preserves source firmware, C:, card and existing alarm
  values; invalid calendar or unsupported PMM layouts are refused.
- Explicit operator restart with sync selected reapplies the host clock.
  No background clock override from Browse or the normal guest run loop.
- Fresh blank-media provisioning retains the factory-format request and
  the firmware's first-boot dialogs. When disabled, native RTC persistence
  remains the default. No main CPU JIT or MMC identity changes.

## v0.24: Any firmware version, with an origin check

### Firmware import

- Replaced the two fixed header fingerprints with the ROM's own MD5 table,
  which the existing decode satisfies in every RH-29 version supplied.
- Import accepts modified files: bad record checksums and records outside
  the flash are counted and reported instead of refused. Files that cannot be
  parsed (not an A2 image, truncated) are still errors.
- Origin reported from SHA-256 fingerprints of 291 known files, separately
  from the ROM check. Shown by the CLI, `--identify` and the launcher.
- PPM is optional for combined images. Wrong model selection is corrected
  from the firmware header.
- Memory card key table located by content instead of a V04.10-only offset.
- `verify_rom.py` handles combined images. New import regression tests.

## v0.25: Launcher menu bar

- Added File, Phone, Options, Tools and Help menus: recent firmware, card
  creation by size, pause, screenshots, screen size, CPU speed, memory,
  battery, network, IMEI, experimental DSP/Bluetooth options, firmware
  details and an About box. Emulator core unchanged from v0.24.
- Speed and battery changes reach a running phone; other hardware settings
  apply when it is next started. All settings are saved.
- C: maintenance sessions use the same phone settings at stock CPU speed.

## v0.26: LCD filters in the launcher

- New live control command `view` returns the screen through a filter chosen
  per call; `shot` keeps its fixed settings for Browse and maintenance.
- Options, LCD filter: the four filter modes, pixel grid and tone strength,
  applied live. Screenshots as displayed or in original size.

## v0.27: Separate screen window

- View menu with a detachable second screen: 1x to 8x or by dragging, full
  screen, always on top. The built-in screen can be hidden meanwhile.
- Screen size and LCD filter moved from Options to View.
- PPM output is written in one block; the picture is unchanged.

## v0.28: Memory card options and game .zip

- Card menu: read-only, card ID source, MMC ID entry, ID reading, `.zip` dumps.
- `tools/game_card.py`: verified card from a zipped dump, ECP detection and
  comparison of a card with its archive.
- Warnings for ECP games on writable cards and with unsuitable IDs.
- Core: `ITERUM_CARD_AUTO_ID`, generic identity, `card set` while detached.
- Live removal: read-only cards need no menu entry, which the firmware does not
  offer for them; the power menu is now recognized when it opens lower down.
- Options: timing model, temporary phone, audio DSP firmware.

## v0.29: PC keyboard, key mapping and sound

- Keyboard and mouse hold phone keys for as long as they are held, several at
  once; short taps are stretched so that the phone notices them. Key mapping
  window. Clear and Edit added to the on-screen keypad.
- Live sound through waveOut or an installed player; core command `sound`.
- Launcher loop in 1/30 s slices, drawing beside the running core.
- Windows executable included and the launcher tested under Wine.

## v0.30: Simpler main window, folders as cards

- Main window reduced to device, firmware, memory card, start and power keys;
  status bar; full device names; last firmware selected at launch.
- Folders can be opened as a memory card, like .zip dumps. The card builder
  takes either and produces the same image from the same files.

## v0.31: Performance settings in the main window

- CPU speed and memory on the main window; 8x (832 MHz) added to the choices.

## v0.32: N-Gage QD for the Americas (RH-47)

- New device `rh47` with its own IMEI type code and an 850 MHz test cell.
- The virtual cell answers scan request 0x55, used by RH-47, and reports the
  carrier it is really on. Behavior for NEM-4 and RH-29 is unchanged.
- Version text with one-digit major numbers recognized; RH-29 and RH-47 told apart.
- 16 RH-47 files added to the known firmware list.

## v0.33: Speed and FPS display

- Live speed and frame rate on the main window and the separate screen.
- Core counts the frames drawn by the phone; control command `stats`.
- Notice about the IMEI when RH-47 becomes the device. A device chosen by hand is
  kept, with the firmware last started on it.

## v0.34: Original N-Gage firmware and music

- N-Gage (NEM-4) firmware was taken for a QD. The device is now read from the
  flash addresses in the MCU file instead of header word 0x17C.
- 94 NEM-4 files added to the known firmware list: V03.03 POS, V03.47, V04.03
  and V04.17 POS.
- Audio chip firmware found beside the MCU file; menu Automatic, None, file.
- Cards made from music are at least 16 MB, which the Music player requires.
- The launcher offers a 2x CPU for V04.17, which restarts repeatedly at stock speed.
- The core tests run on a thread with a larger stack.

## v0.35: The real N-Gage QD

- QD: peripheral bus and timers 0 to 4 follow the clock register (104 / 3 MHz);
  bus access times by divider; flash line fills of 43 and 64 cycles.
- Memory DMA times of each phone; cycles between rows and from flash corrected on
  the N-Gage, where they had been read as bus clocks. QD address and step rules.
- QD flash: erase times, 1 MB and 512 KB partitions, sector protection, ID words.
- QD chip revision 1081h, panel 29h with scan directions and status, sensors,
  idle inputs, GPIO and memory controller words, BL-6C.
- Mask ROM entries +908, +F28, +F2A and +F32 of the QD's chip. An unknown entry
  stops with its address.
- Chip watchdog at 0x0C150006 on both phones.
- Bluetooth: version, features, buffers and handshake of the module's firmware.
- Core tests: 1075 checks.

## v0.42.1: Charging, live cards, level with the Android version

- UEM: request register 05h clears by writing one, like 15h; masks 06h and 16h
  apply to all of their bits. The charger's requests never ended before, and
  ENOS stopped in Energy_task.c line 658 with a full mailbox.
- UEM interrupt line is a level: group 2 bit 15 is up again at once after an
  acknowledgement while a request is open. The kernel's first handler
  acknowledged it before ENOS could see it, and the watchdog restarted the phone.
- Current sensor (CBUS 81h, 82h, 85h, 8Dh, 8Eh) measures and reports on interrupt
  source 46; second bank of the interrupt controller; write to its +10h.
- Battery readings no longer force CBUS and ADC timing, which switched the QD off.
- CPU: SPSR access in user and system mode.
- `card prepare` settles ID and `nokia.dat` at once; original `nokia.dat` kept.
- Card IDs in file names are no longer used.
- Launcher: battery and charger of the PC, cards in a running QD, consistent key
  names, home network ITERUM, new About, Changelog window.
- Windows: UTF-8 file names (`src/windows/iterum.manifest`).
- Core tests: 1102 checks.

## v0.42.2: Bluetooth application

- Functional Bluetooth module: keeps and returns its name (0C14h), accepts Write
  Current IAC LAP (0C3Ah), and runs an inquiry (0401h, 0402h) that ends after its
  length with nobody found. Unknown commands are logged.
- Core tests: 1106 checks.

## v0.42.3: Nokia's two resets

- `tools/phone_reset.py`: dials `*#7780#` or `*#7370#` on the home screen; the
  phone asks its own question and for its lock code.
- Android: one phone for the app, kept when Android discards and recreates the
  activity (it used to start a second phone, seen as a restart).

## v0.43.6: Game Mode and frozen phones

- `freeze FILE`, `ITERUM_THAW` (`src/snapshot.cpp`): the complete running phone in a
  file of about 5 MB. It is refused by another build or layout, with other
  settings, or after the phone has been used since. A thawed phone gives the same state
  digests as an uninterrupted one, on x86-64 and ARM, for both phones.
- `clock`: sets a running phone forward to the host's time (system time pair, 64-bit
  tick counter, seconds, UEM RTC).
- `drop`: ends without writing phone or card.
- `tools/game_phone.py`, `tools/game_mode.py`: Game Mode for the RH-29 with firmware
  4.10, off until it is chosen. Imported cards are ITERUM's own copies. A phone is
  switched off and on after every game, and one whose game was given up while it
  loaded is dropped: that could leave SoundServer closed for the games after it.
- A writable card's game is opened through the main menu; the phone starts one by
  itself only from a read-only card.
- Launcher: offers to remove a lock that a crash has left behind.
- Tests: `tests/game_mode_test.py`; `tools/game_mode_smoke.py` with firmware and cards.
- Android v0.43 to v0.43.6: Game Mode, see the app's own changelog.

## v0.44: debug log

- Optional debug log on the desktop and in the Android app, off by default: MMC
  commands, firmware and hardware messages, performance, starts and ends of games.
- Fixed: `ITERUM_TRACE_MMC` had no effect on a card that was put in while the phone ran.
- Control command `trace mmc on|off`; `stats` also counts card blocks and idle time.
- Android: card contents are read once, off the window's thread, and remembered until
  the card's file changes.
- Android, fixed: a comment had disabled the clearing of the picture at the end of a
  game, so the phone's previous picture stayed for up to half a second.
- Tests: `tests/debug_log_test.py`.

## v0.44.1: sound beside other apps

- Android: no audio focus is asked for any more. Other apps play on beside the game;
  during a call the game is silent.
- Android: the debug log is shown in the app, with a switch, Copy log and Clear log.
- Lines of the debug log: `2026-12-29 17:45:57 [TAG] text`.

## v0.44.2: About

- Android: special thanks have their own section in About; the limits are no longer listed there.

## v0.45: authentic N-Gage speaker emulation

- Default Authentic N-Gage output for NEM-4, RH-29 and RH-47. Uses the validated 512-tap NEM-4 acoustic FIR model at 48 kHz. Clean output remains selectable.
- Profile derived from synchronized digital firmware PCM and physical speaker/microphone recording. On the Jungle time holdout, relative spectral RMS discrepancy fell from 23.89 dB to 0.58 dB; waveform correlation was 0.977. Medieval independently improved from 23.03 dB to 3.21 dB.
- Android final PCM: direct continuous FIR after the existing clock/stretch resampler. Desktop: standard-library overlap-save FFT on existing audio blocks. Short switching crossfade, per-session history; no extra buffering, no change to the native emulator.
- Existing sound/vibration and volume preferences preserved. No existing audio-output selection means Authentic N-Gage.
- Native binaries, firmware, card identity policy and FastBoot snapshot assets unchanged. Acoustic profile includes the measurement chain; independent QD measurement and hardware nonlinearities remain unverified.
- Tests cover impulse response, direct-convolution equivalence, chunk boundaries, bypass, transitions, session reset and default selection.

## v0.51: Linux on the N-Gage

- CP15 wait for interrupt and the TI configuration register, for operating systems other
  than Nokia's. Linux stopped with "unsupported ARM instruction 0xee070f90".
- The Bluetooth module answers the questions about its settings: device class, scan state,
  link keys, time-outs, scan activity, voice setting, inquiry codes. The values were read
  from its own firmware, V 4.06, run on the companion CPU. Linux' Bluetooth did not start.
- Tested with nglinux (Linux 6.18.71, github.com/ngagesdk/ngage-emu) on the NEM-4 and RH-29.
- Android only: cards with nglinux start from the list of games on a NEM-4 or RH-29 with
  a memory of its own, frozen before Linux takes over; the next start is prepared after
  each one. Exit restores the kept QD.
- All platforms have the same core and version again. Frozen phones keep their format.

## v0.51.1: Exit asks first

- Android only: a question before the app closes from the list of games; status messages
  in the color of the other lines below the screen; one button color in all prompts.
- Core, Windows and Linux programs unchanged. The version is written v0.51.1-internal.
