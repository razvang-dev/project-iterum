# Native MMC presets

Each compressed payload is a complete raw logical-sector capture of a card
initialized by the stock Nokia Memory card application. It was started from
an erased, disposable card and captured after formatting, accepting the
default "Memory card" name and leaving the application. For the 128 MiB
captures, the original name prompt was obscured by the guest screensaver
after the full format, so the default name was accepted in the stock
Memory card name option on a cold remount. Only the 11 label bytes changed
and no other guest-produced metadata or free sectors differed. No files, directories,
filesystem fields or free sectors were generated or patched by the host.

The manifest records the board, the stock MCU/PPM firmware SHA-256 hashes,
raw image size and SHA-256, and parsed filesystem metadata. The firmware itself
is not included. The captures contain only firmware-created empty directories
and metadata. Validation screenshots and trace summaries are in
`../validation/native-mmc/`.

`python3 tools/make_card.py presets` lists the verified set.
`python3 tools/make_card.py blank 32 card.img nem4` creates an exact independent
copy. `rh29` selects the QD capture; `nem4` is the default.

The captured serial and dates are intentionally preserved; a newly formatted
physical MMC may have different dates, serial and capacity/geometry, and a
different physical CID. The synthetic CID policy is independent of these FAT
fields and is unchanged. This is native guest-format evidence, not a claim
of bytewise validation against a physical card image.

The old host-generated FAT fixture is available only as the explicit
`generic-blank` command. The native preset path does not use it as a fallback.
