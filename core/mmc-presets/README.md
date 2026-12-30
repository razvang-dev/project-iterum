# Memory card presets

Blank memory cards of 8 to 128 MB, formatted by the phone's own Memory card application. They have the folders and
file system that a real N-Gage creates, and no other files.

    python3 tools/make_card.py presets                       # lists the presets
    python3 tools/make_card.py blank 32 card.img nem4        # makes a new card

`nem4` is the default, `rh29` is for the N-Gage QD. `manifest.json` has the size, checksum and file system details of
each preset. Serial numbers and dates are those of the original format, so a card formatted by a real phone has
different ones.

`generic-blank` makes a plain FAT16 card without a preset.
