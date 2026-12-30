# Project ITERUM: N-Gage Once More, v0.51.1-internal for Android, Windows and Linux

| Folder | What it is |
| --- | --- |
| `android/` | The app (Java), its link to the core (`jni.cpp`), the build scripts |
| `core/` | The emulator core (C++ and C), the Windows and Linux launcher (`tools/`), tests and hardware notes |

Both versions are built from the same core.

## Building the APK (Linux)

You need a JDK (11 or later), `zip` and `unzip`, the Android SDK with platform 34 and
build-tools 34.0.0, and Android NDK r26d.

    export ANDROID_HOME=/path/to/sdk
    export ANDROID_NDK=/path/to/android-ndk-r26d
    cd android
    ./get_firmware.sh /path/to/your/firmware
    ./make_apk.sh ITERUM.apk

Set up a signing key first, see [The signing key](#the-signing-key).

**Nokia's firmware is not included**, and the app does not start a phone without it. `get_firmware.sh` copies these
files from a folder of yours into `android/assets/`:

| Phone | Files |
| --- | --- |
| N-Gage QD (RH-29) 4.10 | `RH2941.0C1`, `RH2941.026` |
| N-Gage (NEM-4) 4.03 | `nem440.3c1`, `nem440.ppm`, `E403A400H450.USB` |

The APK you build contains that firmware, so do not publish it.

**Version numbers:** all platforms always have the same one, also when only one of them changes. Raise it in
`AndroidManifest.xml`, `core/tools/iterum_launcher.py` and `core/src/windows/iterum.manifest`, and begin a change that
concerns a single platform with "Android only:", "Windows only:" or "Linux only:" in every changelog.

For a new version, raise `versionCode` and `versionName` in `android/app/AndroidManifest.xml` and add its
changes at the top of `CHANGES` in `MainActivity.java`. Then, in `android/`:

    python3 readme.py ../core/THIRD-PARTY-NOTICES.md     # writes README.md with that version and changelog

### Rebuilding only the Java part

If nothing of the core has changed, the finished library can be taken from an APK with the same core:

    ./get_firmware.sh /path/to/your-earlier-build.apk
    mkdir -p libs/arm64-v8a
    unzip -p /path/to/your-earlier-build.apk lib/arm64-v8a/libiterum.so > libs/arm64-v8a/libiterum.so
    ./build.sh ITERUM.apk libs

v0.51 was built with platform 34 and build-tools 34.0.0. Platform 35 works too, retaining targetSdk 34/minSdk 26:

    export ANDROID_PLATFORM=android-35
    export BUILD_TOOLS="$ANDROID_HOME/build-tools/35.0.0"

A full JDK is recommended. If only the Java compiler module is present, build.sh uses it with Java 11 source/target version; the APK is still compiled against the chosen Android platform JAR. It is signed with the key you set.

To test the pure-Java FIR without Android hardware, from Source/android:

    mkdir -p /tmp/iterum-speaker-test
    javac -d /tmp/iterum-speaker-test app/src/org/iterum/ngage/SpeakerFilter.java tests/SpeakerFilterTest.java
    java -cp /tmp/iterum-speaker-test org.iterum.ngage.SpeakerFilterTest

Desktop launcher and packaging changes do not require new native binaries. v0.51 has new ones on all platforms, from the same core.

## The phone Game Mode begins with

`assets/game/` can hold an N-Gage QD that is already on (FastBoot). It contains firmware data and is not included. It fits as long as the core keeps its
layout in memory. After a change to the core that adds or removes something it has to remember, raise
`revision` in `core/src/snapshot.cpp`. The app then starts the phone once out of sight and freezes it
again by itself. To supply a new one instead, so that even the first start is instant:

    python3 make_game_phone.py "CORE" assets

CORE is this core built with the NDK as a program for 64-bit ARM, run on such a device or through
`qemu-aarch64-static`. One built for a PC writes a file that the app cannot use.

## Windows portable GUI launcher

The Windows top-level `ITERUM.exe` uses the standard distlib x64 Windows
GUI-subsystem launcher with the app icon, version information and an
appended Python entry point. It starts the packaged private Python/Tk
runtime using a launcher-relative path. No installed Python, console or
batch script is needed. Native emulator commands use CREATE_NO_WINDOW.

Rebuild or validate the Windows GUI entry point:

    cd core/windows-launcher
    python3 build_windows_launcher.py ITERUM.exe ITERUM.ico
    python3 test_launcher.py ITERUM.exe

The included upstream distlib-w64.exe is the original compiled windowed
launcher, accompanied by DISTLIB-LICENSE.txt. The builder preserves its PE
section layout, machine code, loader headers and manifest, customizing only
the resource data and appending the standard executable ZIP entry point.
Copy the built executable and icon to the Windows package. Keep the bundled
CPython runtime, tools, native binaries and data in their existing locations.

Help > About reads the complete bundled platform-specific README directly,
including its release changelog. Generate the platform documents from the same
source using core/readme.py --platform windows or --platform linux and --output. The separate
CHANGELOG.md retains the cumulative development history in the source archive.
The lean Windows distribution includes README.md (also used by About),
LICENSE and THIRD-PARTY-NOTICES.txt (including runtime notices), private
runtime without Tk demos, the native executable, the launcher-imported
Python modules plus networks.json, compiled guest/package, MMC presets and
the lowercase rom/ and firmware/ placeholder directories. Research,
guest source, separate technical/changelog Markdown and developer/test
tools remain in Source/core rather than the compiled Windows folder.

## Building for Linux and Windows (on Linux)

    cd core
    make all && make test    # build/iterum
    make windows             # build-win/iterum.exe, needs the mingw-w64 compiler

For a new version, change `VERSION` in `tools/iterum_launcher.py`, add the release notes at the top of
`README.changes.md`, and run `python3 readme.py`, which writes the combined source `README.md`.
Generate the platform-specific release READMEs with:

    python3 readme.py --platform windows --output ../../Windows/README.md
    python3 readme.py --platform linux --output ../../Linux/README.md

Details of the hardware and all
developer settings are in `core/TECHNICAL.md`.

The launcher uses the program in `build/` or `build-win/`. Finished programs are not in this repository.

## The signing key

The project's signing key is private and not in this repository. Use your own:

    keytool -genkeypair -keystore ~/iterum-dev.keystore -alias iterum -keyalg RSA -keysize 2048 -validity 10000
    export ITERUM_KEYSTORE=~/iterum-dev.keystore
    read -rs ITERUM_KEYSTORE_PASS && export ITERUM_KEYSTORE_PASS

An app signed with a different key cannot install over an existing ITERUM; uninstall that one first,
which deletes its data. Never commit a signing key or its password.
