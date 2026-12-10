# se70~ – Boss SE-70 für den Mac

Der Boss SE-70 (1992, Super Effects Processor: 45 Algorithmen von Hall über Pitch Shifter und Vocoder bis zu
Gitarren- und Keyboard-Multis) als Pd-Objekt, **nur für den Mac**. Die eigene Firmware läuft auf Gearmulators
Emulation des Geräts (OL-3S: H8/510-CPU, CSP-DSP mit JIT, Wandler, Analog- und Verzerrerstufe). Das ROM deines
SE-70 wird zur Laufzeit gelesen, **nichts von Roland/Boss ist im Repo**.

```
[se70~ <ordner>]     ordner: wo das ROM liegt (Standard: der Ordner des Patches)
```

- Inlet 0: Audio links (oder mono) und Messages, Inlet 1: Audio rechts (nicht verbunden: mono), Inlet 2: Messages
- Outlet 0/1: Audio L/R, Outlet 2: `value <param> <0-127> <raw> <text>`, `display <titel> <text>`,
  `algo <n> <name>`, `preset <bank> <n> <name>`, `param …`, `entry …`, `dump se70 …`, `ready 1|0`, `status …`

## Bedienung

Die Parameter gehören zum aktuellen Algorithmus und haben die Namen des Gearmulator-Plugins, klein, ohne
Algorithmus-Präfix (`revtime`, `predelay`, `effectlevel`); kommt ein Name in einem Multi zweimal vor, steht der
Block davor (`reverb.level`, `chorus.rate`). `params` bzw. `print` listet sie mit Rohbereich und Anzeige.

- `<param> <0-127>`, `val <param> <roh>`, `p <n> <roh>`, `ctl <n> <0-127>`, `get <param>`
- `algo <1-45>` (Init-Record des Algorithmus aus der Firmware), `preset <1-100>` (Standard-Bank),
  `guitar <1-100>` (Gitarren-Bank), `step ±1`, `list`, `algos`
- `level <0-100>` (Master Level), `input <0-100>` (INPUT-Regler, 54 wie ausgeliefert)
- `dump` → `dump se70 <algorithmus> <rohwerte …>`; zurückgeschickt baut es den Patch aus dem Init-Record
  des Algorithmus und diesen Werten (skpreset in der Help speichert so 16 Slots)
- `bypass 0|1`, `library <ordner>`, `print`, `status` → `status <ready> <algo> <bypass> <jit>`

Ein Preset- oder Algorithmuswechsel programmiert den DSP neu (kurz stumm, Fahne bricht ab – wie am Gerät);
Parameter ändern sich ohne Unterbrechung. Direkt- und Effektanteil regelt der Algorithmus selbst
(`directlevel`, `effectlevel`).

## ROM

Das 512-KiB-Abbild des Firmware-EPROMs (IC29, 27C4001, Version 1.01 oder 1.03), beliebiger Name mit `.bin`, in
den Ordner des Patches. Bei jedem Start läuft der Werks-Reset der Firmware in einem eigenen Thread (15 s
emulierte Zeit, auf dem Mac etwa eine Sekunde); bis dahin geht der Eingang unverändert durch. Danach lädt das
Objekt Standard-Preset 1. Die Presets liest es aus demselben ROM.

## JIT und CPU

Mit JIT auf x86: rund 4 % eines Kerns (dep5~: 6–7 %), ohne JIT 18 %. Darf der Pd-Prozess keinen ausführbaren
Code erzeugen (App mit „hardened runtime“ ohne JIT-Entitlement), merkt se70~ das vor dem Start, meldet es im
Pd-Fenster und rechnet den DSP im Interpreter – auf dem Mac immer noch tragbar. `status` endet mit `jit 1|0`.

## Bauen

Die Gearmulator-Quellen liegen nicht im Repo (zu groß):

```
tools/fetch_gearmulator.sh   # Commit 2ab95b6 + Submodul dsp56300/asmjit nach third_party/gearmulator-src
make mac-zig                 # Universal-Binary (arm64 + x86_64), Help, Clap, skpreset nach bin/macos
make                         # für diesen Rechner nach pd/ (Linux oder Mac mit eigenem Compiler), zum Testen
make gen                     # Parametertabelle (tools/gen_params.py) und Help (tools/gen_help.py)
```

`tools/sources.txt` listet die 176 Gearmulator-Dateien (ol3sLib, synthLib, baseLib, hardwareLib, h8500, mc68k,
dsp56kBase, asmjit, rLib, libresample), gebaut als statische Bibliothek pro Architektur unter
`../../build/se70`. Für zig auf macOS ersetzt `third_party/compat` zwei Dinge: ein leeres `sys/syscall.h` und
`synthLib/hostAudioWorkgroup.cpp` (fragt CoreAudio nach der Workgroup eines Plugin-Hosts – für Pd ohne Belang).
`pd/se70_params.h` kommt aus den Parameterbeschreibungen des Plugins (`third_party/data`).

## Lizenz

Gearmulator ist GPL-3.0, damit auch se70~ (`SPDX-License-Identifier: GPL-3.0-or-later`). Die Quellen: dieses
Verzeichnis und Gearmulator 2ab95b6 (github.com/dsp56300/gearmulator).
