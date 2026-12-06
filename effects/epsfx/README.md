# epsfx~

The effects of the Ensoniq EPS-16 PLUS as a Pd object of their own, for the Bela performance
tool: the 13 effects in the EPS ROM and every effect file (EFE type 24, also inside disk
images) in a library folder, on the ES5510 model of `eps~`
(`instruments/eps/pd/engine/es5510.*`, `eps_fx.*`, the 68000 core Musashi).

The ROM and the OS of your EPS must be in the library folder: the two ROM dumps (`*.u27`,
`*.u28`, or both as `eps16plus-rom.bin`) and the OS 1.30 (`eps16plus-os.efe` or the OS EFE as
it is). Nothing of Ensoniq is part of this repository.

```
[epsfx~ <library> <pairs>]   pairs 1 (default): stereo in (FX1); 2: FX1 and FX2
```

Inlets: FX1 L R (and FX2 L R); messages on the left. Outlets: L R, messages (effect, var /
param, source, asleep, status). Messages: `library`, `list`, `rom n`, `load n|name`,
`step ±1`, `var n`, `var step ±1`, `param k v`, `param127 k v`, `params`, `mix 0-127` (127 =
wet only, the default: a send effect), `bypass`, `idle`, `thread`, the mod sources `wheel
pedal xctrl pressure volume bend sustain`, `write <file>` (the effect as it is, EFE type 24),
`status`. See `pd/epsfx~-help.pd`: as in sverb~ the reference clap (`vrs23-clap.wav`) plays
through the effect every 2 s, with boxes for the effect, variation, mix, the mod sources and
the parameters p0-p7 (0-127, with the name and value the effect reports).

## Efficiency

- The 68000 runs only when an effect loads, a parameter changes and in the effect's control
  routine (77 Hz), never per sample.
- **idle 1** (default): the chip sleeps when the input has been silent for longer than its
  delay memory (+0.5 s) and its output has stood still for 0.5 s; the output holds its last
  value (no step), the first input sample wakes it. An effect that keeps sounding on its own
  never has a still output, so it never sleeps.
- **thread 1** (default with more than one core, the Bela Gem has four): the chip runs on a
  thread of its own, one block later. The audio thread only copies blocks: no locks, no
  system calls; a block the worker did not finish in time comes out silent (`status`
  counts them as overruns). Loads and parameter changes wait until the worker is idle.
- **ES5510** (shared with eps~): GPRs, serial ports and constants are one register file
  (an operand is one load), and the delay memory is only read where a later instruction uses
  the word (about half the reads of the ROM effects go). Bit for bit the same output on the
  13 ROM effects and the Waveboy effect files (checked locally).

## Build

`make` (this machine), `make mac-zig` (bin/macos), `make bela-gem` (../../build/bela-gem),
`make gen` (the help patch).

The effects are listed each once (the same block in several places: the first) and ordered by
how they use the buses FX1 / FX2, as in eps~ (`instruments/eps/pd/engine/eps_fxcat.h`, `FXCAT.TXT`
in the library): `rom k` still plays ROM effect k as the EPS numbers them.
