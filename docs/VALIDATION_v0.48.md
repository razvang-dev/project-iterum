# Project ITERUM v0.48 (internal) validation

## Scope

Windows and Linux desktop release v0.48. Android is unmodified at v0.47 so
the same signed APK is included unchanged.

Windows has a native x64 GUI-subsystem ITERUM.exe with the ITERUM icon and
0.48 version resources. It starts the bundled private Windows Python/Tk
runtime using absolute UTF-16 paths and CreateProcessW; Python does not
need to be installed or added to PATH. No batch script, shell or console
launcher is used. The runtime is in Windows/runtime and must remain next
to the application files. This is a portable folder-based application,
not a one-file PyInstaller distribution. Core subprocesses keep their
existing pipe protocol and use CREATE_NO_WINDOW on Windows, including
firmware identification, card identification, the native session,
IMEI calculation and the maintenance-card script. Linux retains its
normal terminal-capable launcher and system Python.

Help > About ITERUM uses the existing scrollable Changelog-style text
window. It reads the canonical complete desktop README including technical
documentation, Game Mode instructions, all existing release changelog
entries, links and credits. Headings, bullets, links, code and tables
are presented as text; the other two Help menu items are removed. Game Mode
itself is unchanged and continues to be available in the Phone menu and
the main window. The single shared desktop UI means Linux also receives
the same integrated Help menu and version.

Windows/rom and Windows/firmware contain their requested placeholder text
files. The folders are for organization and do not change the existing
firmware picker. Linux is separate from Windows, with only its own native
emulation binary and shell launcher.

## Verified

- The Windows native GUI PE has AMD64 architecture, Windows GUI subsystem,
  application icon, version resource and the expected KERNEL32/USER32
  import table. It was built from the included C source using GCC/binutils
  and a reproducible PE builder; this release is not Authenticode signed.
- Native launcher machine-code harness executed the actual PE code on the
  Linux host with mocked Win32 imports. Verified Unicode and space-containing
  paths, correctly quoted arguments, explicit private runtime selection,
  CREATE_NO_WINDOW, success cleanup, missing runtime and failed-process
  handling.
- Source-level desktop release checks: complete README, Help menu, Game Mode
  availability, version, and background subprocess flags all PASS.
- StorageClient (5), card-tools (165), debug log (5), Game Mode (16),
  input/sound (12), MMC browse (10 presets), QD swap (7) checks PASS.
  The existing make_card.py resource-close warnings appeared in Game Mode
  tests; that code is unchanged. Fast-lane firmware execution requires
  firmware and was not rerun.
- All native emulation source and binary files, Android source, Android
  APK and signing key are byte-identical to v0.47. Retained portable Python runtime
  files and their existing notices are unmodified (only Tk demos removed). Full packaged
  runtime dependencies and folder separation were checked.

## Remaining device testing

No Windows system, Wine or graphical display was available in this
workspace. The Win32 loader, actual Tk window and console behavior
under Windows must be tested on a Windows PC. Double-click ITERUM.exe
from the complete extracted Windows folder (including a non-ASCII or
space-containing path), check Help > About, then start a phone, inspect
firmware and open a memory-card image. No command prompt should appear.
Since it is an internal unsigned build, Windows may present its usual
unrecognized-app prompt. Native gameplay is unchanged, not retested.

The complete private project archive contains the existing signing key
and Android firmware-bearing APK. The Windows and Linux packages
contain no Nokia firmware and do not need Android signing material.

## v0.48 packaging-only revision

- Lowercase singular Windows/rom and Windows/firmware with the requested
  placeholder text.
- Removed research, separate technical and changelog documents, guest
  developer source, development/test scripts, MMC preset readme, and Tk
  demo files from the Windows distribution only. The complete source
  archive retains research, tools, guest source, and technical history.
- The desktop README remains the full document shown by About. Required
  project and third-party/runtime notices remain, with the latter combined
  in a single text file. The Linux package retains its existing files;
  only its shared documentation was updated for the corrected paths.
- Launcher binaries, core code/binaries, all retained GUI Python modules,
  runtime binaries, guest package and native MMC presets are unchanged
  from the initial v0.48 package. Actual Windows startup remains untested.


## v0.48 Windows launcher compatibility repair

A Windows PC rejected the experimental hand-assembled PE launcher before
starting ITERUM. The rebuilt release replaces it with the standard compiled
AMD64 distlib 0.4.4 windowed launcher (the launcher family used by pip),
preserving the original PE headers, imports, exception tables, relocation
tables, manifest and machine code. The resource update fits inside the
original section. The shebang selects runtime/pythonw.exe relative to the
app directory; the appended ZIP entry point invokes the existing ITERUM
bootstrap. Includes the upstream license and retains the custom icon.

Verified the executable's PE machine/subsystem, exact original bytes outside
the resource section, original manifest, ZIP and shebang, resource and archive
integrity, and executed the exact appended Python ZIP entry point on Linux
with a mocked GUI module in a path containing spaces and Unicode. Windows
itself was not available here, so the repaired launcher still needs a live
Windows retest. Android/Linux and all native emulator binaries remain unchanged.
