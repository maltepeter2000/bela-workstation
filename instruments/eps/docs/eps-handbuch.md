# eps\~ – Befehle und Benutzerhandbuch

Stand: 2026-12-06. Export des Dokuments „eps~ – Befehle und Benutzerhandbuch“ (Claude Docs).

## Teil 1: Alle Befehle nach Klassen

eps\~ ordnet seine Befehle in zwölf Klassen. Die Klassen folgen den COMMAND-Seiten des EPS-16 PLUS; eps\~-eigene Befehle sind mit \* markiert. Am Launchkey erreichst du die Befehle einer Klasse mit **CMD** nach dem Bereichspad, gewählt mit Encoder 1, ausgeführt mit **CMD zweimal**.

| Klasse | Erreichbar über | Befehle |
| --- | --- | --- |
| Instrument | CMD nach INST | SAVE INST, DELETE INST, SAVE BANK, DEL INST FX |
| Layer | CMD nach LAYER | NEW LAYER, COPY LAYER, DELETE LAYER |
| Wave | CMD nach WAVE | NEW WS, COPY WS, DELETE WS, TRUNCATE, CROSSFADE, REVERSE XFADE, ENSEMBLE XFADE, BOWTIE XFADE, BIDIR XFADE, LOOP LONGER, SYNTH LOOP, CONVERT RATE, COPY PARAMS, MAKE TRANSWAVE\* |
| Pitch | CMD nach PITCH | EDIT PITCH TABLE, COPY PITCH TABLE, DELETE PITCH TABLE, EXTRAPOLATE TABLE, MAKE EQUAL\*, MAKE SCALE\*, LOAD SCALA\*, RESTORE TABLE\* |
| Amp | CMD nach AMP | NORMALIZE, VOLUME SMOOTH, MIX, MERGE, SPLICE, FADE IN, FADE OUT |
| LFO (Sampledaten) | CMD nach LFO | CLEAR DATA, COPY DATA, REPLICATE DATA, REVERSE DATA, INVERT DATA, ADD DATA, SCALE DATA |
| Hüllkurve | CMD nach ENV1–3 | TEMPLATE (14 EPS-Templates + 12 eigene\*), RESTORE ENV\*, COPY ENV, PASTE ENV |
| Effekt | FX EDIT, dann FX CMD | LOAD EFFECT, COPY TO BANK, COPY TO INST, SAVE BANK EFFECT, DELETE INST EFFECT |
| Sampling | SMPL | NEW SAMPLE, NEW CHOP\*, REPLACE CHOP\*, REPLACE WS, ROOT KEY |
| Library und Speichern | PLAY-Pads | OPEN, EXIT, > / <, SAVE, SAVE BANK (SEL + SAVE), DELETE (SEL + OPEN), INIT |
| Tracks | PLAY-Pads, Seite E1T | TRK>, \<TRK, Track-Einstellungen |
| Spielen | PLAY-Pads | PAT>, PAT< (Patch Select) |

Nach jedem Wave-, Amp-, LFO- und Layer-Befehl fragt eps\~ wie das EPS **KEEP = OLD NEW**: Encoder 1 schaltet zwischen alt und neu, CMD behält. Hüllkurven- und Pitch-Table-Befehle haben stattdessen RESTORE (Tausch mit dem vorherigen Stand).

## Teil 2: Benutzerhandbuch

### Was eps\~ ist

eps\~ spielt Instrumente des Ensoniq EPS-16 PLUS so, wie das Original sie spielt: Layer, Wavesamples, drei Hüllkurven, zwei Filter, LFO, Modulation, alle Wave-Mod-Arten bis Transwave, Pitch Tables und den Effekt des Instruments. Gespeichert wird immer im Ensoniq-Format, das EPS lädt die Dateien.

- **eps.i\~** ist das fertige Instrument: Editor im Fenster, Launchkey, MIDI. Argumente: MIDI-Kanal, Pad-Kanal (Standard 10), Library-Ordner.
- **eps\~** ist das nackte External für eigene Patches; alles geht über Messages (siehe Hilfe-Patch).

### Die Library

Die Library ist ein Ordner mit Disketten- und Festplatten-Images (IMG, HFE nur lesend, GKH, EDE, EDA) und EFE-Dateien, auch in Unterordnern.

| Datei im Library-Ordner | Wozu |
| --- | --- |
| `eps16plus-rom.bin` oder `*.u27` + `*.u28` | ROM: Effekte und Hüllkurven-Templates des EPS |
| `eps16plus-os.efe` oder die OS-EFE | Betriebssystem: nötig für die Effekte |
| Ordner `SCALES` | Scala-Dateien (.scl, .kbm) für LOAD SCALA |

Ohne ROM und OS spielt eps\~ alle Instrumente, nur ohne Effekt und ohne die 14 EPS-Templates. Auf dem Bela liegt die Library unter `/root/eps-lib` (im `_main.pd` eingetragen).

### Der Launchkey in zwei Modi

Pad 16 unten rechts heißt **MODE** und wechselt zwischen PLAY (blau) und EDIT (lila). Das Display zeigt oben klein, wo du bist (Seite, Layer, Wavesample), darunter zwei große Zeilen mit dem Wert; die gewählte Option ist unterstrichen. Encoder n wirkt immer auf Zelle n der gezeigten Seite.

Die Pads sind von Pad 1 (oben links) bis Pad 16 (unten rechts) gezählt: Pad 1–8 ist die obere Reihe, Pad 9–16 die untere.

| Pad | PLAY | EDIT |
| --- | --- | --- |
| Pad 1 | > | INST |
| Pad 2 | TRK> | LAYER |
| Pad 3 | INIT | WAVE |
| Pad 4 | PAT> | PITCH |
| Pad 5 | – | FILTER |
| Pad 6 | SMPL | AMP |
| Pad 7 | OPEN | LFO |
| Pad 8 | – | ENV1 |
| Pad 9 | < | ENV2 |
| Pad 10 | \<TRK | ENV3 |
| Pad 11 | SAVE | L> |
| Pad 12 | PAT< | FX |
| Pad 13 | SEL | FX EDIT |
| Pad 14 | – | CMD |
| Pad 15 | EXIT | SMPL |
| Pad 16 | MODE | MODE |

### PLAY: Laden, Spielen, Tracks

Im PLAY-Modus wählst du Instrumente, spielst sie und drehst an den wichtigsten Klangreglern.

| Pad | Name | Funktion |
| --- | --- | --- |
| Pad 1 / Pad 9 | > / < | nächster / vorheriger Eintrag im Ordner; ein Instrument lädt sofort |
| Pad 7 | OPEN | Ordner oder Image öffnen, Instrument laden |
| Pad 15 | EXIT | eine Ebene höher (oben: die Library) |
| Pad 2 / Pad 10 | TRK> / \<TRK | nächster / vorheriger Track |
| Pad 4 / Pad 12 | PAT> / PAT< | Patch Select 00, 0\*, \*0, \*\* (welche Layer klingen) |
| Pad 3 | INIT | zweimal: neues leeres Instrument mit einem Layer |
| Pad 6 | SMPL | Sampling starten (siehe Sampling) |
| Pad 11 | SAVE | SAVE TO?: Ordner mit > < OPEN EXIT wählen, SAVE nochmal: NAME?, SAVE speichert (siehe „Speichern, Bänke, Bela“) |
| Pad 13 | SEL | gehalten: SEL + SAVE speichert die Bank, SEL + OPEN fragt DELETE? (SEL = ja) |
| Pad 16 | MODE | nach EDIT |

**Encoder:** CC-Seite 1 ist P1 PERFORM, CC-Seite 2 ist P2 PLAY. Alle Regler sind Offsets über dem gespeicherten Instrument, 0 spielt es wie gespeichert. Beim Speichern werden sie ins Instrument geschrieben und auf 0 gesetzt.

| Seite | Encoder 1–8 |
| --- | --- |
| P1 PERFORM | CUTOFF, CUTOFF 2, F ATTACK, F DECAY, F RELEASE, A ATTACK, A DECAY, A RELEASE |
| P2 PLAY | VOLUME, TRANSPOSE, WAVE POS (Transwave-Position), FILTER ENV, FX MIX |

**Tracks:** eps\~ hat acht Tracks, jeder mit eigenem Instrument und MIDI-Kanal. Die Einstellungen stehen in EDIT auf Seite E1T TRACK (INST zweimal drücken): TRACK, MIDI CHAN, VOLUME, PAN, OUTPUT und EFFECT an/aus. OUTPUT wählt die Busse des Instruments (WS BUS, FX1, FX2, DRY, AUX) oder ein DAC-Paar: auf dem Bela AUX 1–4 = DAC 3-4 bis 9-10.

### EDIT: Bereiche und Einstellungen

In EDIT änderst du das geladene Instrument selbst. Ein Bereichspad zeigt seine erste Seite, nochmal gedrückt die nächste, nach der letzten HOME. Der gewählte Bereich pulsiert.

- **HOME (E0):** Name des Instruments, darüber Layer und Wavesample; Encoder 1 wählt das Wavesample. EDIT beginnt hier.
- **Follow:** Eine gespielte Taste wählt ihr Wavesample; alle WS-Seiten zeigen dann dessen Werte.
- **L>** (Pad 11) springt zum nächsten Layer.
- **ENV1, ENV2, ENV3** wählen die Hüllkurve (Pitch, Filter, Amp) und blättern durch ihre drei Seiten.

| Pad | Seite | Encoder 1–8 |
| --- | --- | --- |
| INST | E1 INST | TRANSPOSE, KEY LOW, KEY HIGH, PRESSURE, PATCH MODE, MIDI PROG, MIDI OUT, XCTRL CC |
|  | E1T TRACK | TRACK, MIDI CHAN, VOLUME, PAN, OUTPUT, EFFECT |
| LAYER | E2 LAYER | VEL LOW, VEL HIGH, GLIDE MODE, GLIDE TIME, DELAY, DELAY VEL, RESTRIKE, LEGATO |
|  | E3 PATCHES | IN 00, IN 0\*, IN \*0, IN \*\*, KEY UP, STEREO LNK, PITCH TBL |
| WAVE | E4 WAVE | SMP START, START FINE, SMP END, END FINE, LOOP START, LSTRT FINE, LOOP END, LEND FINE |
|  | E5 LOOP | LOOP MODE, LOOP POS, LPOS FINE, AUTO LOOP, WS KEY LOW, WS KEY HI |
|  | E6 WAVE MOD | WAVE SRC, WAVE AMT, WAVE TYPE, WAVE RANGE |
| PITCH | E7 PITCH | ROOT KEY, FINE TUNE, BEND RANGE, ENV1>PITCH, LFO>PITCH, PITCH SRC, PITCH AMT, RANDOM |
|  | E8 PITCH TBL | TABLE, TABLE KEY, SEMITONE, TABLE FINE |
| FILTER | E9 FILTER | FILT MODE, CUTOFF 1, KEY 1, ENV 1, CUTOFF 2, KEY 2, ENV 2 |
|  | E10 FILT MOD | F1 SOURCE, F1 AMOUNT, F2 SOURCE, F2 AMOUNT |
| AMP | E11 AMP | WS VOLUME, PAN, BOOST, AMP SRC, AMP AMT, PAN SRC, PAN AMT, OUT BUS |
|  | E12 XFADE | XFADE A–D, XFADE ON |
| LFO | E13 LFO | LFO WAVE, LFO SPEED, LFO DEPTH, LFO DELAY, LFO MODE, RATE SRC, RATE AMT, RAND FREQ |
|  | E14 LFO DEPTH | DEPTH SRC, DEPTH AMT |
| ENV1–3 | E15 ENV | TIME 1–4, LEVEL 1–4 (hart) |
|  | E16 RELEASE | RELEASE 1, RELEASE 2, LEVEL 0, REL LEVEL, ENV MODE, SOFT CURVE, PASTE ENV, COPY ENV |
|  | E17 SOFT | L0–L4 SOFT, ATTACK VEL, KEY SCALE, VEL SWITCH |

**Was einige Einstellungen bedeuten:**

- **PATCH MODE und IN 00 … IN \*\*:** Jeder Layer klingt in den Patches, in denen er eingeschaltet ist; PAT> / PAT< wählen den Patch. KEY UP: der Layer klingt beim Loslassen.
- **LOOP MODE:** fwd (ohne Loop), bwd, loop, bidir, untilrel (Loop bis zum Loslassen).
- **WAVE TYPE:** off, looppos, start, start+lp, loopstrt, loopend, lpstrt-x (Loop wächst nach vorn, klingt wie Hard Sync), transwav (springt in ganzen Wellen). WAVE RANGE gilt für alle außer transwav.
- **PITCH TBL / TABLE:** STAND (normal), NO PITCH (jede Taste spielt C4), TABLE 1–8. Auf E8 ist die gespielte Taste die TABLE KEY; SEMITONE und TABLE FINE stellen ihre Tonhöhe ein.
- **Pegel soft/hard:** Jeder Hüllkurvenpunkt hat einen Wert für leises und für lautes Spiel; eps\~ blendet nach der Velocity dazwischen.
- **ENV MODE:** normal, cycle (läuft ganz durch, auch wenn du loslässt), repeat (beginnt von vorn, solange die Taste gehalten wird).
- **RELEASE 1 / REL LEVEL / RELEASE 2:** zweistufiges Release: erst um REL LEVEL in RELEASE 1, dann in RELEASE 2 auf null.

### Befehle (CMD)

Drücke zuerst ein Bereichspad, dann **CMD**: das Bereichspad blinkt, Seite E19 COMMAND zeigt die Befehle dieses Bereichs. Encoder 1 wählt den Befehl, die übrigen Encoder seine Einstellungen, **CMD zweimal** führt aus. Danach wählt Encoder 1 OLD oder NEW zum Vergleichen; CMD (grün) behält das Ergebnis, jede andere Aktion behält, was gerade klingt.

**Einstellungen auf E19** (nur die für den Befehl passenden sind sichtbar): RANGE (welcher Teil: Sample, Loop, Start bis Loop, Loop bis Ende), DEPTH (Crossfade-Tiefe 3,0–6,0 dB), FADE ZONE (% des Loops), SCALE STRT / SCALE END (Faktor am Anfang und Ende, %), NEW RATE (Samplerate; bei MIX, MERGE, SPLICE die BALANCE), OPTION (je nach Befehl Ziel-WS, Ziel-Layer, mit/ohne Daten oder Glättung).

**Instrument**

- SAVE INST: speichert das Instrument (wie SAVE in PLAY).
- DELETE INST: löscht die Instrumentdatei.
- SAVE BANK: speichert die Bank aller Tracks.
- DEL INST FX: entfernt den Effekt aus dem Instrument (es nimmt dann den Bank-Effekt).
- AUTO SAMPLE und AUTO SMPL SETUP (epsp): sampeln ein Plugin oder ein externes Instrument selbständig in ein neues Instrument, siehe [Plugins und externe Instrumente sampeln](#plugins-und-externe-instrumente-sampeln-epsp).

**Layer**

- NEW LAYER, DELETE LAYER: Layer anlegen oder löschen.
- COPY LAYER: kopiert den Layer, OPTION wählt mit oder ohne Sampledaten.

**Wave** (das gewählte Wavesample)

- NEW WS, DELETE WS: Wavesample anlegen oder löschen. COPY WS: in einen Layer (OPTION), nur Parameter oder mit Daten.
- TRUNCATE: schneidet alles vor dem Start und nach dem Ende ab.
- CROSSFADE, REVERSE XFADE, ENSEMBLE XFADE, BOWTIE XFADE, BIDIR XFADE: glätten den Loop-Übergang auf verschiedene Art (FADE ZONE, DEPTH).
- LOOP LONGER: verlängert den Loop. SYNTH LOOP: rechnet einen synthetischen Loop.
- CONVERT RATE: neue Samplerate (NEW RATE), die Tonhöhe bleibt.
- COPY PARAMS: übernimmt die Parameter eines anderen WS (OPTION).
- **MAKE TRANSWAVE\*:** macht aus dem WS eine Transwave, die Wave Mod läuft danach vom WHEEL. Encoder 2 TW MODE: RAW (echte Schwingungen aus dem Sample), SPECTRAL (per FFT geglättet) oder MORPH (bis zu fünf Single Cycles werden ineinander gerechnet; CMD fragt SELECT WS 1–5, Encoder 1 wählt, CMD fügt hinzu, beim fünften oder mit CMD zweimal wird gerechnet). Encoder 3 TW WAVES 8–64, Encoder 4 WAVE LEN 128 / 256 / 512 Samples. Die Welle wechselt immer am Ende der laufenden Welle, ohne Klick.

**Amp** (die Sampledaten)

- NORMALIZE: auf volle Lautstärke. VOLUME SMOOTH: gleicht Lautstärkeschwankungen aus (OPTION: fein bis grob).
- FADE IN, FADE OUT: über RANGE.
- MIX, MERGE, SPLICE: mit einem anderen WS (OPTION) mischen, überblenden oder anhängen; BALANCE gewichtet.

**LFO** (die Sampledaten im RANGE)

- CLEAR DATA (Stille), REVERSE DATA (rückwärts), INVERT DATA (Phase drehen).
- SCALE DATA: Lautstärke von SCALE STRT nach SCALE END.
- COPY DATA, ADD DATA, REPLICATE DATA: Daten aus einem anderen WS kopieren, dazumischen oder wiederholen.

**Hüllkurve** (CMD nach ENV1–3, die gewählte Hüllkurve des gewählten WS)

- TEMPLATE: Encoder 2 wählt die Vorlage, CMD zweimal setzt sie ein. Zuerst die 14 des EPS aus dem ROM (FULL ON, ALL ZEROS, FULL VELRANGE, SLOW STRING, PIANO DECAY, PERCUSSION, RAMP UP, RAMP DOWN, SHORT BLIP, BRASS FILTER, REPEAT TRIANG, REPEAT RAMP, WIND PITCH, REVERB), dann eigene\*: PLUCK FILTER, DOUBLE HIT, SWELL DIP, DELAY SWELL, REVERSE, STEP GATE, WOBBLE, TW CYCLE und zufällige RND SOFT, RND FAST, RND REPEAT, RND DRIFT (jedes Ausführen würfelt neu).
- RESTORE ENV\*: tauscht mit der Hüllkurve von vorher; nochmal = wieder die neue.
- COPY ENV, PASTE ENV: Hüllkurve merken und in ein anderes WS oder eine andere Hüllkurve einsetzen.

**Pitch Tables** (CMD nach PITCH, die Tabelle des gewählten Layers)

Eine Pitch Table legt fest, welche Tonhöhe jede Taste spielt, auf 1/64 Halbton genau. Ein Instrument hat bis zu acht; jeder Layer wählt STAND, NO PITCH oder TABLE 1–8.

- EDIT PITCH TABLE: nimmt die Tabelle des Layers oder legt eine neue an und zeigt Seite E23 („KEY C4 = C4 0C“). Die gespielte Taste wird Quelltaste und klingt sofort neu. Encoder 2 PLAYBACK: die Note, Encoder 3 FINE CENTS: fein. Ein anderes Bereichspad beendet.
- COPY PITCH TABLE: in das Instrument eines anderen Tracks (Encoder 2 TO TRACK).
- DELETE PITCH TABLE: der Layer spielt wieder STAND.
- EXTRAPOLATE TABLE: die Tasten SOURCE LO bis SOURCE HI (Encoder 2, 3) sind das Muster; HI liegt eine Periode über LO, der Rest der Tastatur wiederholt es.
- **MAKE EQUAL\*:** gleiche Stufen. Encoder 2 STEPS (1–88, üblich 12), 3 INTERVAL (das geteilte Intervall, üblich 2/1 Oktave; 13 Stufen auf 3/1 ergeben Bohlen-Pierce), 4 ROOT KEY (behält seine Tonhöhe).
- **MAKE SCALE\*:** eine Skala aus Intervallen über dem Grundton. Encoder 2 DEGREES (1–24), 3 DEGREE (die Stufe), 4 DEG INTERV (ihr Intervall), 5 ROOT KEY. Die letzte Stufe ist die Periode. Voreingestellt: reine 12-Ton-Stimmung.
- **LOAD SCALA\*:** Encoder 2 SCALA FILE aus dem Ordner SCALES, 3 ROOT KEY. Eine .kbm mit gleichem Namen daneben legt Tastenbelegung und Referenzfrequenz fest.
- **RESTORE TABLE\*:** die Tabellen vor der letzten Änderung; nochmal = wieder vor.

Die Intervalle stammen aus der Intervall-Namensliste von Huygens-Fokker, die Scala verwendet: 52 Einträge vom pythagoreischen Komma bis 4/1, angezeigt mit Verhältnis und Namen. Jede Taste spielt eine Stufe: eine 7-stufige Skala belegt 7 Tasten pro Periode, schwarze eingeschlossen.

### Sampling

Gesampelt wird mit dem Pad **SMPL**, Schritt für Schritt wie am EPS. Jedes andere Pad bricht ab.

1. **SMPL:** INTO LAYER? – Encoder 1 wählt den Layer oder NEW LAYER.
2. **SMPL:** NEW SAMPLE? – Encoder 1 wählt NEW SAMPLE, NEW CHOP, REPLACE CHOP oder REPLACE WS k.
3. **SMPL:** Pegelanzeige mit den Einstellungen der Seite E18 (Stern = Schwelle).
4. **SMPL:** Aufnahme, sie beginnt an der Schwelle.
5. **SMPL:** Stopp, dann ROOT KEY?: Die nächste gespielte Taste ist der Grundton und klingt nicht; SMPL steht für C3.

Ein neues Wavesample bekommt wie am EPS die Tasten A0 bis C8. REPLACE WS behält Tasten und Parameter und, wenn er passt, den Loop.

**CHOP\*:** NEW CHOP schneidet die Aufnahme an den Transienten. Ab dem Grundton liegt auf jedem Halbton das nächste Stück, alle aus demselben Sample mit eigenem Start und Ende. REPLACE CHOP löscht vorher die Stücke im Layer.

| Seite E18 | Bedeutung |
| --- | --- |
| RATE | 44,6 bis 11,2 kHz (die sieben Raten des EPS) |
| THRESHOLD | Pegel, ab dem die Aufnahme beginnt (OFF = sofort) |
| PRE TRIG | Millisekunden vor der Schwelle, die mit aufgenommen werden |
| INPUT | Audioeingang von eps.i\~ (Inlet, In 1, In 2, In 1+2) oder RESAMPLE\*: der eigene Main Out, L+R als Mono, alle Tracks samt Effekt (ohne Monitor, sonst gäbe es Rückkopplung) |
| CHOP SENS | 1 (nur große Anstiege) bis 10 (auch kleine) |
| CHOP LIMIT | höchste Zahl der Stücke, 2 bis 32 |
| MONITOR | Eingang hören, an / aus |
| IN FILTER | Eingangsfilter gegen Aliasing an (Standard) oder aus (Aliasing gewollt, klingt bei niedriger Rate rauer) |

Ein gedrehter Wert bleibt bis zum nächsten SMPL im Display stehen. Der Speicher fasst wie am EPS 1024K Wörter samt Instrument.

### epsp: die Performance-Version

**epsp.i\~** ist eps.i\~ mit 16 Tracks und Plugins: `[epsp.i~ <Kanal> <Pad-Kanal> <Library>]`. Tracks 1–8 sind die EPS-Bank, Tracks 9–16 halten EPS-Instrumente oder Plugins (juno, tx81z, poly800, syncussion, sophie, chords, lofichords). Ein Plugin wird erst erzeugt, wenn es geladen wird; nur was spielt, kostet CPU.

**TRACK MODE** ist die PLAY-Ebene von epsp. TRK> und \<TRK (Pad 2 / Pad 10) wählen den Track 1–16, der lädt, auf den Tasten spielt und bearbeitet wird; die Tasten Track < / Track > des Launchkey tun dasselbe (CC 103 / 102 auf Kanal 16, am Mini Shift + Up / Down, noch nicht an der Hardware geprüft). Das Display zeigt TRK n und das Instrument.

| CC-Seite | Encoder 1–8 |
| --- | --- |
| 1: T1 TRACK | VOLUME, PAN, FX1 SEND, FX2 SEND, MIDI IN, MIDI OUT, –, OUTPUT |
| 2: P1 PERFORM | wie bei eps\~ |
| 3: P2 PLAY | wie bei eps\~ |

- **FX1 / FX2 SEND:** schickt den ganzen Track zusätzlich zu seinem Ausgang in Bus 1 bzw. 2 des Effekts, z. B. Ausgang DRY und die Sends auf.
- **MIDI OUT:** der Kanal, auf dem der Track weitergibt, was er empfängt (Noten, Controller), z. B. an ein echtes Gerät.
- **OUTPUT:** WS BUS, FX1, FX2, DRY, AUX oder ein DAC-Paar wie auf der Seite E1T.
- **Gespeichert:** Pan und Ausgang mit der Bank (Ausgang als BUS1–3 bzw. AUX wie am EPS; ein Track mit Sends bekommt den Bus des größeren Sends), Volume, Sends und MIDI OUT mit der Performance.

### Plugins

Plugins liegen im Browser im Ordner **PLUGINS** ganz oben in der Library (kein Ordner auf der Platte): JUNO, TX81Z, POLY800, SYNCUSSION, SOPHIE. OPEN auf einem Plugin setzt es auf den gewählten Track (nur 9–16) und zeigt seine Presets; > < spielen ein Preset sofort, EXIT geht zurück. Ein EPS-Instrument, das auf denselben Track geladen wird, ersetzt das Plugin.

| Plugin | Presets | User-Plätze | User-Bank |
| --- | --- | --- | --- |
| juno | Werkspresets mit Namen | USER 11–78 | junouser-bank.syx |
| tx81z | A01–D32 (ROM), I01–I32 (Battery-RAM) | USER 01–64 | txuser-bank.syx |
| poly800 | Programme 11–88 | USER 01–64 | p8user-bank.txt |
| syncussion | DISCO TOMS, KICK AND NOISE, THIN METAL, LASER | – | – |
| sophie | FUSE, BOOM, PIPE, SHARD | – | – |
| chords | STRING MACHINE, ORGAN STAB, WAVE PLUCK, WHEEL MORPH | – | – |
| lofichords (LOFI CHORDS) | DUB STAB, DUSTY PAD, GLASS PLUCK, BROKEN TAPE | – | – |

syncussion und sophie sind die beiden Trommeln der ESP-Programme SYNCUSSION und SOPHIE, hier als Instrumente, die von den Tasten spielen (instruments/syncussion, instruments/sophie; auch als Pd-Objekte syncussion\~ und sophie\~). syncussion: zwei Kanäle nach dem Pearl Syncussion SY-1; KEYS teilt die Tasten (SPLIT AT C4: Kanal 1 unter C4, Kanal 2 ab C4; BOTH; TWO VOICES: abwechselnd). sophie: metallische Perkussion nach digisophie (MIT), bis zu 6 Stimmen, Note-Off für SUSTAIN / RELEASE. Ihr Klang wird mit der Session gespeichert (Preset und was gedreht wurde), eine User-Bank haben sie noch nicht.

chords und lofichords (im Browser PLUGINS/CHORDS und PLUGINS/LOFI CHORDS) sind die ESP-Programme CHORDS und LOFI CHORDS (instruments/chords; Pd-Objekte chords\~ und lofichords\~): eine Taste spielt einen Akkord aus vier Tönen, nach dem Akkordmodell von Plaits (Emilie Gillet, MIT). Eine Stimme wie ein Sampler: eine neue Taste schneidet den alten Akkord knackfrei ab. CHORD wählt den Akkord, INVERSION die Umkehrung (51 = Grundstellung), WAVE die Welle (CHORDS: Orgel bis Wavetable; LOFI CHORDS: 16 grob gesampelte Wellen), LPG COLOR schließt mit der Hüllkurve einen Tiefpass. LOFI CHORDS hat DETUNE, WOBBLE (Band-Leiern) und DUST (Rauschen und Knistern mit der Taste, 0 = aus) statt VELOCITY und TRANSPOSE. Die Mod-Quellen (CHORD SRC, INVERS SRC, WAVE SRC) sind WHEEL, PEDAL, XCTRL, PRESS, VEL, ENV (die eigene Hüllkurve) und RANDM; die Mengen 64 = keine. Klang mit der Session gespeichert, keine User-Bank.

Die User-Bänke liegen im Projektordner, also im Ordner des Patches, der epsp.i\~ enthält – wie bei den Instrumenten für sich (juno.i\~, tx81zn.i\~, poly800.i\~), mit denselben Dateinamen. epsp liest die Datei, wenn das Plugin erzeugt wird; SAVE schreibt sie, das erste SAVE legt sie an.

**Speichern auf einem Plugin-Track:** SAVE, bei SAVE TO? im Plugin-Ordner den User-Platz wählen (> < spielen dabei nichts ab), SAVE: NAME? (siehe „Speichern, Bänke, Bela“), SAVE speichert dorthin. Ohne Wahl im Browser: der Platz, der gerade spielt, sonst der erste ohne Namen. Die Namen stehen in einer eigenen Datei neben der Bank (`junouser-names.txt`, `txuser-names.txt`, `p8user-names.txt`, je Zeile `<Platz> <NAME>`); der Browser zeigt einen benannten Platz als `12 NAME`. Beim tx81z kommt der Name (10 Zeichen) auch in die Stimme.

Der Track zeigt Plugin und Preset (TRK 10 JUNO STRINGS 2). Ein Plugin-Track hat Volume, Pan, die Sends und den ESP-Effekt wie jeder Track; WS BUS und DRY legen das Plugin auf DRY, FX1, FX2 und AUX auf diesen Bus, Effekt aus auf AUX.

**EDIT auf einem Plugin-Track** (MODE): Die Pads 1–n wählen die Reihen des Plugins, wie in seinem Editor; die Encoder 1–8 stellen deren Parameter, das Display zeigt den Wert so, wie das Plugin ihn meldet. Pad 15 CMD: INIT (zweimal drücken; juno, tx81z). Pad 16 MODE: zurück in den TRACK MODE.

| Plugin | Reihen (Pad 1 …) |
| --- | --- |
| juno | PERFORM, DCO, ENV / VCA, LFO / VCF, SETUP, VOICES |
| tx81z | PERFORM (Makros, mod A = Obertongehalt), LEVEL / WAVE, COARSE / FINE, LFO / ATTACK, DECAY 1 / D1 LEVEL, VOICE / VELOCITY, DECAY 2 / RELEASE, LFO+ / RATE SCALE, FIXED / LEVEL SCALE, DETUNE / AM, EG SHIFT / BIAS, MOD / WHEEL |
| poly800 | PLAY, FILTER, OSC, WALSH-RING, SYNC-XMOD, MG, DELAY-EQ, PLAY MODE, MORE |
| syncussion | CHANNEL 1, CHANNEL 2 (MODE, TUNE, DECAY, WIDTH, SWEEP, SPEED, LFO DEPTH, LEVEL), COMMON (KEYS, LFO WAVE, LFO RATE, SPREAD, VOLUME) |
| sophie | SOUND (MODEL, METAL, COLOR, FEEDBACK, FOLD, SWEEP, TRANSPOSE, LEVEL), ENVELOPE (DECAY, SUSTAIN, RELEASE, VEL>LEVEL, VOICES) |
| chords | CHORD (CHORD, INVERSION, WAVE, SPREAD, LPG COLOR, LEVEL, VELOCITY, TRANSPOSE), ENVELOPE (ATTACK, DECAY, SUSTAIN, RELEASE), MOD (CHORD SRC, CHORD MOD, INVERS SRC, INVERS MOD, WAVE SRC, WAVE MOD) |
| lofichords | CHORD (CHORD, INVERSION, WAVE, SPREAD, LPG COLOR, LEVEL, DETUNE, WOBBLE), ENVELOPE (ATTACK, DECAY, SUSTAIN, RELEASE, DUST), MOD wie chords |

Beim tx81z folgen die Pads 2–7 den drei Farbebenen des Stereoping Synth Controller 81Z und leuchten rot, rot, grün, grün, blau, blau.

**SAVE auf einem Plugin-Track** (zweimal): speichert den Klang in die User-Bank des Plugins, auf den gewählten oder zuletzt gespeicherten Platz. Die User-Plätze stehen im Ordner PLUGINS nach den Presets.

### Sequencer (midiin) und LOCAL

`midiin hw:2` lässt eps~ einen MIDI-Port selbst lesen (im Bela-Projekt der Cirklon), an Belas
MIDI-Empfang vorbei, der unter Last Noten stauen konnte. Vom Sequencer gilt:

- Noten spielen jeden Track auf ihrem Kanal, gewählt oder nicht. Basiskanal und Launchkey-Pads
  gelten nur für die Tasten.
- Plugin-Tracks: CC 20–119 = die Encoder-Seiten des Instruments (Juno: CC 20 cutoff, 21 res …).
- EPS-Tracks: feste CCs wie die Encoder im PLAY-Modus. T1 TRACK: CC 20 Volume, 21 Pan, 22 Send 1,
  23 Send 2, 26 Send 3. P1 PERFORM: CC 28 Cutoff, 29 Cutoff 2, 30 F Attack, 31 F Decay,
  33 F Release, 34 A Attack, 35 A Decay, 36 A Release. P2 PLAY: CC 37 Volume, 39 Transpose,
  40 Wave Pos, 41 Filter Env, 42 FX Mix. Die Werte liegen nur beim Spielen über den eigenen:
  Perf und Instrument behalten ihre; ein Dreh am Encoder nimmt den CC wieder zurück.
  Dazu wie bisher CC 1, 4, 7, 64, 120/123 und XCTRL.
- LOCAL (Pad 8 oben rechts in PLAY, Nachricht `local 0|1`): weiß gedimmt = die Tasten spielen den
  gewählten Track; rot = LOCAL OFF, die Tasten spielen nichts (Noten nur vom Sequencer, z. B. die
  Tasten über den Launchkey-MIDI-Out zum Cirklon und zurück). Pads und Encoder bleiben.
- `midilog 2` prüft die ankommenden Noten (Verluste, Notenlängen, Zeit Port bis eps~) und meldet
  Probleme und alle 10 s eine Zusammenfassung; `midilog 0` aus.

### CV-Modulation (MOD-Matrix)

Die 8 Analog-Eingänge des Bela Gem Multi (in Pd `adc~ 11–18`, 0 … max. Spannung = 0 … 1) gehen in
eps~ (Inlets 21–28; in `epsp.i~` über `throw~ epsp-cv1` … `epsp-cv8`). Die MOD-Matrix verbindet sie
mit Zielen: PLAY, **Pad 5** öffnet sie (lila, hell solange ein Slot belegt ist). Pads 1–15 wählen den
Slot, Pad 16 führt zurück.

| Encoder | Einstellung | Werte |
|---|---|---|
| E1 | CV IN | CV 1–8, OFF |
| E2 | TRACK | 1–16, SEL (der gewählte Track) |
| E3 | ZIEL | EPS-Track: WHEEL, PEDAL, XCTRL, PRESS · TX81Z: WHEEL, BREATH, FOOT, PITCH, VCA, BRIGHT · Juno: PITCH, CUTOFF, RES, PWM, VCA · poly800: PITCH, CUTOFF, RES, PWM, VCA, EXTFM, XMOD, RING, TIMBRE |
| E4 | STÄRKE | −100 … +100 % |
| E5 | BEREICH | UNI (0 … 1) / BI (Mitte = 0) |

- EPS-Tracks: Das CV kommt zum MIDI-Wert der Modulationsquelle hinzu und wirkt über die
  Modulationsmatrix des Instruments (PITCH, FILTER FC1/FC2, AMP, PAN, LFO RATE/DEPTH, WAVE MOD).
- TX81Z: WHEEL, BREATH, FOOT als Mod-Wheel (CC 1), Breath (CC 2), Foot (CC 4), alle 5 ms bei
  Änderung (Routing der Firmware); PITCH, VCA, BRIGHT in Audiorate im Chip-Kern (tx81zn~ Inlets 2–9):
  PITCH 4 Oktaven bei 100 %, VCA Verstärkung 0 … 2, BRIGHT die Modulator-Operatoren ±48 dB.
- Juno und poly800: in Audiorate. Die CVs liegen als `s~ epsp-cvs1` … `epsp-cvs8` an den
  Plugins an (Inlets juno~ 4–11, poly800~ 3–10), eps~ schickt nur die Zuordnung (`cvmod`). Stärke
  100 % = PITCH 4 Oktaven, CUTOFF 8 Oktaven, RES/PWM/XMOD/RING der ganze Bereich, VCA Verstärkung
  0 … 2, EXTFM wie der FM-Eingang (Tiefe `extfm`), TIMBRE 127 Schritte (pro Block). Glättung dort
  nur leicht (ca. 2 kHz), damit Audio-FM erhalten bleibt.
- Mehrere Slots dürfen denselben Eingang nutzen. Geglättet über 5 ms. Die Matrix kommt in die Perf,
  die Werte nie. Nachrichten: `mod <slot> <cv 0-8> <track 0-16> <ziel> <stärke> <bi>`, `cv` zeigt die
  Eingänge.

### Performances

Eine Performance hält den ganzen Aufbau von epsp fest. Sie liegt im Browser im Ordner **PERFS** ganz oben, auf der Platte als Textdatei `PERFS/<NAME>.PRF` im Library-Ordner.

- **Inhalt:** die zuletzt geladene Bank (Tracks 1–8 und ihr Effekt), die Instrumente der übrigen Tracks, die Plugins mit ihren Presets, je Track Volume, Pan, Sends, MIDI IN und OUT, Ausgang und Effekt an/aus, und der gewählte Track.
- **Speichern:** SAVE, bei SAVE TO? den Ordner PERFS wählen, SAVE: NAME? mit dem Namen der zuletzt geladenen oder gespeicherten Performance (sonst PERF01 …), SAVE speichert.
- **Laden:** OPEN auf einer Performance in PERFS.
- **Ohne Launchkey:** `perfsave [Name]`, `perfload <Name>`.

### Plugins und externe Instrumente sampeln (epsp)

In epsp lassen sich die Plugins der Tracks 9–16 und externe Instrumente sampeln: von Hand über SAMPLE oder selbständig mit AUTO SAMPLE. Ziel ist immer der gewählte EPS-Track (ein Track ohne Plugin).

**Von Hand:** Auf der SAMPLE-Seite bei **INPUT** TRACK 9 bis TRACK 16 wählen. Aufgenommen wird das Plugin trocken, als (L+R)/2. Solange die Pegelanzeige läuft, die Aufnahme scharf ist oder läuft, spielen die Tasten das Plugin; danach den Grundton wie gewohnt mit einer Taste festlegen.

**AUTO SAMPLE:** INST drücken, dann **CMD**, mit Encoder 1 AUTO SAMPLE wählen, die Werte einstellen, **CMD zweimal** startet. eps\~ spielt die Quelle Taste für Taste und Velocity-Stufe für Velocity-Stufe, nimmt jede Note auf und baut daraus ein neues Instrument. Ein Instrument, das auf dem Track lag, wird ohne Rückfrage ersetzt.

| Encoder | AUTO SAMPLE | AUTO SMPL SETUP |
| --- | --- | --- |
| 1 | Befehl | Befehl |
| 2 | SOURCE: TRK 9–16 (Plugin) oder EXT MIDI | EXT MIDI CH: Kanal 1–16 für das externe Instrument |
| 3 | LOW KEY | EXT INPUT: INLET, IN 1, IN 2, IN 1+2 |
| 4 | HIGH KEY | LOOP: OFF / ON |
| 5 | SAMPLES: Anzahl pro Layer, gleichmäßig von LOW bis HIGH | KEY ZONE: AROUND (um den Grundton) / FROM ROOT (aufwärts) |
| 6 | VEL LAYERS: 1–8 | MAX SIZE: 0,1–2,0 MB |
| 7 | HOLD: Taste gedrückt (0,1–10 s) | RATE: Samplerate (wie SAMPLE) |
| 8 | RELEASE: Ausklingzeit (0,1–10 s) | – |

AUTO SMPL SETUP ist der nächste Befehl in der Liste; CMD zweimal startet auch dort.

- **Velocity:** Der Bereich 0–127 wird gleichmäßig geteilt, jede Stufe wird ein eigener Layer und mit dem oberen Wert ihres Bereichs angespielt (bei drei Stufen 41, 84, 127).
- **Externe Instrumente:** SOURCE auf EXT MIDI. Die Noten gehen auf EXT MIDI CH über den MIDI-Ausgang von eps.i\~ / epsp.i\~, der Ton kommt vom gewählten EXT INPUT.
- **Aufbereitung:** Stille vor und nach jeder Note wird abgeschnitten. Alle Takes werden mit einem gemeinsamen Faktor normalisiert, die Lautstärkestufen bleiben erhalten.
- **Tastenzonen:** AROUND legt jedes Sample auf seinen Grundton und die Tasten bis zur Mitte zum Nachbarn; FROM ROOT vom Grundton aufwärts bis zum nächsten.
- **LOOP ON:** Jedes Sample bekommt einen Loop im gehaltenen Teil. Der Loop beginnt dort, wo die Daten dem Loopende am ähnlichsten sind (steigende Nulldurchgänge), und wird überblendet. Loop-Modus ist LOOP UNTIL RELEASE: Nach dem Loslassen spielt das aufgenommene Ausklingen. Wo nichts passt (z. B. Stille), bleibt das Sample ohne Loop.
- **MAX SIZE:** Höchstens 2,0 MB, das ist der ganze Speicher des EPS-16 PLUS (1024K Wörter, etwa 23 s bei 44,6 kHz oder 47 s bei 22,3 kHz). Jede Note bekommt ihren Anteil; längere Takes werden gekürzt und ausgeblendet.
- **Name:** Das Instrument heißt wie das Plugin-Preset bzw. EXT CH n.
- **Ablauf:** Das Display zeigt den Fortschritt (L2 C3 14/36). Jedes Pad bricht ab.
- **Grenzen:** 8 Layer, 127 Samples pro Instrument (SAMPLES × VEL LAYERS ≤ 127).

**Im Pd-Fenster** von epsp.i\~ steht neben EFFECT das Band AUTO SAMPLE mit allen Einstellungen (source 8 = MIDI, 9–16 = Plugin-Track), start, cancel und dem Speicherbedarf in MB; die Rate ist die des SAMPLE-Bands.

Ohne Launchkey: `rec input 5–12` und `autosample src|lo|hi|count|vel|hold|rel|ch|in|loop|root|size|rate <Wert>`, `autosample start`, `autosample cancel`.

### Effekte

Der Effekt läuft wie am EPS-16 PLUS auf einem Modell des Effektchips, mit ROM und OS aus deiner Library. Ohne die beiden sind FX und FX EDIT dunkel.

- **FX** (Pad 12) zeigt E21 FX TYPE, nochmal drücken schaltet weiter: OFF, ROM, DISK (der Effekt der Bank), INST (nur wenn das Instrument einen eigenen hat). Bei ROM wählt Encoder 1 einen der 13 ROM-Effekte; bei DISK Encoder 1 den Ordner und Encoder 2 die Effektdatei.
- **FX EDIT** (Pad 13) zeigt E20 EFFECT: zuerst die Variation, dann die Parameter in Seiten zu acht, benannt wie am EPS. Danach kommt E22 FX CMD, dann HOME.
- **FX MIX** auf P2 Encoder 5 regelt den Effektanteil.

| FX CMD | Was er tut |
| --- | --- |
| LOAD EFFECT | lädt den unter DISK gewählten Effekt |
| COPY TO BANK | macht den Effekt zum Effekt der Bank |
| COPY TO INST | legt den Effekt ins Instrument |
| SAVE BANK EFFECT | speichert den Bank-Effekt als Datei |
| DELETE INST EFFECT | entfernt den Effekt aus dem Instrument |

Auf dem Bela braucht der Effekt etwa 40 % der CPU; mit EFFECT aus (Seite E1T) spielt das Instrument trocken auf dem AUX-Weg.

### Speichern, Bänke, Bela

Gespeichert wird immer im Ensoniq-Format, das Original-EPS lädt die Dateien.

- **Instrument speichern:** SAVE in PLAY fragt SAVE TO?. Wähle mit > < OPEN EXIT einen Ordner (ein Image oder einen Library-Ordner) und drücke SAVE nochmal: NAME? mit dem Namen des Instruments. SAVE speichert. In ein Image schreibt eps\~ ins Ensoniq-Dateisystem, in einen Library-Ordner als EFE-Datei. Die Regler-Offsets werden dabei ins Instrument übernommen.
- **Bank speichern:** SEL halten und SAVE (SAVE BANK TO?), dann wie beim Instrument: speichert alle Tracks mit Kanal, Lautstärke, Pan, Ausgang und Bank-Effekt, in ein Image oder als EFE in einen Library-Ordner.
- **NAME?** (Instrument, Bank, Performance, Plugin-Platz), wie an den alten Geräten:

  | Bedienung | Funktion |
  | --- | --- |
  | Encoder 1 | das Zeichen an der Cursor-Stelle, die 40 Zeichen des EPS in seiner Reihenfolge: Leerzeichen * - + 0–9 A–Z |
  | Encoder 2 | der Cursor |
  | Pad 1 > / Pad 9 < | Cursor rechts / links (weiß) |
  | Pad 3 INS | ein Leerzeichen einfügen (grün) |
  | Pad 4 DEL | das Zeichen löschen (orange) |
  | Pad 5 CLR | den Namen leeren (rot) |
  | Pad 11 SAVE | speichern (weiß, blinkt) |
  | Pad 15 EXIT | abbrechen (cyan) |

  Ein Name hat höchstens 12 Zeichen (tx81z: 10); das Display unterstreicht die Cursor-Stelle. Ist der Name im Ordner schon vergeben (beim Plugin: der Platz hat schon einen Namen), fragt eps\~ **REPLACE?**: SAVE überschreibt, EXIT bricht ab, jedes andere Pad geht zurück zum Namen. Die Messages `save`, `banksave`, `perfsave` speichern wie bisher ohne Nachfrage.
- **Bank laden:** eine Bank-Datei mit OPEN öffnen lädt ihre Instrumente in die Tracks.
- **Löschen:** SEL halten und OPEN fragt DELETE?; SEL bestätigt, jedes andere Pad bricht ab.
- **Sicherheit:** Vor dem Schreiben in ein Image prüft eps\~ es und lehnt ab, wenn etwas nicht stimmt. Jeder geänderte Block wird vorher in `<image>.undo` gesichert. HFE-Images sind nur lesbar.

**Ohne Launchkey:** Das Fenster von eps.i\~ ist der Editor mit allen Parametern, Recorder und Befehlen. Jeder Befehl ist auch eine Message an eps\~ (`cmd …`, `rec …`, `env …`, `ptable …`, `fx…`, `trk …`); die vollständige Liste steht im Hilfe-Patch.

**Bela:**

- Die Library liegt unter `/root/eps-lib`, eingetragen im `_main.pd` (Message `library /root/eps-lib`).
- `lkgfxgap 3` bremst die SysEx-Nachrichten ans Display, sonst kommen Bilder fehlerhaft an.
- Das Display bleibt stehen, weil eps\~ das Bild jede Sekunde erneuert (`lkhold 0` schaltet das ab).
- `lkdim 0`: alle Pads hell, der gezeigte Bereich pulsiert (Standard). Loop
