# Third-party notices

## ngage-emu

These files are ported from ngage-emu (https://github.com/ngagesdk/ngage-emu),
renamed and adapted for Project ITERUM:

- `src/dsp_cpu.c`, `src/dsp_cpu.h`, `src/dsp_cpu_int.h`, `src/dsp_cpu_idle.c`,
  `src/dsp_cpu_ops.h`
- `src/dsp_chip.c`, `src/dsp_chip.h`, `src/dsp_chip_regs.h`
- `src/audio_dsp_core.c`, `src/audio_dsp_core.h`
- `src/radio_dsp_core.c`, `src/radio_dsp_core.h`
- `src/gsm_burst.c`, `src/gsm_burst.h`
- `src/radio_path.cpp`, `src/radio_path.hpp`
- `src/synth.c`, `src/synth.h`
- `tests/dsp_cpu_test.c`, `tests/dsp_chip_test.c`, `tests/radio_dsp_test.c`,
  `tests/dsp_test.h`

- `research/ngbench/`, `research/ACCURACY.md`, and `research/HARDWARE.md`

Its licence asks for this notice in all copies or substantial portions:

Copyright 2026 Michael Fitzmayer

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be included
in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Windows executable

`bin/iterum.exe` is linked statically with the GCC runtime libraries (GPL v3
with the GCC Runtime Library Exception) and the MinGW-w64 runtime, including
winpthreads (permissive licenses, see mingw-w64.org).

## Windows GUI launcher (distlib)

The Windows launcher uses the distribution-provided distlib 0.4.4 x64 windowed launcher. The complete accompanying license is in `windows-launcher/DISTLIB-LICENSE.txt` and the compiled Windows notices.
