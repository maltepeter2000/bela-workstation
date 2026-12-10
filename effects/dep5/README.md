# dep5~ – Roland DEP-5 für das Bela-Performance-System

Der Roland DEP-5 (1986: Hall, Non-Linear, Delay, Chorus, EQ) als Pd-Objekt für Mac und Bela Gem. Nicht
nachgebaut, sondern emuliert: die eigene Firmware 1.6 läuft auf Gearmulators Emulation des Geräts
(CandyVerb: 8097-CPU, Reverb-Chip MB87126, Chorus-Chip MB654119, Wandler und Analogteil). Das ROM deines
DEP-5 wird zur Laufzeit gelesen, **nichts von Roland ist im Repo**.

```
[dep5~ <ordner> <insert>]     ordner: wo das ROM liegt (Standard: der Ordner des Patches)
                              insert: Voreinstellung als Insert (balance 50) statt Send (100)
```

- Inlet 0: Audio links (oder mono) und Messages, Inlet 1: Audio rechts (nicht verbunden: mono),
  Inlet 2: Messages
- Outlet 0/1: Audio L/R, Outlet 2: `value <control> <0-127> <raw> <text>`, `display <titel> <text>`,
  `dump dep5 …`, `memory <n> <name>`, `ready 1|0`, `asleep 1|0`, `status …`

Protokoll wie sverb~, vrs23~ und skandrums: `<control> <0-127>`, `val <control> <roh>` in den Schritten des
Geräts, `ctl`, `params`, `get`, `dump` (Rohwerte, verlustfrei), `defaults`, `send`, `insert`, `clear`,
`print`; dazu `memory 1-99` (Werkspeicher: 1–29 aus dem ROM, 30–99 aus Rolands Beispieltabelle), `step ±1`,
`list`, `library <ordner>`, `mono`, `bypass`, `idle`, `thread`, `status`. Alles steht in `pd/dep5~-help.pd`
(Referenz-Clap wie bei sverb~) und am Anfang von `pd/dep5~.cpp`.

## ROM

`dep5_combined_1.6.bin` oder Firmware 1.6 als eine 32-KiB-Datei oder als die zwei 16-KiB-EPROMs
(IC33 gerade, IC30 ungerade Bytes) unter beliebigem Namen – Gearmulator erkennt sie an der MD5. In den Ordner
des Patches legen (oder `[dep5~ roms]`). Der Branch `pd` ignoriert `*.bin`, `git pull` lässt es liegen.

## Ablauf

- Das Gerät bootet in einem eigenen Thread (2 s emulierte Zeit). Bis es bereit ist, geht der Direktanteil
  der Balance durch, dann `ready 1`. Es startet mit Werkspeicher 1.
- Ein Regler geht als SysEx (APR) des Geräts über den emulierten MIDI-Eingang an die Firmware, wie von einem
  Editor; was die Firmware begrenzt, kommt als `value` zurück.
- Ein neuer Speicher, Algorithmus oder Hall-Typ programmiert den Chip neu: der Effekt ist dann rund 0,35 s
  stumm, die Fahne bricht ab, danach baut sich der neue Klang auf – wie am Gerät. Zeiten, Pegel und EQ ändern
  sich ohne Unterbrechung.
- `thread 1` (Standard bei mehr als einem Kern): die Emulation rechnet auf einem eigenen Kern, einen Block
  später. Der Audio-Thread kopiert nur Blöcke; ein nicht rechtzeitig fertiger Block bleibt still
  (`status` zählt sie als Overruns).
- `idle 1` (Standard): stiller Eingang und seit 1 s stehender Ausgang → die Emulation schläft.

## CPU

Mit der echten Firmware 1.6 auf x86 (Xeon): 6 % eines Kerns, Boot 0,01 s (rlfx-bench, Clap alle 2 s).
Auf dem Gem gemessen (rlfx-bench): dep5 80 % eines Kerns (schlechtester Block 108 %), re3 77 % (105 %). Deshalb
läuft die Emulation mit einem Ring von 16 Blöcken, 6 Blöcke hinter dem Eingang, in einem normalen Thread. Gemessen ist das auf dem Gem
noch nicht: `make bench-gem` baut
`../../build/bela-gem/rlfx-bench`; auf dem Bela mit den ROMs `./rlfx-bench <rom-ordner>` zeigt Bootzeit und
Kernanteil von dep5~ und re3~.

## Bauen

```
make            # für diesen Rechner nach pd/
make mac-zig    # Universal-Binary, Help, Clap, skpreset nach bin/macos
make bela-gem   # aarch64, glibc 2.31 nach ../../build/bela-gem
make gen        # Werttexte (tools/gen_text.py) und Help (tools/gen_help.py)
make bench-gem  # das Messprogramm für den Gem
```

C++20. `engine.mk` (Engine-Quellen, Targets) und `pd/rlfx.h` (die Pd-Seite: Regler, Thread, Boot, Idle)
teilt sich dep5~ mit re3~ (`../re3`). Die Help kommt aus `tools/rlfx_help.py` (Layout wie sverb~).

## Lizenz

`third_party/gearmulator` ist GPL-3.0 (Auszug, siehe dessen README), damit auch dep5~ und re3~
(`SPDX-License-Identifier: GPL-3.0-or-later` in den Quellen). Wer die Binaries weitergibt, gibt die Quellen
mit – sie liegen hier im Repo.
