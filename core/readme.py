#!/usr/bin/env python3
"""Generate the complete desktop or platform-specific README from shared sources."""
import argparse
import re
from pathlib import Path

H = Path(__file__).resolve().parent
QUICK = {
    'windows': """1. Extract the complete Windows folder. Double-click **ITERUM.exe**; the private Python/Tk runtime is included, and no Python installation or command prompt is required.
2. Keep the executable, `bin`, `tools`, `guest`, `mmc-presets`, README and `runtime` together. No installer is needed.
3. Under **Phone**, choose your MCU and PPM firmware files. Nokia's firmware is not included. Use the lowercase **rom** and **firmware** folders to organize your own files if desired; their placeholder text files are not firmware.
4. Press **Start phone** for the complete phone, or **Game Mode** to go straight to your games.""",
    'linux': """1. Extract the complete Linux folder. Install Python 3.9 or later and `python3-tk`, then open `Iterum_Launcher.sh`.
2. Keep the launcher, `bin`, `tools`, `guest`, `mmc-presets` and README together.
3. Under **Phone**, choose your MCU and PPM firmware files. Nokia's firmware is not included.
4. Press **Start phone** for the complete phone, or **Game Mode** to go straight to your games.""",
    'desktop': """1. Extract the complete folder for your operating system. Windows: double-click **ITERUM.exe**; the private Python/Tk runtime is included. Linux: install Python 3.9 or later and `python3-tk`, then open `Iterum_Launcher.sh`.
2. Keep the launcher, `bin`, `tools`, `guest`, `mmc-presets`, README and (on Windows) `runtime` together.
3. Under **Phone**, choose your MCU and PPM firmware files. Nokia's firmware is not included. The Windows package includes lowercase **rom** and **firmware** placeholder folders.
4. Press **Start phone** for the complete phone, or **Game Mode** to go straight to your games.""",
}
PATHS = [
    ('Settings, and the games of Game Mode', r'`%LOCALAPPDATA%\ITERUM`', '`~/.config/ITERUM`'),
    ('The debug log, `debug.txt`', r'`%LOCALAPPDATA%\ITERUM`', '`~/.config/ITERUM`'),
    ("The phones' memory", r'`%LOCALAPPDATA%\ITERUM\devices`', '`~/.local/state/iterum/devices`'),
]
PLATFORMS = {'desktop': 'Windows and Linux', 'windows': 'Windows', 'linux': 'Linux'}
TECHNICAL = {
    'windows': 'Hardware details, developer settings, research and test results are in `core/TECHNICAL.md` and the research directories of the source repository.',
    'linux': 'Hardware details, developer settings and test results are in `TECHNICAL.md`. The complete source archive also contains the development files.',
    'desktop': 'Hardware details, developer settings, research and test results are in `core/TECHNICAL.md` and the research directories of the source repository.',
}
NOTICES = {
    'windows': 'The licence notice is included in `THIRD-PARTY-NOTICES.txt`.',
    'linux': 'The licence notice is included in `THIRD-PARTY-NOTICES.md`.',
    'desktop': 'The licence notice is included in `THIRD-PARTY-NOTICES.md` in the source and Linux packages, and `THIRD-PARTY-NOTICES.txt` in the Windows package.',
}

def storage_table(platform):
    indexes = {'desktop': (0, 1, 2), 'windows': (0, 1), 'linux': (0, 2)}[platform]
    headings = ('Data', 'Windows', 'Linux') if platform == 'desktop' else ('Data', 'Location', 'Location')
    return '\n'.join('| ' + ' | '.join(row[i] for i in indexes) + ' |'
                     for row in (headings, ('---', '---', '---'), *PATHS))

def generate(platform):
    version = re.search(r"^VERSION='([^']+)'", (H/'tools/iterum_launcher.py').read_text(encoding='utf8'), re.M)[1]
    head = (H/'README.head.md').read_text(encoding='utf8')
    for key, value in {
        'VERSION': version, 'PLATFORM': PLATFORMS[platform], 'QUICK_START': QUICK[platform],
        'STORAGE_TABLE': storage_table(platform), 'TECHNICAL_DOCS': TECHNICAL[platform],
        'NOTICES': NOTICES[platform],
    }.items():
        head = head.replace('@'+key+'@', value)
    changes = (H/'README.changes.md').read_text(encoding='utf8')
    # Current release notes should also speak to the target package. Keep older
    # platform-specific historical entries intact.
    packaging = '- Windows and Linux are packaged separately. The Windows package includes lowercase rom and firmware placeholder folders. The native emulation binaries and firmware handling are unchanged.'
    if platform == 'windows':
        changes = changes.replace(packaging, '- The portable Windows package includes lowercase rom and firmware placeholder folders; required notices are retained. The native emulation binaries and firmware handling are unchanged.')
    elif platform == 'linux':
        changes = changes.replace('- Windows: native GUI launcher, private Python/Tk runtime and hidden emulator console processes. No command prompt or installed Python required.\n', '')
        changes = changes.replace(packaging, '- The Linux distribution is packaged separately. The native emulation binaries and firmware handling are unchanged.')
    return head.rstrip() + '\n\n' + changes.strip() + '\n' 

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--platform', choices=PLATFORMS, default='desktop')
    p.add_argument('--output', type=Path, default=H/'README.md')
    args = p.parse_args()
    args.output.write_text(generate(args.platform), encoding='utf8')
