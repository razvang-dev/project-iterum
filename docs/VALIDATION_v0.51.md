# Project ITERUM v0.51 validation

Base: the v0.50 archive (desktop v0.50, Android v0.47) with the processor change of the interim v0.48 build, which it did not contain.

## Passed

- Core: `make test` suites with 1148 CPU, bus and Bluetooth checks, among them wait for interrupt (masked, unmasked, skipped and stepped time) and the module's settings compared with replies read from its original firmware V 4.06.
- Optimised Windows and Linux programs: state digest 947a16544fabfe01 with Nokia's firmware and a game, as in earlier versions. Speed unchanged within measurement noise.
- FastBoot: the QD phone supplied with the app is accepted by the new ARM core (under QEMU). Record sizes unchanged.
- nglinux of 2026-12-30 (Linux 6.18.71): starts to its home screen on the emulated NEM-4 and RH-29; network, terminal, settings, ringtone, Bluetooth page, restart and 5 minutes of running on the NEM-4. The core before v0.48 stops with "unsupported ARM instruction 0xee070f90".
- Android emulator, with the core on the host: import of nglinux.zip in Game Mode, start on the NEM-4, Exit, choice of the QD, start there, then a normal game.
- Desktop release, portable path and Android source checks; Windows launcher structure and version resource.

## Not verified

- A physical Android device, N-Gage or Windows PC. Bluetooth has no radio: Linux offers pairing, but no device can be found.
- Calls, messages and games inside Linux.
