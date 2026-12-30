# v0.19 native MMC qualification

Authentic Nokia NEM-4 4.03 and RH-29 4.10 MCU/PPM firmware was imported
and booted. Each run used a brand-new erased, writable card image, fresh
phone setup, the actual stock Memory card application, the original Format
confirmation and default name "Memory card". For 128 MiB the completed format
was covered by the guest screensaver before its initial naming dialogue could
be accepted. The captured filesystem was cold-mounted and the default name
accepted using the genuine Memory card name option. In both cases only the
11-byte volume-label field changed (bytes 43 through 53 inclusive); the rest
of the formatted image was identical. The final normal capacity
screens were reviewed. The emulator exited normally so that all guest writes
were saved. No host filesystem builder participated.

The images are logical MMC sector captures, not copies of firmware files.
The original firmware inputs and private emulator flash states are not
distributed. Their SHA-256 provenance and the exact captured sector hashes
are in `../../mmc-presets/manifest.json`.

The trace summaries distinguish the firmware's CMD24 sector writes from MMC
erase commands. The formats were performed through ordinary sector writes,
including filesystem boot sector, both FAT tables and native directory
initialization. The CMD35/36/38 implementation is tested separately by the
controller unit tests; these genuine formats did not invoke it.

The result demonstrates native guest format behavior for the measured
virtual card capacities. It is not a comparison against a raw image of a
newly formatted physical MMC. To qualify that independently, format a
disposable card on the matching hardware and compare a sector dump using
`tools/inspect_card.py`. Serial numbers, clock-derived dates and exact
physical-card capacity can naturally differ.

## Captures and filesystem geometry

| Board | Size (MiB) | FAT | Bytes/cluster | Directories | Sector writes during format and initialization |
|---|---:|---|---:|---:|---:|
| nem4 | 8 | FAT12 | 4096 | 9 | 16535 |
| nem4 | 16 | FAT16 | 512 | 9 | 33102 |
| nem4 | 32 | FAT16 | 1024 | 9 | 65877 |
| nem4 | 64 | FAT16 | 2048 | 9 | 131431 |
| nem4 | 128 | FAT16 | 4096 | 9 | 262539 |
| rh29 | 8 | FAT12 | 4096 | 9 | 16535 |
| rh29 | 16 | FAT16 | 512 | 9 | 33102 |
| rh29 | 32 | FAT16 | 1024 | 9 | 65877 |
| rh29 | 64 | FAT16 | 2048 | 9 | 131431 |
| rh29 | 128 | FAT16 | 4096 | 9 | 262539 |


Both boards use a superfloppy with the EPOC boot sector at logical sector 0,
two matching FAT copies, 512 root-directory slots and the default volume
label. Every capture contains the nine directories listed in the main
README, with System hidden and no ordinary files.

NEM-4 and RH-29 each passed an additional cold-boot test using a fresh clone
of their 8 MiB preset. On both, the genuine Memory card application displayed
8168 kB capacity, 36 kB used and 8132 kB free, without format or repair.
No sector writes or erases occurred; the SHA-256 remained identical.

The automated mount test separately checks all captures in read-only and
read/write modes before guest execution. It checks the exact length and
digest plus ordinary synthetic identity behavior. Game execution is not
qualified by these tests.
