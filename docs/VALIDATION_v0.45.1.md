# Project ITERUM v0.45.1 (internal) validation

## Scope

An Android UI-only revision of v0.45. Game Mode Settings contains exactly Game Mode, Hardware, Reset, Debugging, Changelog and About. Hardware groups Display, Sound, a direct Keypad vibration switch, CPU clock speed and RAM capacity. Independent switches for Game Mode, Sound playback, Keypad vibration and Diagnostic logging use the existing ITERUM settings colors and rounded row style. Multi-choice settings remain radio selections. Existing mode confirmation, preference names, defaults, CPU command, RAM restart behavior, reset and log actions are retained. Full phone mode keeps its existing menu organization with shared display/processor/memory descriptions and the Debugging rename. Windows/Linux is the unchanged v0.45 release.

## Validation

- Android SDK platform 35/build-tools 35 and Java compiler targeting Java 11: APK built successfully, package net.razvang.iterum, versionName 0.45.1, versionCode 4501, minimum SDK 26 and target SDK 34.
- APK signing schemes v2 and v3 verified; certificate SHA-256 matches v0.45: 87d7dcd920815095285cc7178ae9648fa3270ef85276a5432b95917b236543f1. Zip alignment passes.
- Source-level settings hierarchy, preference callbacks and navigation regression checks pass: `python3 Source/android/tests/settings_layout_test.py`. These are static checks, not live UI tests.
- DEX contains the updated labels and retained speaker filter. The pure-Java SpeakerFilterTest passes (impulse, direct reference, chunk boundaries, clean bypass, crossfade, reset).
- Every firmware, preboot/FastBoot asset and native library entry in the APK is byte-identical to v0.45. All native core files, desktop package files and signing key files are byte-identical to v0.45. The Android Phone and SpeakerFilter classes are unchanged.
- Android README and cumulative changelog updated. Prior acoustic validation retained separately.

## Device checks still needed

No Android device or emulator is available here. Install over v0.45 and confirm preserved settings, menu navigation (game list and active game), switch appearance and touch behavior, portrait and landscape, modal confirmation cancellation, RAM restart and audio profile selection. Native game execution tests were not repeated because no emulation logic changed.

The full package contains the private signing key and firmware-bearing APK. Keep it private.
