# Project ITERUM v0.46 (internal) validation

## Scope

Android Game Mode card options are Rename, Make read-only/Make writable, Export, and Delete. Export uses Android's ACTION_CREATE_DOCUMENT picker and writes a complete raw .img file; the source is not edited. This is an export of the saved virtual MMC, not of phone C: storage or independent card register/identity-cache metadata. Existing import, CID policy, acoustic output and prior settings remain unchanged. Windows/Linux stays at v0.45.

The selected card's in-use gate covers preparation, active game execution and background closure. The normal card-close command releases the gate after committing the card. Failed starts release after the existing core drop; phone shutdown releases after the existing core close. An unrelated card does not wait. The 120-second export-only timeout fails rather than copying an image while that card is still held. No new emulator commands, launch waits or native modifications are used. The worker streams from the open committed file descriptor with a 64 KiB buffer. Existing atomic image replacement preserves the file read by an already-open descriptor.

The selected card name is saved in the Android Activity instance state during the picker. On successful return the worker copies to the new document. A failed copy attempts to remove only that newly created incomplete document; unsupported providers are reported. Cancellation does not alter the card.

## Verified

- Android APK successfully built with SDK platform 35/build-tools 35 and Java 11 target. Package net.razvang.iterum, versionName 0.46, versionCode 4600, minSdk 26 and targetSdk 34.
- Signature v2/v3, existing original signing certificate, and zip alignment verified.
- All 11 firmware/FastBoot/native-library entries are byte-identical to v0.45.1. All core and desktop package files and signing key files are byte-identical.
- CardExport JVM synthetic tests: complete bytes and size, unchanged source, unrelated card not blocked, same-card wait and timeout, latest committed image after atomic replacement, open descriptor stable across replacement, missing/empty/invalid source and failed destination. PASS.
- Existing SpeakerFilter JVM and Game Mode settings source checks pass.
- Source checks confirm menu order, picker, chosen-name restoration, separate result/cancellation, save-before-copy and release paths. APK DEX contains Export and prior settings/speaker labels.
- Android README and cumulative changelog updated.

## Remaining device testing

No Android device or emulator was available for real picker interaction. Verify both read-only/writable cards, immediately after exiting a writable game, canceling the picker, Android activity recreation, destination failure and reimport on target hardware. Native gameplay suite was not rerun because native code, firmware and binaries were unchanged. Exports reflect committed on-disk data, not unsaved progress or data lost due to a prior failed emulator save.

Private archive includes the existing signing key and firmware-bearing APK. Keep it private.
