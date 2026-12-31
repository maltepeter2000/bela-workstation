# bela-workstation

A performance system for the Bela Gem Multi (`bela-multi.local`): several instruments and
effects in one rack patch, played from a Novation Launchkey with its display. Every
instrument is a Pure Data object that also runs on the desktop (Mac) with an editor and a
help patch.

## Layout

```
instruments/          one folder per instrument, each with its own history
  juno/               juno~    Roland Juno-60 / Juno-106 (from pico-vintage-synths)
  d50/                d50~     Roland D-50 (from pico-vintage-synths)
  poly800mk3/          poly800~  Korg Poly-800 II, own extended version (Poly800mk3)
  tx81z/              tx81zn~  Yamaha TX81Z, native engine; tx81z~ firmware emulation for
                               comparison (from tx81z-pd, branch native-engine)
  cz4/                cz4~     Casio CZ-1 as a full instrument; cz1~ the oscillator (from CZ4)
  syncussion/         syncussion~  drum synth after the Pearl Syncussion SY-1 (from Peter's ESP program)
  sophie/             sophie~  metallic percussion after digisophie (MIT), ESP program SOPHIE's controls
  chords/             chords~ lofichords~  one key = a chord (Peter's ESP programs CHORDS and LOFI CHORDS,
                               chord model of Plaits, MIT)
  eps/                eps~     Ensoniq EPS / EPS-16 PLUS / ASR-10 instruments from their own disk
                               images on an ES5505 model (instruments not included)
  m1/                 m1~      Korg M1, planned (no code yet)
effects/
  vrs23/              vrs23~   Dynacord VRS 23 echo / reverb, Pd vanilla
  sverb/              sverb~   Signalsmith reverb (FDN), send effect, mono or stereo in
  epsfx/              epsfx~   the EPS-16 PLUS effects (ROM and effect files) on their own,
                               with the ROM and OS of your EPS (not included)
  dep5/               dep5~    Roland DEP-5 reverb / delay / chorus: its firmware on Gearmulator's
                               emulation of the unit, with the ROM of your DEP-5 (not included);
                               the engine (third_party/gearmulator, GPL-3.0) and rlfx.h are shared
  re3/                re3~     Roland RE-3 Space Echo, the same way (the engine of dep5)
common/tools/         shared generators: ctlayer.py (controller layer), ctpads.py (pads and
                      their colours), ctnav.py (pad translator), lkdisplay.py (Launchkey
                      display), instobj.py (the instrument objects <x>.i~), helpdraw.py
                      (help patches), style.py (colours of help and editors), patchwriter.py
build/bela-gem/       make bela-gem: all instruments cross-built side by side (not in git)
rack/                 the rack: rack/gen_rack.py -> rack/bela/rack4 (juno, d50, cz4, poly800 in one
                      Bela patch, channels 1-4)
launchkey/            the controller: CC pages, pads, display; lkdisplay.pd
docs/                 instrument-contract.md: what every instrument provides, state, next steps
```

Every instrument folder has the same layout:

```
Makefile      make, make mac-zig, make bela-gem, make gen, make clean
pd/           the Pd package: external source, the instrument object <x>.i~.pd (external,
              editor, controller layer, pads, display, MIDI in one object: [<x>.i~ 1] ->
              [dac~]), help patch, controller layer <x>cc.pd, pads <x>pads.pd, editor -
              the folder to put on Pd's path
src/          engine code outside the Pd package (tx81z, cz4)
bin/macos/    the Mac package (universal, cross-built with make mac-zig)
bela/         Bela projects (_main.pd and its files; the externals are built into them)
tools/        generators (they import the shared pieces from common/tools)
tests/ docs/ third_party/
``` What is aligned and what is still open is in
[docs/instrument-contract.md](docs/instrument-contract.md).

## Using it: the branch `pd` and git pull

The branch `pd` is one flat folder with everything Pd needs, for the Mac (`.pd_darwin`) and
the Bela Gem (`.pd_linux`) side by side: externals, abstractions, help patches, editors,
presets, the effects. It is made from main by `make dist` and updated with `git pull`:

```
cd ~/Documents/Pd/externals            # Mac; Bela Gem: /root/Bela/projects/pd-externals
git clone -b pd --single-branch https://github.com/maltepeter2000/bela-workstation.git bela-workstation
cd bela-workstation && git pull         # later, to update
```

On the Mac add the folder once under Preferences -> Path. The Bela projects in
`instruments/*/bela` find it with `[declare -path ../pd-externals/bela-workstation]`; without
network on the Bela, `sh bela-sync.sh` in the folder copies it there from the Mac. User banks,
ROMs and nvram files are not in git (`.gitignore` of the branch), so `git pull` never touches
them. Objects look for them beside the patch that uses them.

## Building

The same targets in every instrument folder (`instruments/<name>`), or for all of them from the
top (`make <target>` here):

| | |
|---|---|
| `make` | build for this machine into `pd/` (Pd's `m_pd.h`: one is in each `third_party/pd`; juno and d50 take `PDINCLUDEDIR=…`, the others `PDINCLUDE=…`) |
| `make mac-zig` | universal macOS binaries (arm64 + x86_64) and the patches into `bin/macos` |
| `make bela-gem` | cross-built for the Bela Gem (aarch64, glibc 2.31) into `build/bela-gem/`, all instruments side by side |
| `make gen` | the generated files: parameter header, controller layer, pads, editor, help, Bela patches |
| `make dist` (top only) | the branch `pd` from all of it (`make dist-push` pushes it) |
| `make clean` | |

The cross builds need zig (`pip install ziglang`) and llvm-lipo. On the board itself a plain
`make` works too (tx81z: `bela/build_on_bela.sh`). The first Bela (armv7) still has its own
targets in poly800 and cz4 (`bela`, `bela-zig`).

All five build and load in Pd 0.54 on Linux, and the seven Gem binaries build without
errors and need only the board's libc (checked 20 Nov 2026; not yet run on the Gem).

`d50~` needs `d50_pcm.bin` made from your own D-50 ROMs (`tools/make_d50_data.py`),
`tx81zn~` the TX81Z firmware image `tx81z-v1.6.bin`. Neither is in the repository.

## History

The instruments were moved here with their full commit history on 20 Nov 2026:

| Folder | Source | Branch, commit |
|---|---|---|
| `instruments/tx81z` | maltepeter2000/tx81z-pd | native-engine, 220f710 (contains main and controller-layer) |
| `instruments/poly800mk3` | maltepeter2000/Poly800mk3 | main, 8640362 |
| `instruments/cz4` | maltepeter2000/CZ4 | main, 72c9f00 |
| `instruments/juno`, `instruments/d50` | maltepeter2000/pico-vintage-synths | main, 7a916f8 |
| `effects/vrs23` | vrs23-pd.zip, 1 Nov 2026 | (not in a repository before) |
| `effects/sverb` | new, 23 Nov 2026 (reverb from Signalsmith-Audio/basics, MIT) | |
| `effects/epsfx` | new, 2 Dec 2026 (the effect engine of `instruments/eps`) | |

`git log --follow <file>` shows a file's history across the move. `m1~` stays in
pico-vintage-synths.
