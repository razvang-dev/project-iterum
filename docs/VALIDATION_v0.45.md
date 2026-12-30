# Project ITERUM v0.45 (internal) validation

## Scope

Built from the user-supplied complete v0.44.2 project, with the measured NEM-4 512-tap acoustic profile. Authentic N-Gage is selected when no explicit output preference is stored, for NEM-4 and QD. Clean audio is still selectable. Android and desktop use the same coefficients; the former uses direct convolution, the latter overlap-save FFT on the existing audio block. This changes host playback only.

## Verified

- APK builds with Android SDK platform 35 and build-tools 35.0.0, using the Java 21 compiler module targeting Java 11.
- APK package net.razvang.iterum, versionName 0.45, versionCode 4500, minSdk 26, targetSdk 34.
- APK signatures v2 and v3 verify; zip alignment passes. Signing certificate SHA-256 matches the previous APK and supplied signing key.
- All 11 extracted APK assets/native-library entries are byte-identical to v0.44.2. The native core source and the optimized desktop Linux/Windows executables in both locations are byte-identical.
- DEX contains the new speaker class and Authentic N-Gage selection. No change to the Android package name or existing preference fields.
- Both original and QD firmware identify as genuine, V04.03 and V04.10 respectively, with ROM verification passing using the preserved Linux executable.
- Java JVM FIR tests passed: impulse, direct-convolution reference, chunk invariance, clean bit-exact bypass, crossfade state/history, reset. Host JVM timing was ~27 ms CPU/wall elapsed for one second of 48 kHz mono audio (not an Android benchmark).
- Python FIR and audio tests passed (12 tests): same accepted coefficients, numerical direct convolution, chunk invariance, clean mode, history, switch and reset, default Player choice, original input and audio transport tests.
- Desktop overlap-save filtering of a two-second portion of the supplied Jungle capture matched the full-precision SciPy FIR reference exactly to PCM16 precision (0 LSB maximum difference). The elapsed time was ~0.39 s for this 2-second capture on the build host. This was not a target device test.
- All seven Python regression suites listed by the Makefile passed: card_tools (165 checks), storage_client (5), mmc_browse (10 card/device size cases), qd_swap (7), game_mode (16), debug_log (5), input_sound (12). Existing make_card.py ResourceWarning messages about unclosed files appeared in game_mode_test; no failures and that module was not changed.
- README, technical notes, cumulative changelog, and Android/desktop in-app version/changelog are updated. Full machine-readable measured speaker profile and original research report are in Source/core/research.

## Not established

No physical Android or Windows runtime was available for installation, live UI interaction or measurement of device-specific audio performance. The complete native C/C++ regression/firmware gameplay suite and fixture-dependent smoke scripts were not rerun because no native code or binaries changed. The QD intentionally shares the NEM-4 model; exact QD acoustic equivalence is not claimed. The acoustic profile includes aspects of the recording chain and linear response only.

The original input archives are untouched. This internal release includes the same private signing key and firmware-bearing APK as the supplied packaging convention. Keep private.
