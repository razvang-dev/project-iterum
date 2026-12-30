# Project ITERUM: N-Gage Once More

**Version v0.51.1-internal for Android**  
Version code: 5101 · Package name: net.razvang.iterum · Android 8.0 or later, 64-bit ARM

**Developed by RazvanG** · [github.com/razvang-dev](https://github.com/razvang-dev)

> **Nokia firmware is required and is not included.** ITERUM cannot start without it, and it is not distributed with this emulator. You have to add your own firmware files.

## About

Project ITERUM is a low-level emulation system for the Nokia N-Gage, developed with one goal: proper, accurate emulation of the original games through faithful reproduction of the original hardware.

Rather than simulating the phone's software, ITERUM models the hardware beneath it and boots Nokia's genuine, unmodified firmware from reset. Both the N-Gage (Starship) and the N-Gage QD (Aquarius) are supported, each with its own memory layout, peripherals and behavior.

CPU and memory timing are based on genuine hardware measurements. The system also emulates the display, flash storage, memory cards, audio DSP, SIM, and a virtual cellular network. Retail games use the original firmware's MMC and filesystem stack. Both models support normal phone operation; Game Mode currently targets the QD. Hardware accuracy is an ongoing engineering goal rather than a claim of complete cycle-level verification.

## Quick start

1. Bundle your own firmware files and compile the app, as described in `BUILDING.md`. No APK is provided. Yours contains the firmware, so keep it to yourself.
2. Install the app and open it. It starts in Game Mode, with an empty list of games.
3. Tap **Import MMC** and choose a game: a `.zip` of the card's files, or a card image (`.img`, `.bin` or `.mmc`).
4. The game starts by itself. From then on it is in the list, and one tap starts it.
5. Press **End** or the red **Exit** to leave the game and return to the list.

## Game Mode

Game Mode turns ITERUM into a pure gaming machine. Pick a game and it starts: no start-up sequence, no home screen, no phone menus. Leave it, and you are back at your games. It is on by default and works with the N-Gage QD.

### Powered by FastBoot™

FastBoot™ was developed by RazvanG specifically for Project ITERUM. Instead of booting the phone, it restores a saved state of a complete N-Gage QD that is already up and running: processor, memory, flash, and the supported peripheral state, in a fraction of a second when a compatible snapshot is available. It then sets the running clock to your device's time, inserts the game's MMC and hands you the screen at the game's first picture.

It is not a shortcut around the hardware. The same low-level emulation runs underneath. FastBoot validates snapshot compatibility, firmware and flash state; if the saved state cannot be reused, ITERUM boots the phone again. Some optional peripheral configurations are not eligible for snapshots.

### Good to know

- **Exiting ITERUM:** the Game Mode list remains above the emulator while the phone saves and shuts down. Exit shows Saving... until the app closes; the underlying phone interface is not shown.
- **Leaving a game:** progress since its last save is lost, so save in the game first. End also cancels a game that is still loading.
- **A fresh phone for the next game:** after you leave a game, the phone restarts out of sight. If you start another game before that is done, it starts right away on the phone as it was.
- **Date and time** always follow your device, so saved games carry the right date.
- **Menu and Power** do nothing in Game Mode. Nokia's own menus stay out of reach.
- **Some games take longer to appear.** They load behind "Starting..."; the launcher has a timeout if it cannot recognize a running application.

### One phone, two modes

Turn Game Mode off in Settings, and the same N-Gage QD starts up normally, with its own menus and all your saved games on it. You can use its Game manager there to copy saved games to an MMC. When you turn Game Mode back on, the phone starts once out of sight. After that, games start instantly again.

## Your games

Every game has a button of the same size. A name that is too long slides by. The second line shows what is on the card:

`32 MB, non-ECP game, R/O`

| Part | Meaning |
|---|---|
| **32 MB** | Size of the virtual MMC |
| **ECP** or **non-ECP** | Whether the game has Nokia's extra copy protection |
| **R/O** or **R/W** | Whether the card is read-only or writable |

**Hold a game** to open its card menu: **Rename**, **Make read-only** or **Make writable** (depending on the card), **Export**, and **Delete**, in that order. Deleting removes the card from the app. The file you imported stays, and so do games saved on the phone.

### Export a virtual MMC

Choose **Export** and select a destination in Android's file picker, for example Downloads. The suggested filename is the card's current name with the `.img` extension. The exported file is the complete raw MMC image stored by ITERUM, including filesystem metadata, empty sectors and changes committed by the phone. Both writable and read-only cards can be exported. It can be opened by MMC image tools or imported into ITERUM again.

Only the export of a card still being prepared or closed waits for its saved image to become available; exporting an unrelated card does not wait for that background cleanup. Transfer uses a background stream with a 64 KiB buffer. The source card is not changed, deleted or converted. A canceled picker leaves the card untouched. If a copy fails, ITERUM attempts to remove the incomplete newly created destination.

The image does not include the separate emulated phone C: storage, unsaved in-game progress, physical MMC CID/CSD registers, or ITERUM's identity-cache sidecar files. For preservation, retain any original physical CID/CSD dump separately. A new import follows the normal card identity and write-protection policy.

### Read-only (R/O) and writable (R/W)

| | R/O: read-only | R/W: writable |
|---|---|---|
| **What it is** | A card nothing can write to, like a retail game from the factory | A card the phone and the game can change, like an ordinary MMC |
| **Use it for** | Retail games. Every imported game starts out this way; only a card without a game starts writable | Games that store files on their card: some games Nokia offered online, modified games, home-made applications |
| **Starting** | The phone usually opens the game by itself | ITERUM opens it through the phone's menu, out of sight, which takes a few seconds longer |
| **Leaving** | The card is simply taken out | ITERUM attempts the stock firmware's safe-removal sequence before ejecting |

- **To change it:** hold the game and choose **Make writable** or **Make read-only**. It applies from the next start.
- **Changes are kept** in the app's own copy of the card. The file you imported is never touched. Some imported images are prepared by normalizing their card identity metadata before insertion. See the technical section below. To restore the original imported contents, delete the game and import it again.
- **ECP games should stay read-only.** On a writable card they can damage their own files, so the app asks before it allows it.
- **Read-only does not stop you from saving.** Games normally save to the phone, not to the card.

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

The recovered token alone cannot uniquely determine the manufacturer, card serial number, manufacturing date or any other physical fields outside the token. An authentic CID read from the user's own card remains the best reference for preservation. The native core supports a validated explicit CID override; the current Android UI does not expose this option.

### Detection and recovery

The core's `ecp_identity.cpp` independently inspects a FAT12/16 MMC image, including a superfloppy or a supported single primary FAT volume in an MBR. This host-side, read-only inspection is independent of the emulated controller. It validates the FAT geometry, cluster bounds, directory chains and long-name checksums, and rejects cyclic chains and ambiguous ECP directories; a detected partial ECP set without a valid complete directory is reported as unsupported.

A supported ECP application directory contains a unique set of `nc.dat`, `cwivenc.dat`, `cis.dat` and `cwp.dat`, together with exactly one recognized E32 application image. `nc.dat` is a 16-byte block. The supported `cwivenc.dat` container identifies the Standard_Beta white-box decryption family; the implementation checks its header, algorithm name, required table lengths and both table checksums. The decrypted block is then checked for the expected relationship between its two eight-byte halves. Both supported affine index families are considered; only a unique candidate consistent with both halves and the expected token prefix is accepted. Unsupported, incomplete or ambiguous ECP data is reported separately from an ordinary non-ECP card.

The recovery implementation treats the decrypted data as two eight-byte halves, checks the modular difference between corresponding bytes and validates the recovered candidate against both halves. This validation is important because a valid container checksum alone does not establish that the plaintext belongs to a supported identity family. A malformed container, inconsistent halves, an unsupported family or an ambiguous result does not qualify as a recovered identity.

The result is an eight-byte ECP token, not a full physical CID. No game executable is modified by this recovery stage.

### From the token to emulated hardware

`MemoryCard::identify()` in `memory_card.cpp` is responsible for selecting the mounted card's identity. It constructs a raw 16-byte CID from the recovered token and a metadata template. The original card's exact out-of-token metadata is not implied by this template. Where a valid root `nokia.dat` digest and the qualified table in the decoded firmware are available, the core checks the manufacturer associated with the recovered product name. If it cannot establish a unique match, it reports that the manufacturer remains unresolved. The CID contains a valid CRC7 and mandatory end bit; the raw CID remains 16 bytes.

At the MMC boundary, the virtual card answers identification commands (CMD2 and CMD10) using the raw CID, and the emulated controller exposes the response as four ordered 32-bit words. The guest firmware, not ITERUM's Java launcher, is responsible for its own interpretation of this register and creation of the driver information structure.

The integration research identifies the decisive distinction: a correct host-side token or CID does not by itself prove that the original game sees the correct response. The game-facing 20-byte information buffer contains driver-level metadata in addition to the CID representation. The reviewed SecurityLab CFG18 reference demonstrates that the game-facing identity is obtained from an eight-byte region in reverse order, and that the response is not interchangeable with a 16-byte physical CID. The supplied technical review defines the expected relationship using zero-based indexing: the recovered eight-byte identity occupies the raw CID's bytes 1 through 8, while the corresponding bytes of the guest response are read from byte 14 back through byte 7. If the guest delivers the entire raw CID reversed within the first 16 bytes, those two representations agree. The remaining four response bytes are driver information, not an extension of the physical CID. This byte-order relationship must be checked against actual firmware execution, rather than assumed from host-side arithmetic.

For the register representation, the final byte encodes CRC7 over the preceding 15 bytes, followed by the mandatory one-bit end marker. The firmware receives the identification register through the controller's response path rather than receiving any host-created 20-byte substitute.

For reference, the integration review distinguishes the following research fixtures:

- The Glimmerati research fixture and the genuine Glimmerati physical card example use different identity data.
- ONE and both Civilization fixtures (pre-retail and retail) are separate build-specific regression cases.
- Test results must always be associated with the exact matching ECP file set, rather than the game title alone.

### Retail media fidelity

Identity and media behavior are separate aspects of compatibility. An authentic retail-style card needs to be read-only during emulation, not merely prevented from writing back to the host image on shutdown.

In the current controller model, an R/O MMC advertises ROM-style command classes in its CSD, sets write protection, and refuses write and erase commands with MMC error status. Writable MMCs retain their normal write/erase behavior and are persisted to the app's working image. On QD, ITERUM models the card's insertion/removal and slot power; on NEM-4, card changes require a restart because the slot is under the battery.

### Android import and identity policy

The native core distinguishes between explicitly supplied original CID metadata, automatically recovered ECP identity, digest-verified non-ECP identity, and a generic synthetic identity for ordinary media. These are not equivalent sources of evidence. A provided original CID takes precedence when the native override is enabled. Native automatic inspection rejects unreadable or incomplete identity-bearing media instead of silently describing it as ordinary.

Android adds a separate preparation phase in `CardBuilder.java`, `Phone.java` and `main.cpp`. File archives are rebuilt into a FAT16 virtual card; raw images are copied into app-private storage. The import code classifies an image using FAT directory markers. The core then prepares and mounts the card, performing its own stricter inspection. The Android frontend disables the long native non-ECP identity search. Recognized digest identities can be reused from a verified recovery cache or from a short built-in list of identities that were found and verified before; preparation can normalize card metadata in the app's working copy when original metadata is missing or unresolved, including preparing `nokia.dat` for some imported games. This behavior does not alter the original source archive or raw image selected by the user, but the resulting working card should not be described as a byte-for-byte archival copy. Keep the original dump and original physical metadata separately for archival preservation.

#### Why Android uses a fast synthetic identity for non-ECP games

This is a deliberate performance decision, especially for mobile devices. Recovering the original card identity from a non-ECP digest can involve a very large candidate search; it is not necessary for practical compatibility if a consistent virtual identity will suffice. Such a search delays startup, consumes CPU time and increases battery use. Android therefore retains already verified identities where available, but prefers a fast synthetic identity and corresponding working-card metadata when the original non-ECP identity is unknown. This keeps the first launch and subsequent launches responsive without claiming that the synthetic CID is a recovered physical card register.

The automatic ECP path is distinct: it derives its identity from the recognized ECP dataset rather than using the non-ECP synthetic identity as a substitute. Neither approach changes the original application executable or the user's selected import file. This performance policy is intentional in v0.51.1-internal. Users who require archival fidelity should preserve the original dump and, when available, the original physical CID and CSD independently.

Ordinary media without a protected game identity can use a synthetic identity. The core can persist that identity in a sidecar for writable images so normal file changes do not need to change the card's identity. The current Android card library does not use an MMC-ID embedded in the imported filename.

### Technical validation and diagnostics

The native core includes optional MMC command logging and a read-only guest-driver observer in `cpu.cpp`. The native diagnostic flags are `ITERUM_TRACE_MMC` and `ITERUM_TRACE_CARD`; the latter uses a firmware instruction signature to recognize the driver's entry and return sequence. The command log is part of **Debugging** in Settings, which can be turned on while the phone runs. The driver observer slows the phone down several times over and stays a native development diagnostic, not a setting in the app. With driver tracing enabled before startup, the observer recognizes the supported original firmware's MMC information routine, records its control number and completion status, and inspects the returned 20-byte buffer for a successful `DoControl(6)` information request. It reports the observed token relationship to the currently mounted CID and the media type. It does not modify the guest's return data.

The original firmware signature is version-specific, and this observer is diagnostic rather than proof of a successful game boot. It must be validated again if the firmware, memory layout, or driver revision changes. The regular optimized Android execution path does not enable either trace by default.

An end-to-end ECP regression should compare an intact, user-owned card dump mounted with its documented authentic metadata against the same game data using automatic identity. Record the exact game build and input hashes, identity provenance, MMC enumeration responses, guest-driver completion and returned data, media type and write-protection behavior, and the resulting startup behavior. A host-side CID test alone is necessary but insufficient. In particular, a passing host-side checksum does not establish that the original game received the right guest-visible information.

The expected hardware path is: **card inspection → identity selection → raw CID/CSD → emulated MMC controller → original Symbian driver → original application**. The native core's separation of these stages makes it possible to locate discrepancies at the relevant abstraction boundary without replacing unrelated firmware behavior.

### Technical implementation map

Paths are those of the source archive.

| Component | Responsibility |
|---|---|
| `core/src/ecp_identity.cpp` | FAT inspection, supported ECP detection and validation, token recovery |
| `core/src/mmc_identity.cpp` | Identity checks, manufacturer verification, CID checksum and cache handling |
| `core/src/mmc_recovery.cpp` | Optional native digest identity search; long searches disabled by the Android frontend |
| `core/src/memory_card.cpp` | Mounted identity, CID/CSD, command responses, media protection and transfers |
| `core/src/board_bus.cpp` | MMC slot power, hot-swap and bus/device integration |
| `core/src/cpu.cpp` | Optional observation of the original firmware's card-information routine |
| `android/app/src/org/iterum/ngage/CardBuilder.java` | Android import and FAT16 card-image construction |
| `android/app/src/org/iterum/ngage/Facts.java` | Remembers what is on each saved card, and reads a card again only when it has changed |
| `android/app/src/org/iterum/ngage/DebugLog.java`, `android/debuglog.hpp` | The optional debug log |
| `android/app/src/org/iterum/ngage/Phone.java` and `core/src/main.cpp` | Background card preparation, insertion/removal and game lifecycle |

This description incorporates the supplied **N-Gage ECP MMC Token Recovery and Emulator Integration** technical review, based on RazvanG's FeatureLab / SecurityLab CFG18 research. The research is a technical reference for the expected interface behavior, not a claim that each v0.51.1-internal game/firmware combination has passed end-to-end tests.

## Linux for the N-Gage

[nglinux](https://github.com/ngagesdk/ngage-emu/tree/main/device/nglinux) by Michael Fitzmayer is Linux with a phone interface of its own: calls, messages, contacts, notes, files, a terminal and more. It is not part of this app; get the current `nglinux.zip` from its [releases](https://github.com/ngagesdk/ngage-emu/releases/tag/continuous-integration) and leave it zipped.

1. In Game Mode, choose **Import MMC** and pick `nglinux.zip`.
2. It starts right away and stays in the list of games, marked **Linux**. Linux starts only when you choose this card.
3. **Exit** switches Linux off, takes its card out and brings your N-Gage QD back, ready for the next game.

- Linux gets a phone of its own, apart from yours: your saved games, contacts and settings are out of its reach.
- It runs on the first N-Gage (NEM-4), where it has telephone, messages and sound. To try it on the N-Gage QD (RH-29), hold the card and choose **Start on the N-Gage QD**. There it has none of these.
- All of the phone's keys work in Linux, also Power, Menu and End. Leave it with **Exit** below the keypad.
- The first start takes some 20 seconds of the phone's time. The next one is then prepared behind the list and is much shorter.
- What Linux saves is on its card. For a newer version, import the new zip; delete the old card if you no longer need it.

## Outside Game Mode

With Game Mode off, you have the whole phone:

- Nokia's own menus and applications
- Swapping cards while the N-Gage QD is on. The first N-Gage has its card under the battery, so a change restarts it
- New empty 32 MB cards, writable
- Nokia's two resets, `*#7780#` for the settings and `*#7370#` for everything. The phone's lock code is 12345
- Roaming in 42 networks, and a clock that follows your device or keeps its own time

## Settings

### Game Mode

The v0.45.1 Settings page uses six sections. Each hardware function shows its current selection or an independent switch and a brief description.

| Setting | What it does |
|---|---|
| **Game Mode** | Switch between direct game launching and full phone operation |
| **Hardware** | Display, sound, keypad vibration, CPU clock speed and RAM capacity |
| **Reset** | Replace internal phone storage. Internal saves, settings and applications are lost; imported MMC games stay |
| **Debugging** | Diagnostic logging (off by default), live log, Copy log and Clear log |
| **Changelog** | Version history and improvements |
| **About** | Project information and credits |

### Hardware in Game Mode

| Setting | What it does |
|---|---|
| **Display > Screen rendering** | Sharp pixels (nearest-neighbor), Smooth scaling (bilinear), N-Gage LCD color tones and pixel grid with sharp scaling, or Smooth + N-Gage LCD |
| **Display > Orientation** | Follow the device, portrait or landscape |
| **Sound > Sound playback** | Independent on/off switch for emulated audio |
| **Sound > Audio output** | Authentic N-Gage (default) or Clean audio |
| **Keypad vibration** | Independent on/off switch for haptic feedback on keypad presses |
| **CPU clock speed** | Stock 104 MHz, or 2x, 3x, 4x and 6x. Changes apply to the running emulator; overclocking can affect game timing and increase host CPU demand |
| **RAM capacity** | Stock 16 MB, 24 MB or 32 MB. Changing capacity restarts the phone and discards unsaved progress |

Existing selections are preserved when updating. Authentic N-Gage remains the default audio profile for users without a saved profile preference.

### Full phone mode

The full phone menu retains its existing structure, including Device, MMC, Display, Sound and vibration, Audio output, Hardware, Network and time, and Restart and reset. The shared display and processor/memory controls have the same improved names and descriptions, and Debug log is now called Debugging. Device selection and the battery control are available with Game Mode off.

Performance and FPS are shown below the picture. 100% is the speed of the real phone.

### Authentic N-Gage speaker emulation

**New in v0.45:** Real hardware audio coloration is now the default. The same 512-tap NEM-4 acoustic filter is used for the original N-Gage and both QD variants. The clean digital signal remains available at any time.

- **Authentic N-Gage:** emulates the measured acoustic output path with its characteristic response and transient behavior.
- **Clean audio:** the pre-v0.45 unfiltered PCM output.

The model was estimated from a controlled NEM-4 video recording and the matching digital output of genuine V04.03 firmware running in ITERUM. Waveform alignment, clock drift correction and regularized time-domain impulse-response estimation produced a 512-coefficient causal FIR at 48 kHz. On 14 seconds of Jungle excluded from coefficient fitting, the relative one-third-octave spectral mismatch fell from 23.89 dB RMS to 0.58 dB RMS, with a waveform correlation of 0.977 after time alignment. Medieval, a different ringtone, also improved from 23.03 dB to 3.21 dB RMS without refitting. These are relative signal measurements, not a percentage of sound accuracy.

The filter is applied once to final host PCM. Original guest DSP behavior, firmware, the native core, MMC identities, and FastBoot snapshots remain unchanged. It is a linear model of the measured NEM-4 acoustic path, including possible microphone and recording effects; the absolute SPL, level-dependent distortion and independent QD speaker response have not been characterized. The NEM-4 profile is used on QD by design, not as proof of exact QD acoustic equivalence.

Change the profile in **Settings > Hardware > Sound > Audio output** in Game Mode, or **Settings > Audio output** in full phone mode. The preference is retained, and older installations with no audio-output preference default to Authentic N-Gage.

### Debugging

With **Diagnostic logging** on, ITERUM keeps a record with the time of every line:

- **Memory card:** every command the phone sends to its MMC, with the card's answer, plus the type and size of the card
- **Firmware:** which firmware runs, what it prints itself, and what the emulated hardware reports about it
- **Performance:** speed, FPS, how busy the phone's processor is, how much is read from the card, and how long this device needs for its work. Also how long each game took to appear, or why it did not

The page shows the log as it grows. You can turn **Diagnostic logging** on or off while the phone runs. **Copy log** puts it on the clipboard, or into a file if it is too long for that. **Clear log** empties it. It holds the names of your games, the settings and the model of your device, but none of the games' data. Beyond 16 MB the oldest lines go.

## Current limitations

- Game Mode is for the N-Gage QD only.
- There is no real cellular or Bluetooth connection.
- Some games take longer to load than on a real N-Gage QD.
- Not every pre-release build starts. Automatic ECP identification supports the recognized file format and token families; unusual, incomplete or ambiguous datasets may require further research.
- The Android launcher recognizes guest screens visually, so changed themes, languages, menu arrangements, or unexpected dialogs can affect launch and removal automation.
- Large MMC images require substantial host memory; imported media is not streamed directly from the selected file.

## Credits

**RazvanG**: research, development and FastBoot™ · [github.com/razvang-dev](https://github.com/razvang-dev)

**Michael Fitzmayer** ([mupfdev](https://github.com/mupfdev)): special thanks for his NEM-4 research and DSP firmware. ITERUM's DSP cores are ported from his project **ngage-emu**, and its hardware measurements are the basis of ITERUM's timing.

### Third-party code

The DSP cores and related parts are ported from [ngage-emu](https://github.com/ngagesdk/ngage-emu), under the MIT licence:

> Copyright 2026 Michael Fitzmayer
>
> Permission is hereby granted, free of charge, to any person obtaining a
> copy of this software and associated documentation files (the
> "Software"), to deal in the Software without restriction, including
> without limitation the rights to use, copy, modify, merge, publish,
> distribute, sublicense, and/or sell copies of the Software, and to
> permit persons to whom the Software is furnished to do so, subject to
> the following conditions:
>
> The above copyright notice and this permission notice shall be included
> in all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
> OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
> MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
> NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
> LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
> OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
> WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

### Trademarks

Nokia and N-Gage are trademarks of Nokia Corporation. All games, their names and artwork belong to their respective owners. Project ITERUM is an independent project and is not affiliated with or endorsed by Nokia or any game publisher.

## Changelog

### v0.51.1-internal

- Android only: Exit in the list of games asks before it closes the app
- Android only: messages below the phone's screen, such as the name of a game that is starting, have the same color as Performance and FPS
- Android only: Cancel, Exit and all other buttons have the same color in every prompt

### v0.51-internal

- Android only: Linux for the N-Gage works in Game Mode. Import nglinux.zip, and it starts from the list of games on a phone of its own, a first N-Gage or, if you choose so by holding it, an N-Gage QD. Exit takes its card out and brings your phone back
- Linux runs on the emulated N-Gage: the processor can wait for an interrupt, as other operating systems ask it to. Before, they stopped with "unsupported ARM instruction 0xee070f90"
- Bluetooth starts in Linux: the emulated module now also answers questions about its settings, with the answers of its original firmware

### v0.47-internal

- Fixed an interface flash on Exit: Game Mode stays visible while the phone saves and closes, without revealing the emulator display or keypad

### v0.46-internal

- Game Mode: hold a game and choose Export to save its complete virtual MMC image as an .img file
- Export includes bytes already saved to the card, waits for pending card writes, and leaves the imported card unchanged

### v0.45.1-internal

- Game Mode Settings reorganized into Game Mode, Hardware, Reset, Debugging, Changelog and About
- Hardware groups display, sound, keypad vibration, CPU clock speed and RAM capacity, with more precise names and descriptions
- Radio Time-style switches for Game Mode, sound playback, keypad vibration and diagnostic logging. Authentic N-Gage remains the default audio output

### v0.45-internal

- Authentic N-Gage speaker emulation is the default for N-Gage and N-Gage QD. A 512-tap acoustic FIR model was derived from physical hardware and validated against Jungle
- Clean audio remains selectable in Audio output. The original guest audio DSP, audio timing and game state are unchanged

### v0.44.2-internal

- About: special thanks have their own section

### v0.44.1-internal

- Fixed: opening ITERUM stopped the music of other apps, also in the car. Music now plays on, with the game's sound beside it. The game is still silent during calls
- The debug log can be read in the app, copied and cleared

### v0.44-internal

- Debug log in Settings: an optional record of the memory card, the firmware and the performance, for compatibility research. Off unless you turn it on
- The list of games opens faster: what is on each card is remembered, and read again only when the card has changed
- Fixed: the phone's previous picture could stay on the screen for a moment after a game had ended
- More about ITERUM, its limits and credits in About

### v0.43.6-internal

- Fixed: home-made applications and games that keep Nokia's title bar did not start in Game Mode
- A game that shows such a screen halfway is no longer closed

### v0.43.5-internal

- Imported games are read-only, as they were from the factory. Hold one to make it writable
- A long name that has slid to its end starts over
- End closes a game that is still loading
- Every game gets a phone that has just been switched on: nothing is left of the one before it
- Fixed: "App. closed SoundServer" after a game had been left while it was loading
- Fixed: writable games that take long to load were given up too early

### v0.43.4-internal

- Game Mode: Import MMC, Settings and Exit stay below the list of games, which scrolls
- Hold a game to rename it, to make it read-only or writable, or to delete it
- Every game shows whether its card is read-only (R/O) or writable (R/W)
- In Game Mode, non-ECP games are writable from the start; ECP games stay read-only
- Every game has a button of the same size; a long name slides by

### v0.43.3-internal

- Fixed a game that needed long for its very first start being given up in Game Mode
- Game Mode: matching buttons on every page, and Reset instead of New QD

### v0.43.2-internal

- One phone in both modes: games saved in Game Mode are on the phone when it is turned off
- The app now opens in Game Mode, with an N-Gage QD that is already on: even the very first start is instant
- A game that ends goes straight back to the list; the phone's home screen no longer shows
- Fixed the list of games staying in front of a game that had just been added
- No battery and charging notes in Game Mode

### v0.43-internal

- Game Mode, powered by FastBoot™ technology: choose a game and it starts right away, without the phone's start-up, home screen or menus. For the N-Gage QD
- In Game Mode the date and time are always those of this device, for saved games
- Device and MMC are the new names of two settings

### v0.42.3-internal

- The phone goes on when Android discards this app's window, for instance while a game is being chosen; it used to restart
- Both of Nokia's resets, \*#7780# and \*#7370#, are in Settings

### v0.42.2-internal

- The phone's Bluetooth application opens, switches on and searches, instead of a system error

### v0.42.1-internal

- Fixed restarts of the first N-Gage when it was connected to its charger while starting
- The phone can start while charging
- The battery's current sensor is emulated

### v0.42-internal

- The phone charges while this device does, with its own charging animation
- Fixed a power chip error that crashed the phone when a charger was connected
- Devices lists the firmware version and date of each phone

### v0.41-internal

- The picture is now shown at a whole number of times its size where the display allows it, so that every pixel is the same size
- The phone is silent during calls, and music in other apps pauses while it can be heard
- Pauses when headphones are disconnected

### v0.40.4-internal

- Shorter line above the picture

### v0.40.3-internal

- New package name, so this is a separate app from the earlier builds
- Settings are in groups, on a first page that needs no scrolling
- Performance and FPS are always shown
- Version code and package name in About, and a new line above the picture

### v0.40.2-internal

- No scroll bar at the side of the settings pages

### v0.40.1-internal

- New text in About

### v0.40-internal

- Landscape: the soft keys are at the bottom, beside their words; Settings and Exit are at the top
- The name and version stand above the picture, which is centered in landscape
- The battery follows this device unless chosen otherwise
- Sound and vibration are one setting

### v0.39-internal

- Two phones to choose from: the N-Gage QD and the first N-Gage, each with its own memory
- Landscape, with the keys at both sides of the picture
- Battery level, also the one of this device
- Roaming in 42 networks
- A card goes in at once, without waiting for a phone that is already on
- Cards can go in while the phone is still starting
- New app icon

### v0.38-internal

- Swapping the MMC happens out of sight, without the phone's menus and warnings
- Read-only cards always swap, also while a game is loading
- If a writable card is still in use, a clear message says what to do
- The text in Changelog and About no longer turns yellow when pressed

### v0.37-internal

- The phone always goes on after Settings, About included
- The phone starts at its real speed, with its start-up sound
- No long ID search left when starting with a card in the phone
- Changing cards removes the old one the way the phone wants it, without its warning
- Date and time has its own page with a choice
- New app icon

### v0.36-internal

- Fixed a CPU error that stopped some modified games
- Fixed games that froze the phone after their card ID was calculated
- Non-ECP cards are ready at once, without the long ID calculation
- A card without nokia.dat gets a synthetic one
- The ID in a dump's file name is no longer used
- Saved cards: scrolling list with radio buttons
- Card names keep their apostrophes
- Smooth + N-Gage LCD is the default filter
- New d-pad, aligned bottom row, consistent key names
- Settings are full pages with a new look
- The phone pauses while Settings is open
- The virtual network is now called ITERUM
- Changelog, and GitHub link in About

### v0.35-internal

- First Android version: Nokia N-Gage QD with firmware 4.10, sound, live card swapping, .zip games, LCD filters and overclocking
