# Project ITERUM: N-Gage Once More

**Version v0.51.1-internal for Windows and Linux**

**Developed by RazvanG** · [github.com/razvang-dev](https://github.com/razvang-dev)

> **Nokia firmware is required and is not included.** ITERUM cannot start without it, and it is not distributed with this emulator. You have to add your own firmware files.

## About

Project ITERUM is a low-level emulation system for the Nokia N-Gage, developed with one goal: proper, accurate emulation of the original games through faithful reproduction of the original hardware.

Rather than simulating the phone's software, ITERUM models the hardware beneath it and boots Nokia's genuine, unmodified firmware from reset. Both the N-Gage (Starship) and the N-Gage QD (Aquarius) are supported, each with its own memory layout, peripherals and behavior.

CPU and memory timing are based on genuine hardware measurements. The system also emulates the display, flash storage, memory cards, audio DSP, SIM, and a virtual cellular network. Retail games use the original firmware's MMC and filesystem stack. Both models support normal phone operation; Game Mode currently targets the QD. Hardware accuracy is an ongoing engineering goal rather than a claim of complete cycle-level verification.

## Quick start

1. Extract the complete folder for your operating system. Windows: double-click **ITERUM.exe**; the private Python/Tk runtime is included. Linux: install Python 3.9 or later and `python3-tk`, then open `Iterum_Launcher.sh`.
2. Keep the launcher, `bin`, `tools`, `guest`, `mmc-presets`, README and (on Windows) `runtime` together.
3. Under **Phone**, choose your MCU and PPM firmware files. Nokia's firmware is not included. The Windows package includes lowercase **rom** and **firmware** placeholder folders.
4. Press **Start phone** for the complete phone, or **Game Mode** to go straight to your games.

Firmware and ROM Browse dialogs start in the local `firmware/` and `rom/` folders and remember their last selected directories separately. Paths to files inside the ITERUM folder are stored relative to it (for example `firmware/nokia n-gage qd (rh-29) v4.10/rh2941.0c1`). Files deliberately selected outside the installation retain an external path.

## The complete phone

The normal window is the whole N-Gage: Nokia's start-up, home screen, menus, applications and settings, as on the real thing.

- **Three phones:** N-Gage (NEM-4), N-Gage QD (RH-29) and N-Gage QD for the Americas (RH-47), each with its own memory
- **Memory cards:** card images, game `.zip` files and folders, and new cards of 8 to 128 MB. On the QD you can change cards while it runs
- **Browse storage:** copy files between the PC and the phone or its card
- **Screen:** LCD filters, a separate window up to 8x, full screen, screenshots
- **Controls:** the keys on screen or your PC keyboard, with a key mapping of your own
- **Sound**, including the N-Gage's own audio processor for music and authentic acoustic output (default)
- **Performance:** CPU from stock 104 MHz to 8x, and 16, 24 or 32 MB of memory
- **Battery** that follows your laptop, or a level of your choice
- **Roaming** in 42 networks, IMEI, date and time from the PC
- **Device profiles:** as many separate phones as you like
- **Nokia's two resets**, `*#7780#` and `*#7370#`. The phone's lock code is 12345

## Game Mode

Game Mode turns ITERUM into a pure gaming machine. Pick a game and it starts: no start-up sequence, no home screen, no phone menus. Leave it, and you are back at your games.

It is an optional mode for the N-Gage QD (RH-29) with firmware 4.10. ITERUM always opens in its normal window; press **Game Mode**, or choose it in the **Phone** menu, to turn it on.

### Powered by FastBoot™

FastBoot™ was developed by RazvanG specifically for Project ITERUM. Instead of booting the phone, it restores a saved state of a complete N-Gage QD that is already up and running: processor, memory, flash, and the supported peripheral state, in a fraction of a second when a compatible snapshot is available. It then sets the running clock to your PC's time, inserts the game's MMC and hands you the screen at the game's first picture.

It is not a shortcut around the hardware. The same low-level emulation runs underneath. FastBoot validates snapshot compatibility, firmware and flash state; if the saved state cannot be reused, ITERUM boots the phone again. Some optional peripheral configurations are not eligible for snapshots.

### Good to know

- **The first time takes longer.** The phone has to start once, out of sight, about as long as a normal start. A phone that has never been used formats its memory first, which takes a few minutes of phone time. You can already choose a game meanwhile.
- **Import MMC** takes a `.zip` of a card's files or a card image, makes its own copy and starts it. After that it is in the list.
- **Leaving a game:** press **End** or **Exit game**. Progress since its last save is lost, so save in the game first. End also cancels a game that is still loading.
- **A fresh phone for the next game:** after you leave a game, the phone restarts out of sight. If you start another game before that is done, it starts right away on the phone as it was.
- **Menu and Power** do nothing in Game Mode, and the battery is always full.
- **It is the same phone.** Games saved in Game Mode are on the phone in the normal window, and the other way round.

## Your games

The second line of every game shows what is on its card:

`32 MB, non-ECP game, R/O`

| Part | Meaning |
|---|---|
| **32 MB** | Size of the virtual MMC |
| **ECP** or **non-ECP** | Whether the game has Nokia's extra copy protection |
| **R/O** or **R/W** | Whether the card is read-only or writable |

**Right-click a game**, or hold it, to rename it, make it read-only or writable, or delete it. The file you imported is never touched, and games saved on the phone stay.

### Read-only (R/O) and writable (R/W)

| | R/O: read-only | R/W: writable |
|---|---|---|
| **What it is** | A card nothing can write to, like a retail game from the factory | A card the phone and the game can change, like an ordinary MMC |
| **Use it for** | Retail games. Every imported game starts out this way; only a card without a game starts writable | Games that store files on their card: some games Nokia offered online, modified games, home-made applications |
| **Starting** | The phone usually opens the game by itself | ITERUM opens it through the phone's menu, out of sight, which takes a few seconds longer |
| **Leaving** | The card is simply taken out | ITERUM attempts the stock firmware's safe-removal sequence before ejecting |

- **ECP games should stay read-only.** On a writable card they can damage their own files, so ITERUM asks before it allows it.
- **Read-only does not stop you from saving.** Games normally save to the phone, not to the card.
- **In the normal window** the same choice is **Read-only** in the **Card** menu. It works on the image you selected itself, not on a copy.

## Automatic MMC identity and ECP compatibility

**Research and implementation: RazvanG, Project ITERUM / FeatureLab / SecurityLab.**

Enhanced Copy Protection (ECP) compatibility is a central preservation feature of ITERUM. Its hardware model supplies the MMC identity to the original firmware rather than patching a game's executable, globally intercepting driver controls, or substituting a high-level implementation of Symbian. The automatic identity pipeline runs before the virtual card is inserted, so the firmware sees a consistent card from its first enumeration. No title-based lookup or MMC-ID in a filename is required for ECP token recovery.

### Three different layers of card identity

The phrase "automatic CID calculation" describes the construction of a compatible MMC identification register. It does not mean all of the original card's manufacturing metadata can be recovered from the game's files.

| Representation | Size | Role |
|---|---:|---|
| Recovered ECP token | 8 bytes | Identity data associated with the exact ECP game/build |
| Raw MMC CID | 16 bytes | Physical card identification register presented to the emulated controller |
| Symbian MMC information | 20 bytes | Game-facing information returned by the original driver |

The recovered token alone cannot uniquely determine the manufacturer, card serial number, manufacturing date or any other physical fields outside the token. An authentic CID read from the user's own card remains the best reference for preservation. The native core supports a validated explicit CID override. The launcher offers it under **Card**, **Enter or read MMC ID**, and remembers it for each card image.

### Detection and recovery

The core's `ecp_identity.cpp` independently inspects a FAT12/16 MMC image, including a superfloppy or a supported single primary FAT volume in an MBR. This host-side, read-only inspection is independent of the emulated controller. It validates the FAT geometry, cluster bounds, directory chains and long-name checksums, and rejects cyclic chains and ambiguous ECP directories; a detected partial ECP set without a valid complete directory is reported as unsupported.

A supported ECP application directory contains a unique set of `nc.dat`, `cwivenc.dat`, `cis.dat` and `cwp.dat`, together with exactly one recognized E32 application image. `nc.dat` is a 16-byte block. The supported `cwivenc.dat` container identifies the Standard_Beta white-box decryption family; the implementation checks its header, algorithm name, required table lengths and both table checksums. The decrypted block is then checked for the expected relationship between its two eight-byte halves. Both supported affine index families are considered; only a unique candidate consistent with both halves and the expected token prefix is accepted. Unsupported, incomplete or ambiguous ECP data is reported separately from an ordinary non-ECP card.

The recovery implementation treats the decrypted data as two eight-byte halves, checks the modular difference between corresponding bytes and validates the recovered candidate against both halves. This validation is important because a valid container checksum alone does not establish that the plaintext belongs to a supported identity family. A malformed container, inconsistent halves, an unsupported family or an ambiguous result does not qualify as a recovered identity.

The result is an eight-byte ECP token, not a full physical CID. No game executable is modified by this recovery stage.

### From the token to emulated hardware

`MemoryCard::identify()` in `memory_card.cpp` is responsible for selecting the mounted card's identity. It constructs a raw 16-byte CID from the recovered token and a metadata template. The original card's exact out-of-token metadata is not implied by this template. Where a valid root `nokia.dat` digest and the qualified table in the decoded firmware are available, the core checks the manufacturer associated with the recovered product name. If it cannot establish a unique match, it reports that the manufacturer remains unresolved. The CID contains a valid CRC7 and mandatory end bit; the raw CID remains 16 bytes.

At the MMC boundary, the virtual card answers identification commands (CMD2 and CMD10) using the raw CID, and the emulated controller exposes the response as four ordered 32-bit words. The guest firmware, not ITERUM's launcher, is responsible for its own interpretation of this register and creation of the driver information structure.

The integration research identifies the decisive distinction: a correct host-side token or CID does not by itself prove that the original game sees the correct response. The game-facing 20-byte information buffer contains driver-level metadata in addition to the CID representation. The reviewed SecurityLab CFG18 reference demonstrates that the game-facing identity is obtained from an eight-byte region in reverse order, and that the response is not interchangeable with a 16-byte physical CID. The supplied technical review defines the expected relationship using zero-based indexing: the recovered eight-byte identity occupies the raw CID's bytes 1 through 8, while the corresponding bytes of the guest response are read from byte 14 back through byte 7. If the guest delivers the entire raw CID reversed within the first 16 bytes, those two representations agree. The remaining four response bytes are driver information, not an extension of the physical CID. This byte-order relationship must be checked against actual firmware execution, rather than assumed from host-side arithmetic.

For the register representation, the final byte encodes CRC7 over the preceding 15 bytes, followed by the mandatory one-bit end marker. The firmware receives the identification register through the controller's response path rather than receiving any host-created 20-byte substitute.

For reference, the integration review distinguishes the following research fixtures:

- The Glimmerati research fixture and the genuine Glimmerati physical card example use different identity data.
- ONE and both Civilization fixtures (pre-retail and retail) are separate build-specific regression cases.
- Test results must always be associated with the exact matching ECP file set, rather than the game title alone.

### Retail media fidelity

Identity and media behavior are separate aspects of compatibility. An authentic retail-style card needs to be read-only during emulation, not merely prevented from writing back to the host image on shutdown.

In the current controller model, an R/O MMC advertises ROM-style command classes in its CSD, sets write protection, and refuses write and erase commands with MMC error status. Writable MMCs retain their normal write/erase behavior and are persisted to the card image. On QD, ITERUM models the card's insertion/removal and slot power; on NEM-4, card changes require a restart because the slot is under the battery.

### Import and identity policy

The native core distinguishes between explicitly supplied original CID metadata, automatically recovered ECP identity, digest-verified non-ECP identity, and a generic synthetic identity for ordinary media. These are not equivalent sources of evidence. A provided original CID takes precedence when it is selected under **Card**, **Card ID**. Native automatic inspection rejects unreadable or incomplete identity-bearing media instead of silently describing it as ordinary.

The launcher adds a separate preparation phase in `game_card.py`, `card_ready.py` and `main.cpp`. Archives and folders are rebuilt into a FAT16 virtual card. The core then prepares and mounts the card, performing its own stricter inspection. Recognized digest identities can be reused from a verified recovery cache or from a short built-in list of identities that were found and verified before; preparation can normalize card metadata when original metadata is missing or unresolved, including preparing `nokia.dat` for some games.

- **In the normal window** ITERUM works on the image you selected. It asks before it writes a matching `nokia.dat` to an image of yours, and keeps the original `nokia.dat` beside it.
- **In Game Mode** ITERUM works on its own copy. The source archive or image you imported is never altered.

A prepared card should not be described as a byte-for-byte archival copy. Keep the original dump and original physical metadata separately for archival preservation.

#### Why a fast synthetic identity is used for non-ECP games

This is a deliberate performance decision. Recovering the original card identity from a non-ECP digest can involve a very large candidate search; it is not necessary for practical compatibility if a consistent virtual identity will suffice. ITERUM therefore retains already verified identities where available, but prefers a fast synthetic identity and corresponding card metadata when the original non-ECP identity is unknown, without claiming that the synthetic CID is a recovered physical card register.

In the normal window you can have the original searched for instead: **Card**, **Card ID**, **Calculate the original ID of non-ECP cards**. It can take minutes and does not find every card.

The automatic ECP path is distinct: it derives its identity from the recognized ECP dataset rather than using the non-ECP synthetic identity as a substitute. Neither approach changes the original application executable. Users who require archival fidelity should preserve the original dump and, when available, the original physical CID and CSD independently.

Ordinary media without a protected game identity can use a synthetic identity. The core can persist that identity in a sidecar for writable images so normal file changes do not need to change the card's identity. An MMC-ID embedded in a file name is not used.

### Technical validation and diagnostics

The native core includes optional MMC command logging and a read-only guest-driver observer in `cpu.cpp`. The native diagnostic flags are `ITERUM_TRACE_MMC` and `ITERUM_TRACE_CARD`; the latter uses a firmware instruction signature to recognize the driver's entry and return sequence. The command log is part of the debug log in the Tools menu, which can be turned on while the phone runs. The driver observer slows the phone down several times over and stays a native development diagnostic, set in the environment before the start. With driver tracing enabled before startup, the observer recognizes the supported original firmware's MMC information routine, records its control number and completion status, and inspects the returned 20-byte buffer for a successful `DoControl(6)` information request. It reports the observed token relationship to the currently mounted CID and the media type. It does not modify the guest's return data.

The original firmware signature is version-specific, and this observer is diagnostic rather than proof of a successful game boot. It must be validated again if the firmware, memory layout, or driver revision changes. The regular optimized execution path does not enable either trace by default.

An end-to-end ECP regression should compare an intact, user-owned card dump mounted with its documented authentic metadata against the same game data using automatic identity. Record the exact game build and input hashes, identity provenance, MMC enumeration responses, guest-driver completion and returned data, media type and write-protection behavior, and the resulting startup behavior. A host-side CID test alone is necessary but insufficient. In particular, a passing host-side checksum does not establish that the original game received the right guest-visible information.

The expected hardware path is: **card inspection → identity selection → raw CID/CSD → emulated MMC controller → original Symbian driver → original application**. The native core's separation of these stages makes it possible to locate discrepancies at the relevant abstraction boundary without replacing unrelated firmware behavior.

### Technical implementation map

Paths are those of the source archive.

| Component | Responsibility |
|---|---|
| `core/src/ecp_identity.cpp` | FAT inspection, supported ECP detection and validation, token recovery |
| `core/src/mmc_identity.cpp` | Identity checks, manufacturer verification, CID checksum and cache handling |
| `core/src/mmc_recovery.cpp` | Optional native digest identity search, off unless it is chosen |
| `core/src/memory_card.cpp` | Mounted identity, CID/CSD, command responses, media protection and transfers |
| `core/src/board_bus.cpp` | MMC slot power, hot-swap and bus/device integration |
| `core/src/cpu.cpp` | Optional observation of the original firmware's card-information routine |
| `core/tools/game_card.py`, `core/tools/make_card.py` | Import and FAT16 card-image construction |
| `core/tools/card_ready.py`, `core/tools/qd_swap.py` and `core/src/main.cpp` | Card preparation, insertion and removal |
| `core/tools/game_phone.py`, `core/tools/game_mode.py` | Game lifecycle in Game Mode |
| `core/tools/debug_log.py` | The optional debug log |

This description incorporates the supplied **N-Gage ECP MMC Token Recovery and Emulator Integration** technical review, based on RazvanG's FeatureLab / SecurityLab CFG18 research. The research is a technical reference for the expected interface behavior, not a claim that each v0.45 game/firmware combination has passed end-to-end tests.

## Authentic N-Gage speaker emulation

**New in v0.45:** Real hardware audio coloration is now the default. The same 512-tap NEM-4 acoustic filter is used for the original N-Gage and both QD variants. The clean digital signal remains available at any time.

- **Authentic N-Gage:** emulates the measured acoustic output path with its characteristic response and transient behavior.
- **Clean audio:** the pre-v0.45 unfiltered PCM output.

The model was estimated from a controlled NEM-4 video recording and the matching digital output of genuine V04.03 firmware running in ITERUM. Waveform alignment, clock drift correction and regularized time-domain impulse-response estimation produced a 512-coefficient causal FIR at 48 kHz. On 14 seconds of Jungle excluded from coefficient fitting, the relative one-third-octave spectral mismatch fell from 23.89 dB RMS to 0.58 dB RMS, with a waveform correlation of 0.977 after time alignment. Medieval, a different ringtone, also improved from 23.03 dB to 3.21 dB RMS without refitting. These are relative signal measurements, not a percentage of sound accuracy.

The filter is applied once to final host PCM. Original guest DSP behavior, firmware, the native core, MMC identities, and FastBoot snapshots remain unchanged. It is a linear model of the measured NEM-4 acoustic path, including possible microphone and recording effects; the absolute SPL, level-dependent distortion and independent QD speaker response have not been characterized. The NEM-4 profile is used on QD by design, not as proof of exact QD acoustic equivalence.

Change the profile in **Options > Sound**. Older settings without an audio-output preference default to Authentic N-Gage.

## Debug log

**Tools > Debug log** keeps a record for compatibility research. It is off unless you turn it on, and you can do that while the phone runs. Every line has its time:

- **Memory card:** every command the phone sends to its MMC, with the card's answer
- **Firmware:** which firmware runs, what it prints itself, and what the emulated hardware reports about it
- **Performance:** speed, FPS, how busy the phone's processor is, how much is read from the card, and in Game Mode how long each game took to appear, or why it did not

**Save the debug log** puts it into a file, **Clear the debug log** starts a new one. It holds the names of your cards and the settings, but not the phone's IMEI setting or the games' data. Beyond 16 MB the oldest lines go.

## Where things are kept

| Data | Windows | Linux |
| --- | --- | --- |
| Settings, and the games of Game Mode | `%LOCALAPPDATA%\ITERUM` | `~/.config/ITERUM` |
| The debug log, `debug.txt` | `%LOCALAPPDATA%\ITERUM` | `~/.config/ITERUM` |
| The phones' memory | `%LOCALAPPDATA%\ITERUM\devices` | `~/.local/state/iterum/devices` |

## Current limitations

- Game Mode is for the N-Gage QD (RH-29) with firmware 4.10 only.
- There is no real cellular or Bluetooth connection.
- Some games take longer to load than on a real N-Gage QD.
- Not every pre-release build starts. Automatic ECP identification supports the recognized file format and token families; unusual, incomplete or ambiguous datasets may require further research.
- Game Mode recognizes guest screens visually, so changed themes, languages, menu arrangements, or unexpected dialogs can affect launch and removal automation.
- Memory card images are held completely in the PC's memory.

Hardware details, developer settings, research and test results are in `core/TECHNICAL.md` and the research directories of the source repository.

## Credits

**RazvanG**: research, development and FastBoot™.

## Special thanks

Michael Fitzmayer for his NEM-4 research and DSP firmware.

## Third-party notices

ITERUM's DSP cores are ported from Michael Fitzmayer's project [ngage-emu](https://github.com/ngagesdk/ngage-emu), under the MIT licence, and its hardware measurements are the basis of ITERUM's timing. The licence notice is included in `THIRD-PARTY-NOTICES.md` in the source and Linux packages, and `THIRD-PARTY-NOTICES.txt` in the Windows package.

## Trademarks

Nokia and N-Gage are trademarks of Nokia Corporation. All games, their names and artwork belong to their respective owners. Project ITERUM is an independent project and is not affiliated with or endorsed by Nokia or any game publisher.

## Changelog

### v0.51.1-internal

- Android only: Exit in the list of games asks before it closes the app
- Android only: messages below the phone's screen have the same color as Performance and FPS
- Android only: the buttons have the same color in every prompt
- Windows and Linux are the same as in v0.51

### v0.51-internal

- Linux runs on the emulated N-Gage: the processor can wait for an interrupt, as other operating systems ask it to. Before, they stopped with "unsupported ARM instruction 0xee070f90"
- Bluetooth starts in Linux: the emulated module now also answers questions about its settings, with the answers of its original firmware
- Android only: a card with Linux starts from the list of games in Game Mode, on a phone of its own
- One version number for all platforms from now on. Changes to a single one are marked

### v0.50-internal

- About: a single clickable GitHub address, a separate Special thanks section matching Android, and platform-specific version and documentation. Removed redundant Help instructions.
- Browse starts in the local firmware or rom folder and remembers the last selected directory independently for each. Firmware and ROM paths inside the installation are portable relative paths.
- Desktop version 0.50. Android remains at its tested v0.47. No emulation-core changes.
- One organized project archive contains the platform builds, shared source and Android source.

### v0.48-internal

- Windows: native GUI launcher, private Python/Tk runtime and hidden emulator console processes. No command prompt or installed Python required.
- Consolidated the Help menu into a single About entry.
- Windows and Linux are packaged separately. The Windows package includes lowercase rom and firmware placeholder folders. The native emulation binaries and firmware handling are unchanged.

### v0.45-internal

- Authentic N-Gage speaker emulation is the default for N-Gage and N-Gage QD, based on a measured 512-tap NEM-4 acoustic FIR profile
- Clean audio remains selectable under Options > Sound. Emulated hardware and phone state are unchanged

### v0.44.2-internal

- Same as v0.44.1. Only the Android app has changed

### v0.44.1-internal

- The debug log has the date and a tag in every line

### v0.44-internal

- Debug log in Tools: an optional record of the memory card, the firmware and the performance, for compatibility research. Off unless you turn it on
- A card that is put in while the phone runs is part of the MMC trace too
- A simpler About window

### v0.43.6-internal

- Game Mode, powered by FastBoot™ technology: choose a game and it starts right away, without the phone's start-up, home screen or menus. An optional mode for the N-Gage QD, off until you turn it on
- Imported games stay in a list. Right-click one, or hold it, to rename it, make it read-only or writable, or delete it
- Every game shows whether its card is read-only (R/O) or writable (R/W). Games are read-only at first, as they were from the factory
- End closes a game that is still loading
- Every game in Game Mode gets a phone that has just been switched on
- Home-made applications and games that keep Nokia's title bar run in Game Mode too
- A phone or card that is still marked as in use after a crash can be unlocked

### v0.42.3-internal

- Both of Nokia's resets, \*#7780# and \*#7370#, are in the Phone menu

### v0.42.2-internal

- The phone's Bluetooth application opens, switches on and searches, instead of a system error

### v0.42.1-internal

- The battery can follow this PC, and the phone charges while the PC does, with its own charging animation
- Fixed power chip errors that crashed or restarted the phone when a charger was connected
- The battery's current sensor is emulated
- Fixed a simulated battery that could switch the N-Gage QD off
- Fixed a CPU error that stopped some modified games
- Memory cards can be changed while the N-Gage QD runs
- Non-ECP cards are ready at once, without the long ID calculation
- A game without nokia.dat gets a synthetic one
- The ID in a dump's file name is no longer used
- Card names keep their apostrophes
- Windows: files and folders can have names in any language
- Smooth + N-Gage LCD is the default filter
- Consistent key names
- The virtual network is now called ITERUM
- Changelog and new About text

### v0.35-internal

- The N-Gage QD with its own hardware values
- Original N-Gage firmware and music, and the N-Gage QD for the Americas
- PC keyboard, sound, LCD filters, separate screen window, overclocking
- Games from .zip files and folders
