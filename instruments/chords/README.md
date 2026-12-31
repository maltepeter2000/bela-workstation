# chords~ and lofichords~

One key plays a chord of four notes: a plugin of the native EPS Performance System (epsp, tracks
9-16) and Pd objects for Mac, Linux and Bela.

They are Peter's ESP programs CHORDS and LOFI CHORDS for the effect chip of the Ensoniq EPS 16+
(repository ES5510-and-ES5505-code, `esp/klangerzeugung`, `docs/chords.md`, `docs/lofi-chords.md`)
rebuilt as a plain C++ synth: the same signal path (five oscillators for four notes, two
neighbouring waves blended, envelope, attack, low-pass gate), the same tables, controls and
variations. On the EPS the programs need the effect chip and an instrument that plays a silent
sample; here they play from the keys.

- **chords~** (CHORDS): the chord model of Plaits by Emilie Gillet (Mutable Instruments, MIT,
  `third_party/plaits/LICENSE`): eleven chords, inversions over five octaves faded into each other,
  WAVE from the divide-down organ to eight wavetable waves. Presets STRING MACHINE, ORGAN STAB,
  WAVE PLUCK, WHEEL MORPH.
- **lofichords~** (LOFI CHORDS): sixteen own, coarsely sampled waves, DETUNE, WOBBLE (the tape) and
  DUST (the hiss and crackle the EPS plays as a wavesample on bus 2). Presets DUB STAB, DUSTY PAD,
  GLASS PLUCK, BROKEN TAPE.

Different from the ESP programs: the rate is the host's (the chip runs at 29.76 kHz; its time
constants are converted, so nothing above 13 kHz is lost), bend (2 semitones) and the sustain pedal
work, the mod sources are WHEEL, PEDAL, XCTRL, PRESS, VEL, ENV (the own envelope instead of the EPS's
ENV 2) and RANDM. What the chip forces and is part of the sound stays: the wave sizes, notes above
3.3 kHz fade and from 4.7 kHz on are silent, one voice with the cut of a new key.

- `pd/chords_core.h`: the synth (header only, no Pd), used by the Pd objects and by epsp
- `pd/chords_tables.h`: the waves and DUST, written by `tools/gen_tables.py` from the ESP repository
- `pd/chords~.cpp`, `pd/lofichords~.cpp`: the Pd objects; messages and controls in their help patches
- `make` / `make mac-zig` / `make test` / `make gen` / `make tables ESP=<folder>`
- Mac: `bin/macos` (LIESMICH-chords.txt)

License: GPL-3.0-or-later (LICENSE); the Plaits parts MIT (third_party/plaits/LICENSE).
