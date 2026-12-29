# syncussion~

A drum synthesizer after the Pearl Syncussion SY-1 (1979) for Pure Data (Mac, Linux, Bela) and a
plugin of the native EPS Performance System (epsp, tracks 9-16). Two channels, each an oscillator
or noise into a filter, with a pitch sweep, an LFO and a decay.

It is Peter's ESP program SYNCUSSION for the effect chip of the Ensoniq EPS 16+ / ASR-10 rebuilt
as a plain C++ synth: the same
signal path, tables and controls, and its four variations as presets (DISCO TOMS, KICK AND NOISE,
THIN METAL, LASER). On the EPS the ESP program only runs as an effect; here it plays from the keys.

- `pd/syncussion_core.h`: the synth (header only, no Pd), used by the Pd object and by epsp
- `pd/syncussion~.cpp`: the Pd object; messages and controls: `pd/syncussion~-help.pd`
- `make` / `make mac-zig` / `make test` / `make gen` (the help patch, `tools/gen_syncussion_help.py`)
- Mac: `bin/macos` (LIESMICH-syncussion.txt)

License: GPL-3.0-or-later (LICENSE).
