# sophie~

Metallic percussion for Pure Data (Mac, Linux, Bela) and a plugin of the native EPS Performance
System (epsp, tracks 9-16): two operators, an inharmonic modulator with feedback bends a pitched
sine. MODEL: FUSE, BOOM, PIPE, SHARD.

The synthesis is [digisophie](https://github.com/soejrd/digisophie) (MIT, Matt Estela and
digisophie contributors), a fixed-point port of Sophie for Schwung by Matt Estela, unchanged in
`third_party/digisophie`. The controls and the presets are those of the ESP program SOPHIE
(Peter, for the effect chip of the EPS 16+ / ASR-10); around the synthesis an envelope (DECAY,
SUSTAIN, RELEASE, as the ESP program), the velocity and up to 6 voices.

- `pd/sophie_core.h`: the synth (no Pd), used by the Pd object and by epsp
- `pd/sophie~.cpp`: the Pd object; messages and controls: `pd/sophie~-help.pd`
- `make` / `make mac-zig` / `make test` / `make gen` (the help patch, `tools/gen_sophie_help.py`)
- Mac: `bin/macos` (LIESMICH-sophie.txt)

License: GPL-3.0-or-later (LICENSE); `third_party/digisophie`: MIT (its LICENSE).
