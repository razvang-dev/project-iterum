# Project ITERUM: N-Gage Once More, v0.51.1-internal for Android, Windows and Linux

| Folder | What it is |
| --- | --- |
| `android/` | The app (Java), its link to the core (`jni.cpp`), the build scripts |
| `core/` | The emulator core (C++ and C), the Windows and Linux launcher (`tools/`), tests and hardware notes |

All versions are built from the same core.

## Building the Android app

No APK is provided, because it would contain Nokia's firmware. You build your own with your own firmware files.
The scripts need Linux. On Windows, use [WSL](https://learn.microsoft.com/windows/wsl/install) with Ubuntu.

### 1. Install the tools

You need `git`, `zip`, `unzip`, a full JDK (11 or later) and Google's
[Android command-line tools](https://developer.android.com/studio#command-line-tools-only). Then install the Android
packages and tell the scripts where they are:

    sdkmanager "platforms;android-34" "build-tools;34.0.0" "ndk;26.3.11579264"
    export ANDROID_HOME=/path/to/sdk
    export ANDROID_NDK=$ANDROID_HOME/ndk/26.3.11579264

### 2. Make a signing key

You do this once. Android only installs signed apps, and ITERUM's own key is private.

    keytool -genkeypair -keystore ~/iterum-dev.keystore -alias iterum -keyalg RSA -keysize 2048 -validity 10000
    export ITERUM_KEYSTORE=~/iterum-dev.keystore
    read -rs ITERUM_KEYSTORE_PASS && export ITERUM_KEYSTORE_PASS

The last line waits for you to type the password of the key and press Enter. Keep a backup of the key: an app signed
with a different one cannot install over yours, and uninstalling deletes its data. Never commit a key or its password.

### 3. Add your firmware

Put these files in one folder:

| Phone | Files |
| --- | --- |
| N-Gage QD (RH-29) 4.10 | `RH2941.0C1`, `RH2941.026` |
| N-Gage (NEM-4) 4.03 | `nem440.3c1`, `nem440.ppm`, `E403A400H450.USB` |

Then copy them into the app:

    git clone https://github.com/razvang-dev/project-iterum
    cd project-iterum/android
    ./get_firmware.sh /path/to/your/firmware

The script tells you if a file is missing.

### 4. Build and install

    ./make_apk.sh ITERUM.apk

Copy `ITERUM.apk` to a 64-bit ARM phone with Android 8.0 or later and open it to install. The first start can take
longer than later ones. The APK contains your firmware, so do not share it.

### Rebuilding only the Java part

If nothing of the core has changed, the finished library can be taken from an APK with the same core:

    ./get_firmware.sh /path/to/your-earlier-build.apk
    mkdir -p libs/arm64-v8a
    unzip -p /path/to/your-earlier-build.apk lib/arm64-v8a/libiterum.so > libs/arm64-v8a/libiterum.so
    ./build.sh ITERUM.apk libs

v0.51 was built with platform 34 and build-tools 34.0.0. Platform 35 works too, retaining targetSdk 34/minSdk 26:

    export ANDROID_PLATFORM=android-35
    export BUILD_TOOLS="$ANDROID_HOME/build-tools/35.0.0"

A full JDK is recommended. If only the Java compiler module is present, build.sh uses it with Java 11 source/target version; the APK is still compiled against the chosen Android platform JAR. It is signed with your key.

To test the speaker filter without an Android device, from `android/`:

    mkdir -p /tmp/iterum-speaker-test
    javac -d /tmp/iterum-speaker-test app/src/org/iterum/ngage/SpeakerFilter.java tests/SpeakerFilterTest.java
    java -cp /tmp/iterum-speaker-test org.iterum.ngage.SpeakerFilterTest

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

To build and test it:

    cd core/windows-launcher
    python3 build_windows_launcher.py ITERUM.exe ITERUM.ico
    python3 test_launcher.py ITERUM.exe

The included upstream distlib-w64.exe is the original compiled windowed
launcher, accompanied by DISTLIB-LICENSE.txt. The builder adds
the icon, the version information and the Python entry point to it.
Copy the built executable and icon to the Windows package. Keep the bundled
CPython runtime, tools, native binaries and data in their existing locations.

Help > About shows the README of the platform. Generate it with `core/readme.py`, see below.

## Building for Linux and Windows (on Linux)

    cd core
    make all && make test    # build/iterum
    make windows             # build-win/iterum.exe, needs the mingw-w64 compiler

For a new version, change `VERSION` in `tools/iterum_launcher.py`, add the release notes at the top of
`README.changes.md`, and run `python3 readme.py`, which writes `README.md`.
Generate the platform-specific release READMEs with:

    python3 readme.py --platform windows --output ../../Windows/README.md
    python3 readme.py --platform linux --output ../../Linux/README.md

Details of the hardware and all
developer settings are in `core/TECHNICAL.md`.

The launcher uses the program in `build/` or `build-win/`. Finished programs are not in this repository.

## Releasing a new version

**Version numbers:** all platforms always have the same one, also when only one of them changes. Raise it in
`AndroidManifest.xml`, `core/tools/iterum_launcher.py` and `core/src/windows/iterum.manifest`, and begin a change that
concerns a single platform with "Android only:", "Windows only:" or "Linux only:" in every changelog.

For a new version, raise `versionCode` and `versionName` in `android/app/AndroidManifest.xml` and add its
changes at the top of `CHANGES` in `MainActivity.java`. Then, in `android/`:

    python3 readme.py ../core/THIRD-PARTY-NOTICES.md     # writes README.md with that version and changelog
