# Project ITERUM v0.47 (internal) validation

## Scope

Fix the brief exposure of the emulator display and keypad during Exit. The supplied screen recording of v0.46 shows the Game Mode list at 2.625 s, the underlying phone interface and Saving... at 2.6875 s, and that interface shrinking during the Android task-closing animation at 2.875 s.

The root cause was the Game Mode Exit callback dismissing the fullscreen game-list dialog before stopping the phone. v0.47 uses a single application shutdown method from the Game Mode list and the confirmed full-phone Exit. The game list stays open and its Exit footer changes to Saving...; input is locked. An opaque saving view replaces the underlying activity content so that dismissing the sheet during teardown cannot expose the keypad. The existing phone.stop() is called on its background worker, and task removal follows the worker. The shutdown flag prevents callbacks from reopening menus, resuming the phone, clearing the busy guard or starting a second shutdown while the activity is being closed. The normal leave-game flow and FastBoot phone-state switching have not changed.

## Verified

- Android APK built successfully with SDK platform 35/build-tools 35 and Java 11 target. Package net.razvang.iterum, versionName 0.47, versionCode 4700, minSdk 26, targetSdk 34.
- Original signing certificate SHA-256 87d7dcd920815095285cc7178ae9648fa3270ef85276a5432b95917b236543f1; v2/v3 APK signature and zip alignment verified.
- All firmware/FastBoot/native-library APK entries are byte-identical to v0.46. Every file in Source/core, Windows and Linux, and the Android signing key directories is byte-identical.
- New source-level exit-transition checks PASS (shutdown order, opaque cover, input lock, callback guards and lifecycle cleanup).
- Existing Game Mode settings source checks, CardExport JVM tests and SpeakerFilter JVM tests PASS.
- Android README, About version metadata and cumulative in-app changelog updated. Desktop remains v0.45.

## Remaining device testing

No Android device or emulator was available to run the rebuilt app. Verify on the affected Android device: tap Exit from the Game Mode list, including immediately after leaving a game; the keypad should never appear. Test portrait and landscape, full-phone Exit and Cancel, repeatedly tapping Exit, relaunch after shutdown, and saved-game persistence. Source checks cannot validate the Android system's actual task-closing animation. Native behavior and gameplay were not retested because all native files remain unchanged.

Private archive includes the existing signing key and firmware-bearing APK. Keep it private.
