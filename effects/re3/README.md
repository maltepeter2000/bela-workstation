# re3~ – Roland RE-3 Space Echo für das Bela-Performance-System

Das Roland RE-3 (digitales Space Echo: SECHO-Bandecho-Modi, RECHO mit Hall) als Pd-Objekt für Mac und Bela
Gem. Die eigene Firmware 1.0.0 läuft auf Gearmulators Emulation (DigiSpace: 8097-CPU, MB87126, Wandler und
Analogteil – die Platine ist die Schwester des DEP-5). Engine und Pd-Seite teilt es mit dep5~ (`../dep5`).
Das ROM deines RE-3 wird zur Laufzeit gelesen, **nichts von Roland ist im Repo**.

```
[re3~ <ordner> <insert>]      ordner: wo das ROM liegt (Standard: der Ordner des Patches)
                              insert: Voreinstellung als Insert (balance 50) statt Send (100)
```

Regler: `mode` (SECHO-1, -2, -3, RECHO-1, -2), `warmth`, `echo`, `rate`, `intensity`, `reverb` (die fünf
Knöpfe als ADC-Wert ihres Potis 0–1023, angezeigt 0–99 wie am Gerät), `input`, `balance`. Werkspeicher
`memory 1-25` (5 je Modus). Protokoll und alle Messages wie dep5~, siehe `pd/re3~-help.pd`.

Das RE-3 hat kein SysEx: ein Moduswechsel ist ein Program Change, ein Knopf bewegt sich wie eine schnelle
Drehung am Gerät (ganzer Weg etwa 0,5 s) – so übernimmt es die Firmware.

## ROM und re3.nvram

`re3_combined_1.0.0.bin` oder das Abbild als eine 32-KiB-Datei bzw. die zwei 16-KiB-EPROMs unter beliebigem
Namen (MD5) in den Ordner des Patches. Beim ersten Boot läuft der Werks-Reset der Firmware (etwa 40 s
emulierte Zeit, auf dem Bela einige Sekunden), danach liegt das Batterie-RAM als `re3.nvram` neben dem ROM
und spätere Starts gehen von dort aus (6 s emuliert). `re3.nvram` löschen setzt zurück.

## Getestet

Mit Firmware 1.0.0 (die zwei EPROMs, MD5 wie in Gearmulator): erster Boot mit Werks-Reset 0,15 s, danach
aus `re3.nvram` 0,03 s (x86). Alle fünf Modi und die Werkspeicher klingen, die Knöpfe landen in der Firmware
auf den erwarteten Werten (REPEAT RATE 516 → Anzeige 50). CPU auf x86: 10 % eines Kerns – mehr als dep5~,
auf dem Gem grob 50–70 %; messen mit `rlfx-bench`.

## Bauen

`make`, `make mac-zig`, `make bela-gem`, `make gen` wie bei dep5~ (`include ../dep5/engine.mk`).
CPU und Lizenz (GPL-3.0): siehe `../dep5/README.md`.
