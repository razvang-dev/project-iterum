# Project ITERUM v0.50 validation

Desktop-only update. Android is retained at v0.47 by request.

## Passed

- Full Markdown renderer test with mocked Tk widgets: Windows-only version header, author link rendered exactly once, click callback opening the intended GitHub URL, independent Credits and Special thanks sections, and absence of the redundant About instructions.
- Both platform READMEs generated from the same template and release notes. The Windows document has Windows startup and storage instructions; the Linux document has Linux instructions.
- Headless Tcl test of the actual AssetVar: the displayed and stored firmware reference is exactly `firmware/nokia n-gage qd (rh-29) v4.10/rh2941.0c1`; the emulator receives the correct resolved path.
- Actual Browse method tests with mocked file dialogs: separate initial firmware/rom defaults and saved directory histories, fallback if remembered folder disappears, no update on cancelled selection, local references and paths working after moving the installation, and preservation of explicitly chosen external files.
- Existing desktop Help, storage client, game mode, card tools, debug log, input/sound, MMC browser and QD swap tests passed. Existing unclosed-file ResourceWarnings in make_card.py during some tests remain unrelated to this release.
- Compiled x64 GUI launcher rebuilt from the same previously working standard stub, with 0.50.0.0 version resource; PE headers, upstream machine code, manifest, relative interpreter selection and appended executable ZIP Python entry point verified.
- Distribution comparison: native core binaries, Android source, Android APK, runtime, signing key and MMC presets remain byte-identical. 

Real Windows GUI execution is not available in the development environment. A live Windows retest is required for visual appearance and native file dialog behavior.
