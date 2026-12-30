# Project ITERUM: N-Gage Once More

**Version:** v0.51.1-internal  
**Research and development:** RazvanG  
**GitHub:** [razvang-dev](https://github.com/razvang-dev)  
**Project inception:** October 7, 2026

## Overview

Project ITERUM is an independent research and development initiative dedicated
to the low-level emulation, technical understanding, and preservation of the
original Nokia N-Gage platform.

Its primary objective is to reproduce the original hardware architecture and
behavior, allowing genuine, unmodified firmware to execute within a virtual
representation of the handset.

### Supported hardware

- **Nokia N-Gage NEM-4 (Starship)**
- **Nokia N-Gage QD RH-29 (Aquarius)**
- **Nokia N-Gage QD RH-47**, the QD for the Americas (GSM 850/1900)

Both devices retain their individual hardware characteristics, memory
configurations, peripheral implementations, and firmware behavior.

## v0.51: wait for interrupt, Bluetooth settings

- `MCR p15,0,Rd,c7,c0,4` halts the CPU until an interrupt is pending at the
  controller, whether or not CPSR masks it. With it masked, execution goes on behind the
  instruction; otherwise the interrupt is taken and returns there.
- The time asleep is counted up to the next event, with the same time and instruction
  count as when it is stepped through (`tests/cpu_test.cpp`).
- The TI configuration register (c15,c1,0) can be written and read. It has no effect.
- The functional Bluetooth module answers Read_Class_of_Device, Read_Scan_Enable, the
  time-outs and scan activities, Read_Voice_Setting, Read_Number_of_Supported_IAC,
  Read_Current_IAC_LAP and the stored link keys as the module's firmware V 4.06 does.
- Nokia's firmware uses none of these. Frozen phones keep their format.

## v0.45: authentic acoustic output

The host output uses the same 512 coefficients at 48 kHz, regardless of NEM-4 or QD. The profile is included in the source research directory as `ITERUM_NEM4_Speaker_Profile_v0.1.json`, with the full measurement write-up. No native emulator state, firmware, or audio registers are changed; the signed Android package reuses the exact v0.44.2 ARM64 native library and firmware/snapshot assets, and desktop uses its supplied native core binaries.

- Android: `SpeakerFilter.java` performs a direct FIR convolution with a duplicated 512-sample circular history. It runs after the existing stretch/resample stage and before AudioTrack. Each Sound instance has its own filter; close, underrun and dropped output reset its history. Clean is bit-exact after a 240-sample (5 ms) transition.
- Desktop: `tools/speaker_filter.py` implements the same causal impulse using 1024-point overlap-save convolution on the existing 480-sample PCM blocks, with no added buffering and no third-party packages. Player audio output has independent FIR history, and the existing worker thread remains responsible for output.
- Default is Authentic N-Gage. Android `authenticSpeaker` and desktop `authentic_speaker` store the explicit choice; absence of a preference means Authentic. There is no forced migration of the sound enable/disable or vibration settings. No artificial noise, distortion or compression is added.
- The 512 taps span 10.67 ms; the deliberate model alignment delay is 96 samples (2 ms). The coefficients have normalized peak frequency response, not calibrated output loudness. Saturation is only the necessary conversion to signed PCM16. Runtime performance on physical Android and Windows devices remains to be confirmed.
- Tests: `tests/input_sound_test.py` (desktop direct numerical reference and block continuity, bypass, switching, default and reset), `Source/android/tests/SpeakerFilterTest.java` (JVM comparison). Validation on Jungle holdout: 23.89 to 0.58 dB RMS relative spectral error, waveform correlation 0.977. QD uses this NEM-4 model by agreement; independent QD equivalence is not established.

## v0.44: debug log

- `trace mmc on|off` switches the MMC command trace while the phone runs.
  `ITERUM_TRACE_MMC` now belongs to the slot, so cards put in later are traced too;
  before, only a card that was there at power-on was.
- `stats` has three more numbers: `STATS BOARD_TICKS FRAMES PIXELS BLOCKS_READ
  BLOCKS_WRITTEN IDLE_TICKS`. Idle ticks are phone time the CPU spent in its idle loop.
- `tools/debug_log.py` on the desktop and `debuglog.hpp` in the Android app add date,
  time and a tag (`[MMC]`, `[GUEST]`, `[PERF]`) and keep two files of at most 8 MB.
- The card driver observer (`ITERUM_TRACE_CARD`) is not part of it: it switches off the
  fast execution path and makes the phone 3 to 5 times slower.

## v0.43.6: Game Mode and frozen phones

What Game Mode is and how to use it is in README.md. This is how it works.

**Frozen phones.** `freeze FILE` writes the complete running phone: processor,
MMU, caches, memory, flash, display, power chip, both DSPs, sound and every
timer, about 5 MB. A core started with `ITERUM_THAW=FILE` goes on from there and
reports `THAW yes`, or `THAW no:` with the reason and starts normally. A frozen
phone fits only the core that wrote it (same processor family and layout; raise
`revision` in `src/snapshot.cpp` when a field is added), the same settings, and
the phone's own memory exactly as it was. A thawed phone runs bit for bit like one
that was never interrupted.

**Running clock.** `clock` sets the clock of a running phone forward to the PC's:
Symbian's system time, its tick counter, the seconds counter and the power chip's
clock together. Backward is not possible while it runs.

**Forgetting.** `drop` ends the core with nothing written, so phone and card stay
as last saved. Game Mode uses it when a game is given up while it loads: pulling
a card at that moment can leave Nokia's sound server broken for every later game,
on the phone too, until it is switched off and on.

**The host's side** is `tools/game_phone.py` (the phone behind the list, and the
fingerprints by which it knows Nokia's own screens) and `tools/game_mode.py` (the
window). `tools/game_mode_smoke.py MCU PPM CARD.img [rw]` runs all of it without a
window. Those screens are known for the RH-29 with firmware 4.10.

## v0.42.3: Nokia's two resets

Phone, Reset the settings and Reset everything dial Nokia's own codes on the
phone's home screen. The phone then asks whether to go on and for its lock code,
which is 12345 unless it was changed.

| Code | What the phone does |
| --- | --- |
| `*#7780#` | Settings go back to their original values; contacts, messages, applications and saved games stay |
| `*#7370#` | Formats the phone's own memory: everything that was not on it when new is lost. Memory cards stay |

## v0.42.2: Bluetooth application

The phone's Bluetooth application opens instead of reporting a system error. It
switches on and off, changes visibility and searches. The virtual module is not
connected to the PC's Bluetooth, so a search always ends with nobody found.

## v0.42.1: Charging, live cards, level with the Android version

The desktop version now has everything the Android versions v0.36 to v0.42.1
brought, as far as it applies to a PC. The core is the same for both.

**Battery and charger.** Options, Battery, Same as this PC (default) gives the
phone the level of a laptop's battery and charges it while the laptop does, with
Nokia's own charging note and animation. A PC without a battery stands for a
full one. The other levels run down from there, and Charger connected charges
them. Earlier versions crashed or restarted the phone with a charger. Three
errors in ITERUM's hardware caused that: the second interrupt register of the
power chip was plain memory, its interrupt line fell while a request was still
open, and the battery's current sensor never reported (see CHANGELOG).

**Cards in a running QD.** Card, or Browse beside the card field, takes another
card while the phone runs; Remove the MMC takes it out. A read-only card is
simply pulled and the phone closes its game. A writable one is removed through
the phone's own menu, out of sight. The N-Gage (NEM-4) has its slot under the
battery, so ITERUM offers to restart it.

**Non-ECP games are ready at once.** The phone compares `nokia.dat` with the
card's ID. When ITERUM does not know the original ID of a dump, it now pairs the
card with an ID and a `nokia.dat` that belong together, instead of searching for
minutes. A dump without `nokia.dat` gets one the same way. Cards made from a .zip
or folder are changed without asking; for an image of your own ITERUM asks first
and keeps the original as `<image>.iterum-original-nokia.dat`. ECP games are
never changed. Card, Card ID, Calculate the original ID brings the search back.
An ID in a file's name is not looked at anywhere any more.

**Also.** Windows: folders and files may have names in any language. Fixed a CPU error (SPSR in user mode) that stopped some modified games
and a simulated battery that could switch the QD off. The home network is called
ITERUM. Smooth + N-Gage LCD is the default filter. Changelog under Help.

## v0.35: The real N-Gage QD

The QD used many of the N-Gage's values. It now has its own, read on a real QD by
the ngage-emu project:

- **Clock.** The peripheral bus and timers run at 34.67 MHz, not 26. Symbian's
  system tick is 64 Hz as on the phone; it was 48 Hz, so waits and animations took
  a third longer than they should.
- **Timing** of the peripheral bus, of reads from flash and of memory copies. Copies
  between SDRAM rows and from flash were also too slow on the N-Gage.
- **Flash.** Samsung's erase times (0.7 s a sector), partitions and sector
  protection. The first start of a new phone takes longer than before.
- **Identity.** Chip revision, display, current sensor, idle pins, memory
  controller and voltages. The firmware takes the QD's own path at start-up and
  calls the routines of the QD's chip.
- **Battery:** BL-6C, 1070 mAh.
- **Both phones:** the chip's own watchdog restarts a phone that hangs, and
  Bluetooth answers as the module's own firmware does.

Saved phones from earlier versions keep working. The RH-47 is taken to be as the
RH-29; nobody has measured one. See `validation/v0.35_QD_HARDWARE.md`.

## v0.34: Original N-Gage firmware and music

Tested with the firmware from twelve Nokia NEM-4 service packages: V03.03 (shop
demo), V03.47 (Americas), V04.03 (Europe, Africa, Asia; 81 language packs) and
V04.17 (shop demo).

- **Device recognition fixed.** N-Gage firmware was taken for a QD, whichever
  device was selected, and could not start. The device is now read from the flash
  addresses in the MCU file.
- **Nokia Genuine.** All 94 files are in the list of genuine files.
- **Music.** The N-Gage's Music player plays MP3 files when the audio chip runs
  Nokia's own firmware, the `E403A400H450.USB` kind of file that belongs to the
  MCU. Keep it in the same folder: it is found by itself (Options, Audio DSP
  firmware, Automatic).
- A folder or .zip with music becomes a card of at least 16 MB. The Music player
  calls an 8 MB card unavailable, a genuine Nokia-format one included.
- **V04.17 needs a 2x CPU.** At stock speed one of its apps misses a 10 second
  limit of Symbian's view server while the phone is still loading, and the phone
  restarts, several times over. The launcher offers to set 2x.

See `validation/v0.34_NEM-4_FIRMWARE.md`.

## v0.33: Speed and FPS display

The Performance group shows two live values, averaged over about 1.5 seconds. The
title of the separate screen window shows them as well.

- **Running at**: the phone's time against real time. 100% is the speed of the real
  phone, which ITERUM never exceeds. Less means that the PC cannot keep up.
- **Frame rate**: frames the phone draws for each real second, not how often the
  window is redrawn. A still picture shows 0. The window itself shows up to 30.

A higher CPU speed raises the frame rate only as long as the PC holds 100%.

Selecting the N-Gage QD (RH-47), by hand or with its firmware, shows a notice that
an IMEI set by hand must start with 01033900. Choosing a device goes to the firmware
last started on it.

New control command `stats`: `STATS BOARD_TICKS FRAMES PIXELS`. A new frame begins
when the phone writes a pixel that the current frame has written already.

## v0.32: N-Gage QD for the Americas (RH-47)

RH-47 is a third device, `rh47`, chosen automatically from the firmware's version
text. It is the RH-29 board with these differences:

- **Identity.** The firmware compares the type code in the IMEI with its own
  model and switches the phone off if it differs. The virtual RH-47 therefore has
  type code 01033900. An IMEI set by the user must begin with it.
- **Radio.** The phone searches GSM 850 and 1900. ITERUM's cell is on channel 128 (GSM
  850) for it, and on channel 0 (GSM 900) for the others.

Fingerprints of Nokia's RH-47 packages 18.0 to 26.0 are in the list of genuine
files: V03.10 POS, V04.00, V04.10 and V04.26 with their language packs. Native card
presets are those of RH-29. Timing is assumed to be the same and has not been
measured. The experimental cellular DSP program and packet data are untested on it.

## v0.31: Performance settings in the main window

CPU speed (stock 104 MHz to 8x, 832 MHz) and memory (16, 24 or 32 MB) can be
chosen on the main window as well as under Options. Speed changes at once, also
in a running game; memory at the next Start phone. A faster virtual CPU asks more
of the PC. Anything but Stock is not the original hardware.

## v0.30: Simpler main window, folders as cards

The left side of the window holds only what is needed to start: the device, its
firmware and the memory card, Start phone and the two power key buttons.
Messages are in the status bar. Everything else is in the menus; device profiles
are under Phone. The last used firmware is selected again at the next launch.

**Folder as a card.** Card, Open folder as a card (also under Browse next to the
card field) copies a folder onto a new virtual MMC, with the same checks as a
.zip: game folder found, smallest standard size, every file verified, ECP
warning. An unpacked game, its System folder, or any folder of files will do. The
folder is only read. The image is saved beside it and is a copy: what the phone
saves stays on the card, and later changes in the folder are noticed the next
time it is opened. `python3 tools/game_card.py FOLDER` does the same.

## v0.29: PC keyboard, key mapping and sound

**Keyboard.** The PC keyboard works the phone from the main window and the
separate screen. Keys are held as long as you hold them, several at once, and so
are the buttons in the window. Options, Keyboard, Key mapping changes any of
them, with two PC keys for each phone key. Defaults:

| Phone | PC |
| --- | --- |
| D-pad, OK | Arrows, Enter or Space |
| Left, Right Soft Key | F1 or Q, F2 or W |
| Menu, C, Edit | M or Home, Backspace, E |
| Call, End | F3, F4 or End |
| 0 to 9 | 0 to 9, also on the number pad; 5 is also X and 7 is also Z |
| * and # | - or *, = or # |

Typing in a text field of the launcher does not reach the phone. Changing
windows or pausing releases every key.

**Sound.** Options, Sound plays key tones, music and game sound, with four
volumes. Windows needs nothing else; Linux uses `pacat`, `pw-cat`, `aplay` or
`play`, whichever is installed. Sound needs the phone at full speed. If the PC
is too slow, it plays in pieces rather than at the wrong pitch.

The launcher now runs the phone in 1/30 s slices in step with the clock and
draws while the next slice runs. When it falls behind it draws less often.

**Windows.** `make windows` builds `iterum.exe`, a static x86-64 program. Install Python
3.10 or later from python.org and run `Iterum_Launcher.bat`.

New control command: `sound FILE` writes the samples since the last call
(48 kHz, 16-bit, mono, little-endian).

## v0.28: Memory card options and game .zip

**Game .zip.** Open a zipped game dump as the card (Card menu, or Browse next to
the MMC field). ITERUM finds the game's own folder in the archive, builds the
smallest standard card that holds it with 1 MiB to spare, and reads every file
back to verify it. The `.img` is saved beside the archive. If it already exists
it is compared with the archive first; altered files are listed and the card
can be created again. The archive is never changed. An MMC-ID in the archive's
name is not used. `python3 tools/game_card.py DUMP.zip` does the same.

**Card ID.** Automatic (default) takes it from the game's ECP data, or from
`nokia.dat` when there is none (see v0.42.1). Read ID from card searches for the
original, which can take minutes; it shows progress, can be cancelled, and is
remembered beside the image. An ID can
be entered by hand, in register order or the order used in dump names, and its
check byte is verified. Generic is for ordinary cards. The choice is kept per
card. Read ID from card shows the ID without starting the phone.

**Read-only.** ITERUM warns when an ECP-protected game is on a writable card,
and before such a game gets a generic or unconfirmed ID. **Protected games can
damage their own files on a writable card or with a wrong ID.** The phone takes
a read-only card for a Nokia game card and may refuse one without `nokia.dat`.

On a running QD, read-only and ID changes take the card out and put it back.
The firmware lists Remove mem. card for writable cards only, so a read-only
card is pulled out directly; this also makes live Browse work for them. On
NEM-4 the changes apply at the next start.

Also new under Options: timing model, temporary phone, audio DSP firmware.

| Variable or command | Effect |
| --- | --- |
| `ITERUM_CARD_AUTO_ID=0` | Do not inspect the card; use a generic ID (default 1) |
| `card set ITERUM_CARD_* VALUE` | Change mode or ID settings while the card is out for Browse |

## v0.27: Separate screen window

View, Screen in a separate window (F9) opens a second, larger phone screen
beside the built-in one. Set it from 1x to 8x in the menu or drag its edges;
the picture is always the largest whole multiple that fits. F11 or a double
click is full screen, Escape leaves it. Show built-in screen can be switched
off while the separate window is open, leaving the controls and keypad in the
main window. Closing the separate window brings the built-in screen back.
The LCD filter applies to both. Everything is remembered.

## v0.26: LCD filters in the launcher

View, LCD filter selects None, Smooth, N-Gage LCD (default) or Smooth +
N-Gage LCD, with adjustable pixel grid and LCD tone. Changes show at once,
also while the phone is paused. The grid needs screen size 2x or more.

The core renders the filtered picture with the new control command
`view MODE ZOOM GRID TONE FILE`. `shot` is unchanged, so Browse still sees the
unfiltered pixels it compares. Filtering never touches the guest's framebuffer.
Screenshots can be saved as displayed or as the original 176 x 208 pixels.
An older executable still runs, without filters: rebuild for Windows.

## v0.25: Launcher menu bar

The launcher has File, Phone, View, Options, Tools and Help menus. Everything on
the main window is unchanged. The emulator core is the same as v0.24.

| Setting (Options, View) | Takes effect |
| --- | --- |
| Built-in screen size 1x, 2x, 3x | at once |
| CPU speed 1x to 6x (`ITERUM_OC`) | at once |
| Battery level and charger (`ITERUM_BATTERY`) | at once |
| Memory 16, 24, 32 MB (`ITERUM_RAM`) | next Start phone |
| Network (`ITERUM_ROAMING`), IMEI (`ITERUM_IMEI`) | next Start phone |
| Experimental: Bluetooth firmware, cellular DSP program | next Start phone |

Settings and the six most recent firmware sets are kept in `launcher.json`.
Restore stock settings returns to the reference hardware configuration.
Shortcuts: Ctrl+O open MCU, F5 start or stop, Ctrl+R restart, F8 pause, F9
separate screen, F11 full screen, F12 save screenshot.

## v0.24: Any firmware version, with an origin check

Any MCU/PPM set that can be laid out in the phone's flash is accepted and
started. The CLI (`FIRMWARE:` line) and the launcher say what it is:

| Shown | Meaning |
| --- | --- |
| NOKIA GENUINE | Every file matches a known Nokia file byte for byte (SHA-256) and the ROM check passes |
| NOKIA PROTOTYPE | Known files rebuilt from a prototype phone's dump (D02.35) |
| NOKIA GENUINE FILES, NOT A MATCHING SET | Known files that do not belong together, or a PPM is missing or not wanted |
| CUSTOM OR UNKNOWN | At least one file is not in the list: modified, or a release not listed yet |

The ROM check is the MD5 table the phone's own bootstrap verifies. It can be
recomputed by anyone, so passing it is reported separately and never counts
as proof of origin. When it fails the image is started anyway, but the guest
bootstrap halts and the watchdog powers the phone off, as on hardware.

The list (`src/known_firmware.hpp`, fingerprints only) covers RH-29 from
D02.35 to V05.00, RH-47 and NEM-4. NEM-4 V03.30 (`nem433.*`), named in Nokia's
packages, has not been seen and would show as CUSTOM OR UNKNOWN.

* Combined images (V05.00 `.0C9`, V04.00/V04.10 `.0C2` and up, `.068`) hold
  their languages in the MCU file. Leave the PPM empty in the launcher or
  give `-` on the command line.
* The model follows the firmware itself if the wrong one is selected.
* `iterum --identify nem4|rh29 MCU PPM|-` prints the result without booting.
* The memory card key table is found by content in every version except
  D02.35, which has a different one; protected game cards are not identified
  automatically there.
* The point-of-sale builds (P03.06, P04.02) format C: at every boot. That is
  the firmware's normal behavior. P04.02 stops at the Nokia logo on its first
  start from blank flash; restart it once. The cause is not known.
* QD live Browse still recognizes only the English V04.10 screens.

See `validation/v0.24_FIRMWARE_COMPATIBILITY.md`.

## v0.23: Optional startup clock synchronization

Enable **Sync date and time with PC at startup** in the desktop launcher
(default: off). The preference is kept on the host; a changed setting takes
effect on the next Start phone or Restart phone. A new emulator process,
or an explicit Restart phone with synchronization selected, initializes the calendar and the RTC
with the PC's local date and time. It does not continuously override phone
clock changes while playing. No temporary service card or helper is needed.

The implementation recognizes the native ENOS PMM calendar record chain
and provisions only the two active native clock payloads in the private
per-handset NOR overlay. On a wholly blank first boot, it creates those
records alongside the existing native factory-format request. The hardware
time is initialized and its day counter re-anchored to zero. The original
firmware and C: are not patched; the firmware still owns the first-boot
date/time dialog, formatting and calendar behavior. On a newly flashed
phone the prompt may display a different initial time than the initialized
RTC; confirm or enter the desired date/time as on a real phone. The next
startup with sync enabled reapplies the PC time regardless of that value.
An unrecognized or
incomplete PMM layout is refused instead of guessed. Supported host dates
are 1970 through 2099; local time (including the host's current DST offset)
is used as a calendar value, not a persistent guest time-zone override.
The selected MMC, CID selection and alarms are unchanged.

When disabled, the battery-backed virtual RTC continues to retain the
phone's own date and time and advance by elapsed offline time, just as in
v0.20. Set `ITERUM_SYNC_PC_CLOCK=1` for direct CLI startup synchronization;
unset or set to `0` for ordinary handset behavior. No storage bridge is
required. The CLI control command `restart [sync|nosync]` optionally selects the
setting for an operator restart. The explicit developer-only `clocksync on|off` native-service
command is independent of the startup preference.

## v0.22: QD live MMC Browse

The QD can now use Browse for E: without restarting the handset:

1. Start the QD with a selected virtual MMC.
2. Click **Browse**. On the verified English RH-29 4.10 stock layout, the
   launcher briefly presses the native power key, selects the genuine
   **Remove mem. card** menu entry and waits until the original firmware
   displays **Memory card can be removed now**. It does not invent a dialog,
   dismiss errors, or force the filesystem to refresh.
3. Commit any guest MMC changes, emulate physical ejection and release the
   exclusive image lock. Browse opens the actual unmounted image in an E:
   pane. Paste, import, export, delete and rename as before. The emulated
   phone stays powered on; the handset is paused while Browse is open.
4. Close Browse. ITERUM takes the exclusive lock again, validates and reloads
   the edited image with the same initial CID/CSD selection policy, emulates
   reinsertion and resumes the existing CPU and firmware session. Symbian
   detects and remounts the card itself. There is no reboot and no helper
   utility is installed on either drive for this feature.

Automatic safe-menu recognition is deliberately limited to the tested
stock English layout. If the firmware reports a card-in-use error, the
safe-removal notice is not recognized, or a nonstandard screen is
displayed, the launcher refuses to eject rather than guessing. You may
manually navigate the QD power menu and retry Browse when the recognized
safe-removal notice is displayed. Unsupported languages/layouts can still
use the established powered-off Browse workflow. This feature edits the
same selected MMC image; swapping to a different image while running
is not yet exposed.

C: still uses the v0.21 powered-off maintenance workflow, and NEM-4
continues to require a powered-off session for Browse. No JIT or changes
to ordinary internal flash, RTC, or native card formatting were added.

The low-level control interface retains its existing raw `card eject` /
`card insert` commands. Host-powered Browse uses `card browse-eject` /
`card browse-insert` after the frontend verifies the safe-removal
notice. These are operator commands, not firmware hooks. Do not issue
`browse-eject` directly before the guest gives permission to remove.

See `validation/v0.22_QD_LIVE_BROWSE_VALIDATION.md` for test evidence
and qualification limits.

## v0.21: Host Browse and optional clock synchronization

**Browse** is a host-side file manager. No utility is installed on C:.
Select an existing MMC image or create a native pre-formatted 8, 16, 32,
64 or 128 MiB card. With the phone off, click Browse. The E: pane reads
and edits the actual FAT12/FAT16 image without booting the phone. Copy
files or folders in Windows Explorer and use Paste from PC (Ctrl+V), or
use the import file/folder pickers. Export, rename, delete and new folder
are supported. The editor preserves the existing filesystem geometry,
volume serial, unaffected file metadata and MMC CID sidecar. Each edit
uses a verified temporary image and is committed atomically. Existing files
are never silently overwritten. Read-only card selections prevent writes.
The core and editor use a shared exclusive card lock.

C: is the real native flash filesystem. The Browse window offers Connect C:
to request the optional native RFs service from a disposable, temporary
service card, while the selected regular MMC remains available in the
E: pane. This does not install an app, recognizer, driver or other file
on C:. It requires an initialized handset and currently attempts to
locate the helper in the standard stock menu grid; it refuses uncertain
selections. The automatic on-demand service was opened successfully on both tested
stock firmware layouts; customized menus or unfinished boot dialogs can
prevent connection. The actual native RFs operations were also tested
separately on both devices. If the automatic connection fails,
E: browsing remains available. The native guest service is not a
host reconstruction of the NOR filesystem.

The phone must be off for this version of Browse. Do not edit mounted
media in another application. A C: connection starts a separate native
maintenance session using the selected device profile and the disposable
card, so ordinary firmware startup can update its own native state.
Close Browse before running the normal handset session. No direct LFFS
sector editing is performed. Cross-volume moves copy before deleting
the source; they are not atomic across both volumes.

### Desktop launcher

- Linux: install Python 3.10+ with Tk, then run `./Iterum_Launcher.sh`.
  Build the core first with `make all`. It uses libcrypto
  (or build with `make MMC_OPENSSL=0`).
- Windows: install Python 3.10+ (its installer includes Tk) and run
  `Iterum_Launcher.bat`. `make windows` builds
  `build-win/iterum.exe`, which is used first if present.
- The existing command-line core and configuration remain available.

### Optional PC time/date synchronization

In v0.21, the native service used Symbian User::SetHomeTime and could
synchronize while connected. The v0.23 startup path supersedes the old
launcher behavior, requires no native helper, and re-anchors the RTC day
counter to address the earlier QD date offset. The historical native
service remains a developer-only option through `ITERUM_STORAGE_BRIDGE=1`,
`storage status` and the explicit `clocksync on|off` command.
The existing main CPU interpreter, automatic card identities and native
card presets are unchanged.

## v0.20: Persistent virtual handset

A normal `bringup` invocation now represents a persistent virtual phone.
On the first boot of a fresh service firmware, the existing blank-media
provisioning requests the handset's native factory initialization. The
original firmware formats C: and presents its own time/date setup. There
is no emulator-side filesystem formatter, startup-dialog suppression or
ROM modification. Subsequent launches load the NOR flash changes from the
same phone instead of starting with erased media.

* The default storage is `$XDG_STATE_HOME/iterum/devices` or
  `$HOME/.local/state/iterum/devices` on Linux, and
  `%LOCALAPPDATA%/ITERUM/devices` on Windows. A private application can
  set `ITERUM_STATE_DIR` to an absolute directory.
* Profiles are isolated by board, decoded MCU/PPM and Bluetooth content
  fingerprint, and profile name (`default` unless specified).
  Moving or renaming the same input firmware does not change the profile.
  A different firmware selects a new phone, not an in-place upgrade.
* A profile consists of `.iflash` (checked NOR delta) and `.iflash.clock`
  (battery-backed UEM RTC). Save both when backing up the phone.
  MMC image files and their CID sidecars remain independent.
* Normal restart, guest power-off, and a completed emulator run retain
  internal flash, including guest settings, contacts and applications.
  Factory reset and C: formatting remain the firmware's responsibility.
* The UEM hardware time-of-day and day counter continue during simulated
  running time and across resets, and advance by elapsed host time when
  the emulator is closed. The guest's chosen calendar date remains its
  own persistent firmware state. The host calendar is not copied into
  the guest. The RTC status and alarm registers are retained independently
  of the main battery.
* RTC hour/minute load strobe, second-boundary interrupt delivery,
  interrupt mask/status and day counter reset are modeled so the original driver can finish its own
  time-setting sequence. Minute/hour and alarm interrupt timing, the counter load strobe and
  precise latch latency are inferred from firmware behavior and still
  need physical-device verification.
* A profile path may have only one writer. An abandoned `.lock` directory
  or temporary file requires inspection before retrying; the emulator
  refuses to overwrite it. A corrupt or firmware-incompatible saved
  NOR state is an error, never an automatic format.
* `ITERUM_FRESH=1` is an explicit disposable research session, not a
  factory reset or the default. Existing explicit `ITERUM_FLASH_STATE`
  files remain usable. Old explicit paths are not automatically migrated.
  Older clock-state files are accepted without inventing offline time.

Both original firmware variants were exercised from blank internal storage
through native setup, contact creation and guest power-off, then restarted
without time/date prompt input. The cold/warm C: sector erase counts were
140/0 (NEM-4) and 142/0 (RH-29), with the selected date, running clock and
test contact preserved. A copied NEM-4 profile also advanced to the next
day in a controlled simulated off-time test. See
`validation/v0.20_PERSISTENCE_VALIDATION.md` for scope and screenshots.

The main battery and backup RTC remain separate. Virtual time advances
at the modeled board rate while the machine is running; elapsed time
between completed runs is applied on the next launch. Abrupt host
termination may lose writes since the last save; the flash and clock are
independently committed files, not an atomic machine snapshot.

## v0.19: Firmware-driven MMC formatting

This release starts the new version numbering, replacing the historical M
milestone names. It is based directly on M9.19. JIT development for the
main ARM920T is deferred; the default remains the interpreter.

The aim is to faithfully emulate an MMC device and let the genuine Nokia
firmware create and initialize its own filesystem, volume information,
folders and files. The emulator does not pre-create Nokia directories or
replace the Symbian Format command with an emulator-side formatter.

* `blank` now clones a verified, original Nokia firmware-formatted card
  for the selected board and capacity, including every sector of its
  filesystem and directory metadata. No host formatter is used for a
  native preset. `presets` lists the captured entries; missing native
  presets fail explicitly, with no fallback to the generic builder.
* `raw` creates an erased image with no partition or filesystem.
* `generic-blank` explicitly creates the legacy host FAT16 test fixture.
  Raw/native creation refuses to overwrite an existing image.
* The card models CMD35, CMD36 and CMD38 with CSD erase-group geometry,
  R1b busy time, status polling, and range/protection checks. Existing CSD
  and all identity selection algorithms are unchanged.
* The firmware writes actual MMC image sectors through the virtual controller
  and DMA, and changes persist when the emulator exits.

The new erase-group duration uses a nominal estimate derived from the
existing write-area delay; erase contents are modeled as FF and completion
is atomic. These details are not measured on a physical card yet.
Password lock, interrupted physical erase behavior and all other unmodeled
MMC commands remain outstanding.

### Native formatting procedure

Use a disposable, writable virtual card. Do not use your only game image.
For example, with your original firmware:

```sh
python3 tools/make_card.py raw 32 format-test.img
ITERUM_CARD=format-test.img ITERUM_CARD_MODE=rw ITERUM_TRACE_MMC=1 \
  build/iterum nem4 MCU PPM test.dec 900000000000 bringup
```

Use the stock phone's memory card application and choose Format memory card.
The guest may report an unformatted card or ask to initialize it first.
The automated capture helper `tools/native_format_smoke.py` boots the
supplied stock MCU/PPM pair and navigates the fresh English setup and
Memory card Format dialogue. For example:

```sh
python3 tools/native_format_smoke.py nem4 MCU PPM capture-32 --mib 32
```

Inspect the resulting screenshots and card before registering an additional
native preset with `tools/register_native_preset.py --help`. This helper
records the source firmware hashes and requires confirmation of an actual
format. It does not synthesize metadata.
Wait for the firmware to finish, leave the memory card application and let
the OS finish writing before quitting the emulator normally. The card image
and its persistent synthetic CID sidecar are kept together.

```sh
python3 tools/inspect_card.py format-test.img
python3 tools/inspect_card.py physical-phone-format.img format-test.img
```

The read-only inspector reports partition layout, boot sector, FAT12/FAT16
geometry, volume labels, FAT-copy consistency, raw directory attributes and
timestamps, file hashes and folder paths. It understands both a partitioned
FAT volume and a superfloppy. It never changes the input, and reports
unsupported or blank images rather than guessing their layout. FAT32 is
not yet supported by the identity/inspection workflow. To obtain external
evidence, format a **spare** physical MMC using the matching phone firmware
and use a card reader to save a raw image. Compare the two images using
the inspector; different serials and timestamps may be normal.

## Experimental hardware integration inherited from M9.19

All new experimental paths are disabled by default. The M9.13 measured timing,
both board profiles, virtual card creation, automatic MMC identity selection,
manual override, performance mode, SDRAM expansion, IMEI, display filters, DSP
paths, and ordinary test-network/roaming options remain available. CMD15 is
handled by the card controller regardless of the experimental switches.

| Environment setting | Experimental feature |
|---|---|
| `ITERUM_CACHE_DATA=1` | Real I/D cache line contents, dirty write-back, write-no-allocate, CP15 maintenance; requires measured timing |
| `ITERUM_CLOCK_DIVIDER=0/1` | Timers 0-4 and the peripheral bus follow guest clock-control bits 15-19 (default on the QD, 1 for the N-Gage too); timer 5 remains on the slow clock |
| `ITERUM_BATTERY="charge 50 load 100 charger on"` | Simulated battery capacity, voltage, charger current, charge switch and ADC readings; fixed load in mA or approximate `load auto` |
| `ITERUM_CBUS_TIMING=1` | CBUS transaction completion delay and ADC conversion ready bit |
| `ITERUM_FBUS=1` | Isolated service UART, host byte queues and interrupt timing |
| `ITERUM_BT_FIRMWARE=1` | Execute imported MCU image's Bluetooth companion payload rather than the functional peer |
| `ITERUM_BT_FIRMWARE=jit` | Native JIT for the Bluetooth companion processor; host-dependent |
| `ITERUM_GPRS=1` | Isolated packet-data peer using functional DSP traffic on the home network 00101, without roaming |

Live command examples (with the relevant feature enabled):

```text
battery charge 50 capacity 1020 load 100 speed 10 charger off
battery charger on
fbus send 55 55 1e
fbus read
packet read
packet send HEX_BYTE HEX_BYTE ...
```

`packet read` drains one queued outgoing IP packet; `packet send` supplies
one raw packet to an active PDP context. There is no host internet, host
Bluetooth bridge, or live physical FBUS connection. The packet-data option
cannot be combined with the actual cellular DSP or custom/roaming profile
yet. Existing profiles and both real DSP paths are unchanged with it off.
The Bluetooth application is taken only from owner-supplied firmware; its
boot block and EEPROM are synthetic. Both x86-64 and AArch64 JIT source
backends are included, but only the x86-64 companion JIT has been exercised.
The main ARM920T interpreter is still the default and only main CPU engine.

The optional cache's timing and contents are separate models; complete
write-buffer visibility, replacement/index/lockdown corner cases, and mapping
changes are still to be qualified. Guest DPLL frequency retuning, peripheral
memory waits at different physical clocks, the complete MMC command set
(password lock included), full physical-card comparison of stock Symbian Format,
Bluetooth startup/discovery with actual firmware, packet session establishment
in Symbian and full device boot regression remain to be validated. No new
firmware or game images are included. Refer to `validation/` for the new
synthetic tests and historical M9.13 owner-firmware runs, and `research/`
for the supplied physical-hardware evidence.

## Development philosophy

Hardware accuracy is the foundation of Project ITERUM. Rather than recreating
Symbian or replacing original system functionality, ITERUM provides the virtual
hardware environment required by the original firmware.

The project emphasizes:

- Genuine firmware execution from the reset vector.
- Independent hardware and peripheral modeling.
- ARM and Thumb instruction execution.
- CPU and memory-system timing informed by hardware measurements.
- Deterministic and reproducible emulation, including state digests.
- Original firmware-driven storage initialization.
- Preservation of device-specific hardware behavior.
- Explicit reporting of unsupported hardware operations.

## Current capabilities

| Component | Implementation |
|---|---|
| ARM920T CPU | ARM/Thumb execution and cycle timing |
| Memory management | MMU, CP15, TLB, cache timing and optional functional L1 cache contents |
| Symbian OS | Genuine firmware execution |
| NOR flash | Programming, erasure and persistent storage |
| MMC | Virtual card creation, controller, DMA and automatic CID selection |
| Display | Native 176 × 208 RGB444 framebuffer and LCD filters |
| Audio | Key tones, PCM, and MP3 through the real audio DSP (NEM-4) |
| Input | Device-specific keypad matrices |
| Cellular | Virtual test network and roaming; optionally the real cellular DSP program or experimental isolated packet-data peer |
| Bluetooth | HCI startup, optional original companion firmware CPU |
| Power management | UEM, watchdog, RTC, optional battery/charger, ADC and CBUS timing |
| Device identity | Custom IMEI with automatic Luhn check digit |
| Performance mode | Configurable virtual CPU overclock |
| Expanded memory | Optional SDRAM expansion |

## Operating modes

### Hardware Accurate Mode

The default operating mode maintains the original 104 MHz virtual CPU
frequency, standard memory configuration, and modeled hardware timing.
This is the reference configuration for hardware research, firmware
validation, and compatibility testing.

The default time base, `ITERUM_TIMING=measured`, charges what published
measurements of a real NEM-4 show: instruction cycles, load delays, a 16 KiB
instruction and 8 KiB data cache (2-way, 16-byte lines), the write buffer,
SDRAM rows, flash, the peripheral bus and the TLBs. Where a real
RH-29 differs, its own measurements are used (v0.35).

`ITERUM_TIMING=cycles` selects the ARM920T model of M9.5 to M9.12 described
next, unchanged.

The ARM920T timing model incorporates instruction-class cycle costs,
pipeline refill, early-termination multiply, memory-access latency, separate
instruction/data caches, sequential fetch and TLB page-walk costs.
Separate 16 KiB instruction and data cache models use 32-byte lines,
64 ways, eight sets and round-robin replacement. Cache tags model latency,
not independently stored cache data.

Prior hardware calibration compared the cold-boot Nokia logo on an actual
QD (approximately 4.6 s) with the emulated display (approximately 4.4 s).
The legacy flat time base produced it at approximately 3.2 s. The full
cycle and memory-system model brought the timing closer to the device;
remaining peripheral and memory constants are still subject to calibration.

ITERUM_TIMING=flat restores the legacy
one-tick-per-instruction base for regression comparisons.

### Performance Mode (M9.11)

Stock hardware timing is the default and the reference for accuracy work.
`ITERUM_OC=1` (or unset) selects the original 104 MHz CPU clock. Set an
integer from 2 through 64 to give the modeled CPU more cycles per nominal
104 MHz board tick. For example, x2 is 208 MHz, x3 is 312 MHz, x4 is 416 MHz
and x6 is 624 MHz in virtual CPU cycles. These are virtual targets, not
host execution-speed or FPS guarantees.

| Multiplier | Virtual CPU frequency |
|---|---:|
| 1× (stock) | 104 MHz |
| 2× | 208 MHz |
| 3× | 312 MHz |
| 4× | 416 MHz |
| 6× | 624 MHz |
| 8× | 832 MHz |
| 16× | 1,664 MHz |

```sh
# Boot with x3 OC, stock 16 MiB SDRAM
ITERUM_OC=3 build/iterum nem4 MCU PPM out.dec 900000000000 bringup
# Start at stock, enable OC after boot without resetting the guest
ITERUM_CONTROL=1 build/iterum nem4 MCU PPM out.dec 900000000000 bringup
# stdin:
#   oc 3
#   mark
#   run 1000000
#   mark
#   oc 1
```

The board remains on its stock-rate timeline: RTC, timers, LCD frame IRQ,
audio DSP and PCM, SIM, Bluetooth, MMC, DMA, key hold duration and watchdog
deadlines do not scale with OC. The CPU's existing cache and memory wait
costs remain expressed in CPU cycles; this experimental mode is not a
model of a physically modified board or of independent external-bus wait
states. It cannot guarantee faster host execution. Exact fractional phase
is carried across live multiplier changes. Changing back to x1 restores the
stock *rate*, not a rewind of guest state or elapsed board time.

`ITERUM_RAM=32` optionally maps 32 MiB of SDRAM (16..32 MiB allowed; 16 default).
The maximum ends before the ASIC aperture at 0x0C000000. The firmware is not
modified; expanded mapped RAM is not a guarantee of additional OS-usable RAM.
OC and RAM expansion are independent and both are non-stock options.

For repeatable game comparisons, use the same scene and board-time duration.
`mark` reports `retired` (CPU cycles, except with flat timing), `pixels`
(cumulative panel writes), `oc` and `board_ticks` (nominal 104 MHz time).
Estimate full-frame-equivalent FPS as
`delta_pixels / (176 * 208) * 104000000 / delta_board_ticks`. This is a proxy
for rendering throughput, not a count of distinct displayed frames. Avoid
using raw CPU cycles as elapsed real time when OC is enabled.

### Performance research

Initial overclock prototype testing produced the following developer-reported
Call of Duty results:

| Configuration | Measured FPS |
|---|---:|
| Stock | 9.2 |
| Overclock 3× | 21.4 |
| Overclock 6× | 21.3 |
| Return to stock | 9.2 |

The 3× configuration demonstrated a 132.6% increase in rendering throughput
during the tested scenario. These are prototype observations, not a new
benchmark of the integrated M9.11 implementation. Firmware and game inputs
are not included with this source package, so fresh gameplay testing is needed.


## Build and validate

Linux with a C99 compiler, a C++17 compiler, `make` and Python 3.
A tested Linux x86-64 native executable is included in
`bin/iterum-linux-x86_64` (requires libcrypto.so.3). The Makefile detects
optional OpenSSL/libcrypto development headers via pkg-config to accelerate
the independent MMC digest search. The emulator also builds without OpenSSL:
`make clean && make MMC_OPENSSL=0 all test`. The portable SHA-1 search is
slower but uses the same input domain and independent verification.
Rebuild with `make all` for another native environment.

### Native validation

| Test category | Passed |
|---|---:|
| CPU and hardware checks | 364 |
| ECP and MMC identity checks | 122 |
| Overclock and expanded SDRAM checks | 391 |
| IMEI checksum and encoding checks | 116 |
| DSP checks | 836 |
| Additional experimental integration and native-format tests | 285 |
| Card-tool checks | 30 |
| **Total** | **2144** |

The tests cover every integer OC multiplier, exact fractional phase during live changes, stock-rate timers, RTC persistence, device deadlines and the 32 MiB address boundary. The IMEI tests verify check-digit normalization, invalid input rejection and unchanged guest security-record encoding. These are host-side checks, not a substitute for a complete firmware and game run.

```sh
make all
make test
build/iterum nem4 MCU PPM build/nem4.dec
python3 tools/verify_rom.py nem4 build/nem4.dec
build/iterum rh29 MCU PPM build/rh29.dec   # PPM is - for a combined image
python3 tools/verify_rom.py rh29 build/rh29.dec
```

`MCU` and `PPM` are the two firmware images for the board, supplied by you; the
MCU is applied before the PPM. `make test` runs the original core, ECP/MMC identity and DSP regressions plus new hardware integration and companion tests. 2,144 checks passed (987 core, 122 identity, 836 DSP, 169 companion, 30 card tools). See the v0.19 validation log for exact results. `verify_rom.py`
independently recomputes the firmware's own embedded integrity table and prints
PASS per bank; the decoded output concatenates flash banks in board order and is
not one linear physical span. The empirical DSP transform coefficients are data
only; the sparse output-space polynomial and lookup around them are
independently authored.

To repeat the mount-only ECP integration checks after building:
```sh
python3 tools/ecp_mount_smoke.py --firmware-dir /path/to/firmware
```
The firmware directory must contain the four qualified input files:
`nem440.3c1`, `nem440.326`, `RH2941.0C1`, `RH2941.026`.
The test creates a temporary synthetic FAT card, verifies automatic and manual
selection on each board, and checks that the card image is unchanged.

To repeat ordinary-card and independent MMC tests with optional supplied retail
archives (not distributed with ITERUM):
```sh
python3 tools/mmc_mount_smoke.py --firmware-dir /path/to/firmware \
  --glimmerati-zip /path/to/retail-glimmerati.zip \
  --mhp-zip /path/to/retail-mhp.zip
```
See `validation/` for the checkpoint results. These optional mount tests require
separately supplied firmware; they execute zero guest instructions and are not
game-launch validation.

### Run the firmware

```
build/iterum nem4|rh29 MCU PPM [output.bin] [instruction-limit] [controller|bringup] [capture.ppm] [nearest|smooth|lcd|smooth-lcd] [zoom] [grid] [tone]
```

The limit counts board ticks (104 million a second) with measured timing, and instructions with cycles or flat. Use no final mode argument
for strict first-access discovery, `controller` for provisional controller
storage, or `bringup` for the full functional hardware model. Unknown physical
bus accesses stop rather than silently succeed; guest MMU faults enter the
guest's own exception vectors.

A deliberately disposable cold run to the time/date dialog:
```sh
ITERUM_FRESH=1 build/iterum rh29 MCU PPM build/rh29.dec 12500000000 bringup build/rh29.ppm lcd 3 60 40
```
First boot formats the C: drive twice at the firmware's own request (NEM-4 140,
RH-29 142 sector erases) and needs about 10 billion board ticks; a warm boot
needs about 4.

| Variable | Effect (bringup only) |
| --- | --- |
| ITERUM_STATE_DIR=/absolute/path | Optional private root for default persistent profiles |
| ITERUM_DEVICE_PROFILE=name | Independent handset name (1-64 letters, digits, underscores or hyphens) |
| ITERUM_FLASH_STATE=file | Explicit persistent NOR delta with file.clock, overriding default selection |
| ITERUM_FRESH=1 | Disposable fresh handset without persistent writes; incompatible with ITERUM_FLASH_STATE |
| ITERUM_RTC_MODE=elapsed or deterministic | elapsed (default) adds elapsed off-time; deterministic ignores off-time for reproducible testing |
| ITERUM_SYNC_PC_CLOCK=0/1 | Optional host-local date/time at startup (default 0) |
| ITERUM_TRACE_RTC | Trace RTC/UEM transactions and clock events |
| ITERUM_KEYS=tick:key[:ticks],... | Key script. Keys: up down left right select lsk rsk send end menu clear edit power 0-9 star hash |
| ITERUM_SHOT_EVERY=n | Raw framebuffer capture every n instructions |
| ITERUM_AUDIO=file.wav | Capture the run's audio (16-bit mono, 48 kHz); off by default, does not change machine state |
| ITERUM_NO_TLB | Walk the page tables on every access |
| ITERUM_OC=1..64 | Optional CPU multiplier at startup (default 1); board clocks unchanged |
| ITERUM_RAM=16..32 | Mapped SDRAM MiB (default 16), optional non-stock expansion |
| ITERUM_TIMING=measured, cycles or flat | measured (default): a real NEM-4's times. cycles: the ARM920T model of M9.12. flat: one tick an instruction |
| ITERUM_ADSP_FIRMWARE=file | NEM-4: the audio DSP's own flash image. Needed for MP3 |
| ITERUM_RADIO_DSP=1 | Run the cellular DSP's own program, part of the MCU image, instead of the functional peer |
| ITERUM_NO_IDLE_SKIP | Run every pass of the firmware's idle loop. The result is the same, only slower |
| ITERUM_MEM_LINEFILL=n | Cache line-fill cost in cycles on an I/D cache miss (default 16) |
| ITERUM_MEM_UNCACHED=n | Uncacheable main-memory access cost; sequential fetch streams, so only a new 32-byte burst pays it (default 3) |
| ITERUM_MEM_DEVICE=n | Slow CBUS/UEM/ASIC peripheral register access cost in cycles (default 8) |
| ITERUM_MEM_WALK=n | Per-descriptor cost of a TLB-miss page-table walk (default 4) |
| ITERUM_TRACE_FLASH, ITERUM_TRACE_PMM, ITERUM_TRACE_ABORT | Extra diagnostics |

Boolean switches test for presence; unset to disable. Numeric and mode settings
use their documented explicit values. A board tick is one nominal 104 MHz clock.
In stock cycle timing a CPU tick is a modeled ARM920T cycle: an instruction costs the cycles the core would
take (~1.6 for the pipeline alone) plus memory-system stalls, for ~2.2 cycles per
instruction over a boot; the `ITERUM_MEM_*` knobs calibrate those latencies.
Audio loudness follows the active profile  -  ENOS encodes the profile's volume
into the tone amplitude and the DevSound volume sub-block, which ITERUM honours,
so a silent profile is silent with no master-volume model.

Ending a run without the guest's own switch-off is like pulling the battery.
`make clean` deletes `build/`.

## Music (NEM-4)

The audio chip needs Nokia's own firmware (`E403A400H450.USB` or alike). The
launcher finds it beside the MCU file; the core takes ITERUM_ADSP_FIRMWARE. Put
MP3 files on a writable card of 16 MB or more and open Menu, Media, Music.
As on the phone, playback needs a headset or the loudspeaker: choose Options,
Activate loudsp. first. No headset is emulated.

## Windows

`make windows` on Linux with MinGW-w64 builds `build-win/iterum.exe`, a
console program without other files to install. Its options are the environment
variables above. The desktop launcher source is included. Linux x86-64
and Windows x86-64 executables are not in the source repository; see BUILDING.md.

## Virtual MMC creation and mounting

Choose a native preset with `make_card.py blank MiB OUT.img [nem4|rh29]`
(default board NEM-4). The available size/board combinations are listed by
`make_card.py presets`. A lossless compressed capture is expanded into a
fresh writable image of the exact capacity and SHA-256 verified. No
filesystem synthesis, label edits, directory generation or serial-number
rewrite occurs at preset creation. The pristine source capture stays unchanged.

The guest-produced images use the original EPOC filesystem, including the
firmware-created directories. Notably, the stock firmware chooses FAT12
with 4096-byte clusters on 8 MiB cards, not the FAT16 layout the historical
generic host builder used. Native presets retain the captured volume serial
and timestamps exactly; subsequent formatting on physical hardware may
naturally generate different serials and timestamps.

All five supported capacities were qualified independently on both boards:

| Virtual capacity | Native FAT | Native cluster | Nokia used space |
|---|---|---:|---:|
| 8 MiB | FAT12 | 4096 B | 36 kB |
| 16 MiB | FAT16 | 512 B | 5 kB |
| 32 MiB | FAT16 | 1024 B | 9 kB |
| 64 MiB | FAT16 | 2048 B | 18 kB |
| 128 MiB | FAT16 | 4096 B | 36 kB |

See the original guest screens and detailed qualification in
`validation/native-mmc/`. The 128 MiB cards completed formatting before
the guest screensaver hid the initial name dialogue; the genuine Memory
card name option on cold remount wrote the default label (11 bytes only).
All ten raw images are included as lossless captures.

The captured directory tree is:

```text
Images/
Others/
Sounds/
  Digital/
  Simple/
System/              (hidden)
  Apps/
  Data/
Videos/
```

The native virtual MMC controller accepts the resulting image. Read/write mounts
retain guest modifications when the emulator exits. Read-only mounts expose a
write-protected card. A native preset without game identity data receives a valid ordinary synthetic CID, and
writable ordinary cards retain their identity through a persistent sidecar.

```sh
# Create a ready-formatted 32 MiB virtual MMC.
python3 tools/make_card.py blank 32 virtual_mmc.img

# Mount it read/write.
ITERUM_CARD=virtual_mmc.img ITERUM_CARD_MODE=rw \
  build/iterum nem4 MCU PPM out.dec 900000000000 bringup

# Mount it read-only.
ITERUM_CARD=virtual_mmc.img ITERUM_CARD_MODE=ro \
  build/iterum nem4 MCU PPM out.dec 900000000000 bringup
```

The QD supports runtime card eject/insert through the live control commands.
NEM-4 does not permit hot-swap because its MMC slot is beneath the battery.

### MMC image tools and configuration

```sh
python3 tools/make_card.py build MYFOLDER card.img 64     # FAT16 image, 8 to 1024 MiB
python3 tools/make_card.py presets                     # available native captures
python3 tools/make_card.py blank 32 card.img nem4        # exact NEM-4 native format
python3 tools/make_card.py generic-blank 64 fixture.img  # explicit legacy host-generated test fixture
python3 tools/make_card.py raw 64 raw-card.img           # erased card for guest-driven format
python3 tools/inspect_card.py card.img                  # read-only filesystem inspection
ITERUM_CARD=card.img ITERUM_CARD_MODE=rw ... build/iterum ...
python3 tools/make_card.py list card.img
python3 tools/make_card.py extract card.img OUTFOLDER
```

`blank` copies a native formatted card at the selected capacity (refuses
existing image paths, stale identity sidecars, missing captures and corrupt
payloads). Mount it `rw` to write to it, `ro` to present it as a write-protected
card. The card image and persistent CID sidecar remain independent from the
pristine template. `generic-blank` intentionally exposes the old generic FAT16
builder for fixtures only; it is not the source of a native preset.
The CLI remains headless, so these are the selection commands for any
future frontend. The source image is copied once at card creation, not
again on each mount; subsequent guest changes are persistent.
With the original named stock firmware files in a separate directory,
run `python3 tools/native_preset_mount_test.py --firmware-dir FIRMWARE_DIR`
to verify every bundled capture is accepted in both mount modes,
without executing guest instructions.

| Variable | Effect (bringup only) |
| --- | --- |
| ITERUM_CARD=file | Insert a raw card image, an exact MMC capacity up to 2 GB |
| ITERUM_CARD_MODE=ro | Default. The phone sees a write-protected card; the image cannot change |
| ITERUM_CARD_MODE=rw | The phone can write. Changes are saved into the image when the run ends |
| ITERUM_CARD_CID=hex | Saved 16-byte manual CID read from your own card, CRC/end bit included |
| ITERUM_CARD_CID_ENABLED=0 or 1 | Manual MMC-ID override, default 0 (off). Only 1 plus a non-empty saved CID activates it |
| ITERUM_CARD_CSD=hex | Its 16-byte CSD. Capacity must match; its write protection is honoured |
| ITERUM_CARD_RECOVERY=0 or 1 | Automatic independent nokia.dat search; default 1. A verified cache can still be used with search off |
| ITERUM_CARD_RECOVERY_MIDS=07,16 | Hex manufacturer candidates, default 07,16. Explicit `all` permits every manufacturer and can be very slow |
| ITERUM_CARD_RECOVERY_THREADS=1-64 | Search worker limit; defaults to a detected CPU count capped at 16 |

At mount, ITERUM selects the CID before the guest sends any MMC command:

1. If the manual MMC-ID override is enabled and its saved value is non-empty,
   validate its CRC7/end bit and use all 16 bytes unchanged. An invalid enabled
   value stops startup; a disabled saved value is ignored. When readable
   `nokia.dat` exists, report whether it corroborates the manual CID.
2. Otherwise, inspect a supported FAT12/FAT16 card image for ECP files and
   the root `nokia.dat` independently. For an ECP game, calculate the eight-byte
   token and verify the manufacturer when the digest and firmware allow it.
   Unknown serial/date fields use the existing synthetic ECP template.
3. For a non-ECP card with `nokia.dat`, reuse a verified
   recovery cache or search the observed 00 0B product prefix, all four
   remaining product bytes, and the configured manufacturer candidates.
   Independently verify a full digest match with the portable hash.
   Only the manufacturer and six product bytes are verified by nokia.dat;
   OEM 0004, revision 01, serial and manufacturing date are template values,
   and CRC7 is recalculated. These are not asserted to be the original CID.
   If the configured domain is exhausted without a match, or search is off
   and no verified candidate/cache exists, request the original manual CID.
   The digest alone cannot reconstruct the entire physical register.
4. For an ordinary non-ECP card with no `nokia.dat`, generate a deterministic
   synthetic CID from a 64-bit full-image fingerprint, with valid CRC7 and
   a synthetic manufacturer/OEM marker. Identical content yields the same
   identity; fingerprints are not guaranteed collision-free. For writable
   ordinary cards, `<image>.iterum-cid` retains that identity across guest
   writes. Keep the sidecar with the card when moving it, or remove it when
   deliberately replacing the card. Read-only ordinary mounts never create a synthetic CID sidecar.
5. Completely blank zeroed/erased media can also receive an ordinary synthetic
   CID. If a nonblank card cannot be classified, including malformed or incomplete
   ECP data, request the original manual CID rather than inventing an identity.

The calculation is read-only and uses no title-specific token database, firmware
patches, game-file writes or driver overrides. The original card's CSD/read-only
behaviour is independent. Retail cards are read-only by default.

### Independent recovery and caching

The search uses the actual loaded firmware's qualified card-key table, not
a title or CID database. It is bounded by the observed retail product prefix
and manufacturer candidates, and reports progress about every five seconds.
First-time recovery time depends on the CPU, acceleration and search domain.
The default domain has 2^33 candidates; opting into all manufacturers is a
much larger search. Successful recoveries are written to
`<image>.iterum-recovered-cid`, including for a read-only card image, without
changing the image. Cached results are checked against the mounted nokia.dat
and current firmware before every reuse; corrupted/stale records are not
accepted. Malformed cache files are preserved, and an unwritable location
does not prevent mounting an otherwise verified identity. Keep the cache
beside its image for immediate subsequent mounts. Manual and ECP selection
remain preferred and do not need this search.

Scripts that supply a manual CID must also set ITERUM_CARD_CID_ENABLED=1.
The default remains automatic selection; QD eject/reinsert of the same loaded
image retains the selected CID.

## Games and live control

Retail gameplay with an original card image and its manual CID was confirmed
previously on both boards. The restored automatic calculation has fixture,
MMC response and mount-only validation; a real ECP game launch using automatic
CID is still required.
```sh
# Automatic calculation (default):
ITERUM_CARD=game.img ITERUM_TRACE_CARD=1 build/iterum ...
# Manual original-card CID override (replace ORIGINAL_CID with 32 hex digits):
ITERUM_CARD=game.img ITERUM_CARD_CID_ENABLED=1 ITERUM_CARD_CID=ORIGINAL_CID build/iterum ...
```
The existing offline `tools/synth_card_id.py` remains available as before for explicitly preparing a non-ECP folder. It is not called by automatic CID selection and modifies the folder only when invoked directly.

To play interactively, run in control mode and drive it from a script or another
program:
```sh
ITERUM_CONTROL=1 build/iterum rh29 MCU PPM out.dec 900000000000 bringup out.ppm lcd 3 60 40
# then on stdin, one command per line:
#   run TICKS | key NAME [TICKS] | hold NAME | release NAME
#   card eject | card insert      (QD only; the NEM-4 slot is under the battery)
#   oc MULTIPLIER (1..64) | shot FILE.ppm | mark | quit
# mark logs CPU cycles, pixels, OC factor and board ticks. Two marks estimate
# frame-equivalent throughput using delta_board_ticks/104 MHz, also under OC.
# tools/drive.py runs a command file; ITERUM_TRACE_CARD logs the card driver.
```

## Network and roaming

The default SIM is a built-in test identity, ITERUM 001 01. The home
identity can be configured with ITERUM_SIM="mcc mnc". The supplied firmware
was observed accepting test identities with MCC 001 and MNC 00..09; other
identities may be rejected by the guest firmware. By default the phone camps
on its home network. To make it roam, set a visited network:
```sh
ITERUM_ROAMING="226 01" ... build/iterum ...   # phone shows the roamed operator
```
The phone displays the operator name from the list in its own firmware, so the
name is always what a real N-Gage would show. `tools/networks.json` pairs common
codes with those firmware names for a picker; the phone stays the source of truth
at run time. There is no SIM-lock override. The firmware determines which SIM identities
it accepts. The virtual network is isolated; no real cellular service is used.

## Custom IMEI

M9.12 automatically calculates the IMEI's final Luhn check digit. Enter the
first 14 decimal identity digits; the resulting canonical IMEI contains
15 digits. If a complete 15-digit number is supplied, the last digit is
recalculated rather than trusted. Leading zeros are preserved, and common
space/hyphen separators are accepted. Malformed input is rejected.

The native helper is usable without firmware or an emulator session:

```sh
build/iterum --imei 49015420323751
# 490154203237518

# Set the custom virtual identity at startup.
ITERUM_IMEI=49015420323751 build/iterum nem4 MCU PPM out.dec 900000000000 bringup
```

A future graphical frontend can call `iterum::normalizeImei()` from
`src/imei.hpp` when the first 14 digits are entered, and show the calculated
15th digit as a read-only field. The CLI prints the canonical 15-digit IMEI
for the same purpose. This native package does not include a graphical
IMEI input field.

The guest's original security record remains encoded as A + the 14 identity
digits + F, using the original nibble ordering. The checksum is part of the
displayed IMEI, not an additional nibble in that record. The separate raw
`ITERUM_DEVICE_ID` override retains its existing behavior and takes precedence
when both options are supplied. The check digit verifies the number's
mathematical structure, not whether it was issued to a real device.

## Additional device and diagnostic configuration

| Variable | Purpose |
|---|---|
| ITERUM_IMEI=digits | Supply 14 identity digits or a full 15-digit IMEI; the final Luhn check digit is calculated automatically |
| ITERUM_DEVICE_ID=hex | Override the raw eight-byte device identity with 16 hex characters |
| ITERUM_SIM="001 01" | Configure the virtual SIM and home network identity |
| ITERUM_ROAMING="226 01" | Select a visited network |
| ITERUM_ADSP_FIRMWARE=file | Load an owner-supplied audio DSP firmware dump for NEM-4 |
| ITERUM_DUMP_PMM=file | Export the 64 KiB PMM catalogue region for research |
| ITERUM_TRACE_ADSP | Audio DSP diagnostic logging |
| ITERUM_TRACE_SIM | SIM APDU and file-selection logging |
| ITERUM_TRACE_RADIO | Virtual radio/DSP protocol trace |
| ITERUM_TRACE_CARD | Read-only MMC card-driver observation |
| ITERUM_TRACE_MMC | Low-level MMC command, response, state, busy and erase log |
| ITERUM_TRACE_FLASH | NOR flash operation trace |
| ITERUM_TRACE_PMM | PMM operation trace |
| ITERUM_TRACE_ABORT | Bounded guest user-mode instruction trace on abort |

## Core map

| Source | Role |
| --- | --- |
| firmware.cpp/.hpp, decode.cpp, transform_data.hpp | Image import, checks, banks, MCU/PPM overlay, tested decode |
| cpu.cpp/.hpp | ARM/Thumb, banked modes, CP15, translation, I/D cache + wait-state timing, IRQ/FIQ, aborts |
| board_bus.cpp | NOR, clocks, IRQ/timers, CBUS/UEM, GPIO, board I/O, DMA, MMC, LCD, SIM and Bluetooth wiring |
| provision.cpp | Guarded erased-media factory metadata; the guest owns storage initialisation |
| flash_state.cpp | Checked copy-on-write persistent NOR delta |
| mdi.cpp/.hpp | MCU/DSP mailbox peer |
| audio.cpp/.hpp, synth.c/.h | Tone + DevSound front end and the resampling synthesizer |
| audio_dsp.cpp/.hpp, dsp_cpu, dsp_chip, audio_dsp_core, dsp_log | NEM-4 audio DSP: the real DSP core when a flash image is given, a functional peer otherwise |
| bluetooth.cpp/.hpp | Functional LPRF companion transport / HCI startup |
| keypad.cpp/.hpp | Key matrix of both boards, NEM-4 rocker, key scripts |
| memory_card.cpp/.hpp | MMC host controller, card state machine, CID/CSD |
| ecp_identity.cpp/.hpp | Read-only FAT inspection and automatic ECP token calculation |
| mmc_identity.cpp/.hpp | Card digest verification, metadata, CRC and synthetic identity |
| mmc_recovery.cpp | Parallel bounded independent product-identity search |
| sim.cpp/.hpp, network.hpp | Virtual test SIM and consistent cell identity |
| display.cpp/.hpp, display_filters/ | Guest LCD commands, framebuffer, presentation filters |
| main.cpp | Headless runner, stop evidence, capture and state handling |
| tests/cpu_test.cpp | Native core checks |
| tests/ecp_test.cpp | ECP and MMC selection, CRC, recovery and response checks |
| tools/ecp_mount_smoke.py | Mount-only integration tests with supplied firmware |
| tools/phone_profile_smoke.py | Default persistent handset isolation, safe selection and legacy path checks |
| tools/mmc_mount_smoke.py | Ordinary-card persistence, digest recovery and cache checks |
| tools/verify_rom.py | Offline firmware integrity verification |

Board flash banks: NEM-4 8 MiB at 0x00000000, 0x02000000, 0x04000000; RH-29
16 MiB at 0x00000000 and 8 MiB at 0x02000000. Both C: regions are modelled at
second-bank offset 0x00400000-0x007FFFFF. The erased-media catalogues are
synthetic initial factory metadata generated at provision time, not taken from a
physical handset.

## LCD and cellular identity

176 × 208 RGB444 guest framebuffer with board-specific panel commands, packed
pixels and limited DMA. Display settings: nearest, smooth, lcd, smooth-lcd;
integer zoom 1-8; grid/tone 0-100 (default lcd, zoom 3, grid 60, tone 40). Host
output is RGB888 PPM; the filters leave raw guest pixels unchanged. Calibration
is visual rather than colorimetric, and the QD shares the profile pending its own
panel calibration. The LCD presentation filters are integrated under the single
root license.

Test network MCC 001, MNC 01, with a virtual test IMSI and SPN. Functional T=0
card/UART and card files, with virtual test-cell registration and operator
display through the firmware. There is no real cellular connection or full
GSM stack. Bluetooth HCI startup and a synthetic test address are functional,
with no RF simulation. Original Bluetooth companion firmware execution is available experimentally as described above.

## Accuracy and current limitations

- ARM/Thumb interpretation, exception handling and short-descriptor
  section/coarse/fine translation are functional; corners of the ISA, MMU faults
  and FCSE remain to be fully qualified. The default I/D cache model is timing-only.
  The opt-in functional cache holds actual contents and models maintenance; its
  write-buffer and cache timing synchronization need further qualification.
- NOR programming is immediate and sector-erase duration nominal; DQ polling,
  suspend/resume and ready status are functional. Sector addresses match what
  both guests erase; protection and fine timings still need validation. State
  files are persistent deltas, not full machine snapshots. Backup oscillator drift, battery lifetime and 256-day rollover handling remain unqualified. Factory reset menu qualification is still outstanding.
- Timer and interrupt routing, group-mask polarity, frame counter, UEM/CBUS
  ADC/RTC, power key and clocks include approximations. Instruction timing is
  modelled and validated against a real device (above); the remaining memory
  constants are principled estimates exposed as `ITERUM_MEM_*` knobs for finer
  calibration. Experimental battery/charging and CBUS/ADC timing are available;
  physical sleep and dynamic DPLL behavior remain unqualified.
- The MCU/DSP peer exchanges limited register/link-check traffic; unknown
  requests are unhandled. The actual cellular DSP can be selected when its program
  is available. The NEM-4
  audio DSP runs its real firmware when a flash image is supplied and otherwise
  falls back to a functional peer; MP3/AAC capture through it is the next audio
  stage.
- Memory-card command and programming times are nominal; data moves at the
  documented rate. Basic CSD-group erase is implemented; its timing and erased state are nominal. Password lock is not modeled. QD runtime hot-swap is implemented; GENIO levels and on-chip
  RAM/reset behavior need further qualification.
- This package is a headless, scriptable native core, not a graphical
  frontend or Android APK. Virtual test-cell requests are handled
  functionally; unknown requests remain explicit. Full hardware conformance
  still requires additional physical-device and software testing.
- Performance Mode uses CPU-cycle-based memory wait costs; separate physical
  external-bus timing is not yet calibrated. Expanded RAM availability to
  the guest OS is not guaranteed.

## Project status

Project ITERUM remains an active research and development initiative.
The cumulative CHANGELOG.md records the research, implementation stages,
technical discoveries, validation results, and known limitations in the numbered retrospective increments.

## Author

**RazvanG**

Independent retro-technology research, low-level emulation, and Nokia N-Gage
preservation.

[github.com/razvang-dev](https://github.com/razvang-dev)

## Acknowledgements

Special thanks to **Michael Fitzmayer** ([mupfdev](https://github.com/mupfdev))
for providing the original N-Gage audio DSP firmware dump. His contribution
made the DSP driver development, firmware execution and validation possible.
The audio DSP dump itself is not distributed with this package.

See LICENSE for the project license and existing notices.

## Third-party code

The DSP cores are ported from ngage-emu (MIT licence). See
THIRD-PARTY-NOTICES.md and keep it with the source and any build.
