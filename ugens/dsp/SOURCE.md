# DSP sources

Copied **unchanged** from Audiogrid (`native/rack-host`, commit 87e83b55), by the same author, GPL-3.0:

| File | What |
|---|---|
| `drums808.h` | The TR-808's analog voices (circuit models fitted to reference samples) and their Rack modules |
| `drums909.h` | The TR-909's analog snare, toms, rim and clap, and their Rack modules |
| `bd909.h` | The TR-909 bass drum (a Rack module) |
| `cym909.h`, `cym909_rom.h` | The TR-909's digital voices (closed/open hat, crash, ride) from 6-bit ROMs |
| `tape909.h` | The Tape stage shared by all |

The Rack modules compile against `../rack/rack.hpp`, a small stand-in for the parts of the Rack SDK they use, so the UGens run Audiogrid's module code as is (`../src/driver.h`).

**Third-party data in `cym909_rom.h`:** the open hat, crash and ride ROMs are built from the TNN1T1S Ghost recordings (MIT, see `LICENSE-Ghost.txt`). The closed hat ROM is built from 909 hi-hat recordings by Janne G:son Berg, licensed CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/), via freesound.org/people/altemark (pack 1643, ch01). Both were spectrally corrected; see the header of `cym909_rom.h`.

The `tools/` renderers (`render808.cc`, `render909.cc`, `rendercym.cc`) are Audiogrid's native fitting renderers (`native/drumfit`), with only their include paths changed.

Don't edit these files here. Change them upstream and copy them over again, so both stay identical. `python3 tools/nulltest.py` checks them against Audiogrid's own WebAssembly build.
