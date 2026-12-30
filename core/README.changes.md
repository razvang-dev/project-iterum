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
