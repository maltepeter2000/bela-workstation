#!/usr/bin/env python3
"""lcxl3_test.py: the Launch Control XL 3 test, automated (launchcontrol/README.md).

Talks to the device on its DAW port, guides through every step on the terminal, logs every
message it receives and writes a report:

    launchcontrol/lcxl3-report.txt    readable: what each control sends, what lit, what showed
    launchcontrol/lcxl3-report.json   the same for the driver (control numbers, answers)
    launchcontrol/lcxl3-log.txt       every message sent and received, with time

Steps
  1  DAW mode on, device mode DAW Mixer, relative encoders (rows 1-3)
  2  press each control once (the script names it; nothing within 8 s: skipped)
  3  move each fader, turn one encoder of each row right and left
  4  Mode + Mute/Select, Mode + Solo/Arm: which device mode is reported
  5  LEDs: every button found in step 2 in red (RGB SysEx), then from the palette; you answer
     y / n; the encoder rings in the colours of the rows
  6  display: text in the arrangements 1-3, stationary and overlay
  7  picture: a test bitmap, the device's answer and the time it takes
  8  DAW mode off

Needs Python 3 and mido with python-rtmidi:  pip3 install mido python-rtmidi
usage:  python3 launchcontrol/tools/lcxl3_test.py [--in NAME] [--out NAME] [--list] [--dry]
        --list  show the MIDI ports;  --in / --out: part of a port name (default: "DAW")
        --dry   no device: prints what it would send, answers "n" (to check the script)
        --steps 2,5  only these steps (1 and 8 run always, without questions); default: 10, the
                     bitmap with the firmware's targets; 9 = follow-up checks; the whole first test: --steps 2,3,4,5,6,7
"""
import argparse
import json
import os
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..")
SX = [0x00, 0x20, 0x29, 0x02, 0x15]           # SysEx header after F0

BUTTONS = ([f"Taster oben {k}" for k in range(1, 9)] + [f"Taster unten {k}" for k in range(1, 9)]
           + ["Shift", "Page ▲", "Page ▼", "Track ◄", "Track ►", "Play", "Record",
              "Solo/Arm", "Mute/Select", "Mode"])
ROWS = {1: 0x45, 2: 0x48, 3: 0x49}           # relative mode per encoder row (CC on channel 7)


def msg_text(m):
    if m.type == "sysex":
        return "sysex " + " ".join(str(b) for b in m.data)
    if m.type == "control_change":
        return f"cc ch{m.channel + 1} {m.control} {m.value}"
    if m.type in ("note_on", "note_off"):
        return f"{m.type} ch{m.channel + 1} {m.note} {m.velocity}"
    return str(m)


class Dry:
    """No device: sends nowhere, receives nothing."""
    def send(self, m):
        print("   (dry) ->", msg_text(m))

    def close(self):
        pass


class Probe:
    def __init__(s, inp, out, dry):
        s.inp, s.out, s.dry = inp, out, dry
        s.t0 = time.time()
        s.log = []
        s.rx = []                     # (time, message) received since the last clear()
        s.lock = threading.Lock()
        if inp is not None:
            inp.callback = s._got

    # ---- MIDI
    def _got(s, m):
        t = time.time() - s.t0
        with s.lock:
            s.rx.append((t, m))
            s.log.append(f"{t:9.3f} <- {msg_text(m)}")

    def send(s, m):
        s.log.append(f"{time.time() - s.t0:9.3f} -> {msg_text(m)}")
        s.out.send(m)

    def cc(s, ch, num, val):
        import mido
        s.send(mido.Message("control_change", channel=ch - 1, control=num, value=val))

    def note(s, ch, num, vel):
        import mido
        s.send(mido.Message("note_on", channel=ch - 1, note=num, velocity=vel))

    def sysex(s, *data):
        import mido
        s.send(mido.Message("sysex", data=SX + list(data)))

    def clear(s):
        with s.lock:
            s.rx = []

    def wait(s, first=8.0, quiet=0.6):
        """Messages from the first one until nothing came for `quiet` s ([] after `first` s)."""
        if s.dry:
            return []
        end = time.time() + first
        while time.time() < end:
            with s.lock:
                if s.rx:
                    break
            time.sleep(0.01)
        else:
            return []
        last = -1
        while True:
            with s.lock:
                n = len(s.rx)
            if n == last:
                break
            last = n
            time.sleep(quiet)
        with s.lock:
            got, s.rx = s.rx, []
        return [m for t, m in got]

    def capture(s, what):
        """Enter, then move the control, then Enter: everything in between (no timing guess)."""
        if s.dry:
            print(f"   -> {what}: (dry)")
            return []
        input(f"   -> {what}: Enter, dann bewegen ... ")
        s.clear()
        input("      ... fertig? Enter ")
        time.sleep(0.1)
        with s.lock:
            got, s.rx = s.rx, []
        return [m for t, m in got]

    # ---- the device
    def daw(s, on):
        s.note(16, 0x0C, 127 if on else 0)

    def mode(s, v):
        s.cc(7, 0x1E, v)

    def rgb(s, idx, r, g, b):
        s.sysex(0x01, 0x53, idx, r, g, b)

    def palette(s, idx, colour):
        s.cc(1, idx, colour)

    def layout(s, target, cfg):
        s.sysex(0x04, target, cfg)

    def text(s, target, field, txt):
        s.sysex(0x06, target, field, *[ord(c) if 32 <= ord(c) < 127 else 63 for c in txt])


def ask(probe, q):
    if probe.dry:
        print(f"   {q} [j/n] n (dry)")
        return False
    while True:
        a = input(f"   {q} [j/n] ").strip().lower()
        if a in ("j", "y", "ja", "yes"):
            return True
        if a in ("n", "nein", "no"):
            return False


def say(t):
    print("\n" + t)


def bitmap():
    """64 rows of 19 bytes, 7 pixels each: frame, a line at the left edge if bit 6 is the
    first pixel of a byte (at x 6 if bit 0 is), bars in the middle."""
    data = []
    for row in range(64):
        for col in range(19):
            if row in (0, 63):
                v = 127
            elif col == 0:
                v = 64
            elif 24 <= row < 40 and col % 2:
                v = 127
            else:
                v = 0
            data.append(v)
    return data


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--in", dest="inp", default="DAW")
    ap.add_argument("--out", default="DAW")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--dry", action="store_true")
    ap.add_argument("--steps", default="10")   # the whole test: --steps 2,3,4,5,6,7
    a = ap.parse_args()
    steps = {int(x) for x in a.steps.split(",") if x}

    inp = out = None
    if not a.dry:
        try:
            import mido
        except ImportError:
            sys.exit("mido fehlt: pip3 install mido python-rtmidi")
        ins, outs = mido.get_input_names(), mido.get_output_names()
        if a.list:
            print("Eingänge:", *ins, sep="\n  ")
            print("Ausgänge:", *outs, sep="\n  ")
            return
        def pick(names, part):
            dev = lambda n: "lcxl" in n.lower().replace(" ", "") or "launch control" in n.lower()
            return [n for n in names if part.lower() in n.lower() and dev(n)]
        pi, po = pick(ins, a.inp), pick(outs, a.out)
        if not pi or not po:
            print("DAW-Port des LCXL3 nicht gefunden. Ports (--list):")
            print("Eingänge:", *ins, sep="\n  ")
            print("Ausgänge:", *outs, sep="\n  ")
            sys.exit("Mit --in / --out einen Teil des Namens angeben.")
        print("Eingang:", pi[0], " Ausgang:", po[0])
        print("(Pd oder eine DAW, die den Port belegt, vorher schließen.)")
        inp, out = mido.open_input(pi[0]), mido.open_output(po[0])
    p = Probe(inp, out or Dry(), a.dry)
    rep = {"controls": {}, "faders": {}, "encoders": {}, "modes": {}, "leds": {}, "display": {},
           "bitmap": {}}

    try:
        # ---- 1
        say("1. DAW-Modus an, Gerätemodus DAW Mixer, Encoder relativ.")
        p.clear()
        p.daw(True)
        time.sleep(0.3)
        p.mode(1)
        time.sleep(0.15)                  # right after a mode change the device drops row 1's setting
        for row, cc in ROWS.items():
            p.cc(7, cc, 127)
        got = p.wait(first=1.0)
        rep["daw_on_answer"] = [msg_text(m) for m in got]
        print("   Antwort:", ", ".join(rep["daw_on_answer"]) or "keine")

        # ---- 2
        if 2 in steps:
            say("2. Jede Taste einmal drücken und loslassen (nach 8 s ohne Druck geht es weiter).\n"
                "   NICHT Mode zusammen mit anderen Tasten; Mode allein erst am Ende.")
            for name in BUTTONS:
                p.clear()
                print(f"   -> {name} ...", end="", flush=True)
                got = p.wait()
                rep["controls"][name] = [msg_text(m) for m in got]
                print(" " + (", ".join(rep["controls"][name]) or "nichts"))
                if name == "Mode" and got:
                    print("   Mode-Auswahl wieder schließen: Mode nochmal drücken.")
                    p.wait(first=6.0)
            p.mode(1)

        # ---- 3
        if 3 in steps:
            say("3. Fader und Encoder: jeweils Enter, dann NUR dieses Bedienelement bewegen, dann Enter.\n"
                "   Encoder-Reihen von oben gezählt: Reihe 1 = oberste.")
            ccs = lambda got: sorted({(m.channel + 1, m.control) for m in got if m.type == "control_change"})
            for k in range(1, 9):
                got = p.capture(f"Fader {k} hoch und runter")
                rep["faders"][k] = {"cc": ccs(got), "values": [m.value for m in got][:8]}
                print("     ", rep["faders"][k]["cc"] or "nichts")
            for row in (1, 2, 3):
                for enc in (1, 8):
                    for d in ("rechts", "links"):
                        got = p.capture(f"Reihe {row}, Encoder {enc} nach {d}")
                        key = f"row{row}_enc{enc}_{d}"
                        rep["encoders"][key] = {"cc": ccs(got), "values": [m.value for m in got][:8]}
                        print("     ", rep["encoders"][key]["cc"] or "nichts", rep["encoders"][key]["values"][:4])
            # the top row: which row ID makes it relative (CC 77-84 expected)
            for rid in (0x45, 0x46, 0x47, 0x4A, 0x4B):
                for r2 in (0x45, 0x46, 0x47, 0x4A, 0x4B):
                    p.cc(7, r2, 0)
                p.cc(7, ROWS[2], 127)
                p.cc(7, ROWS[3], 127)
                p.cc(7, rid, 127)
                got = p.capture(f"Reihe 1, Encoder 1 nach rechts (Versuch Row-ID {rid})")
                c = ccs(got)
                rep["encoders"][f"row1 relative with id {rid}"] = c
                print("     ", c or "nichts")
                if any(77 <= n <= 84 for ch, n in c):
                    rep["encoders"]["row1 relative id"] = rid
                    break

        # ---- 4
        if 4 in steps:
            say("4. Gerätemodi.")
            for combo in ("Mode, dann Solo/Arm (DAW Control), dann Mode zum Schließen",
                          "Mode, dann Mute/Select (DAW Mixer), dann Mode zum Schließen"):
                p.clear()
                print(f"   -> {combo} ...", end="", flush=True)
                got = p.wait(first=10.0, quiet=1.5)
                rep["modes"][combo] = [msg_text(m) for m in got]
                print(" " + (", ".join(rep["modes"][combo]) or "nichts"))
            p.clear()
            p.mode(2)
            rep["modes"]["host mode 2 visible"] = ask(p, "eps~ hat DAW Control gesetzt: zeigt das Gerät das an?")
            p.mode(1)

        # ---- 5
        if 5 in steps:
            say("5. LEDs.")
            found = {}
            for name in BUTTONS:
                for t in rep["controls"].get(name, []):
                    w = t.split()
                    if w[0] in ("cc", "note_on") and w[1] == "ch1" and name not in found:
                        found[name] = int(w[2])
            if not found:
                print("   Keine Taster aus Schritt 2 auf Kanal 1: Index 37-60 werden der Reihe nach probiert.")
                found = {f"Index {i}": i for i in range(37, 61)}
            for name, idx in found.items():
                for i2 in found.values():
                    p.rgb(i2, 0, 0, 0)
                p.rgb(idx, 127, 0, 0)
                time.sleep(0.15)
                ok = ask(p, f"{name} (Index {idx}) rot per RGB?")
                res = {"index": idx, "rgb": ok}
                if not ok:
                    p.palette(idx, 5)
                    time.sleep(0.15)
                    res["palette"] = ask(p, f"{name} (Index {idx}) jetzt rot per Palette?")
                rep["leds"][name] = res
                p.rgb(idx, 0, 0, 0)
                p.palette(idx, 0)
            # encoder rings: rows red, green, blue
            for i in range(24):
                r, g, b = [(127, 0, 0), (0, 127, 0), (0, 0, 127)][i // 8]
                p.rgb(13 + i, r, g, b)
            rep["leds"]["encoder rows red/green/blue"] = ask(p, "Encoder-Reihen rot / grün / blau?")
            p.mode(2)
            time.sleep(0.2)
            for name, idx in found.items():
                p.rgb(idx, 0, 127, 0)
            rep["leds"]["buttons green in DAW Control"] = ask(p, "Im Modus DAW Control: Taster grün?")
            p.mode(1)
            time.sleep(0.2)
            for name, idx in found.items():
                p.rgb(idx, 0, 127, 0)
            rep["leds"]["buttons green in DAW Mixer"] = ask(p, "Im Modus DAW Mixer: Taster grün?")

        # ---- 6
        if 6 in steps:
            say("6. Display.")
            p.layout(53, 2)
            p.text(53, 0, "TRACK 3")
            p.text(53, 1, "PADS")
            p.text(53, 2, "64")
            p.layout(53, 31)
            rep["display"]["stationary 2 (TRACK 3 / PADS / 64)"] = ask(p, "Display: TRACK 3 / PADS / 64?")
            p.layout(53, 1)
            p.text(53, 0, "FILTER")
            p.text(53, 1, "CUTOFF 99")
            p.layout(53, 31)
            rep["display"]["stationary 1 (FILTER / CUTOFF 99)"] = ask(p, "Display: FILTER / CUTOFF 99?")
            p.layout(53, 3)
            p.text(53, 0, "AMP")
            for k, n in enumerate(["ATT", "DEC", "SUS", "REL", "VEL", "KBD", "LVL", "MOD"]):
                p.text(53, 1 + k, n)
            p.layout(53, 31)
            rep["display"]["stationary 3 (AMP + 8 names)"] = ask(p, "Display: AMP mit 8 Namen?")
            p.layout(54, 2)
            p.text(54, 0, "OVERLAY")
            p.text(54, 1, "SEND 1")
            p.text(54, 2, "100")
            p.layout(54, 31)
            rep["display"]["overlay 2"] = ask(p, "Display: kurz OVERLAY / SEND 1 / 100?")
            # encoder name/value on turning: the device's own temporary display
            p.layout(13, 0x60 | 2)
            p.text(13, 0, "SEND 1")
            p.text(13, 1, "TRACK 1")
            p.text(13, 2, "42")
            print("   -> Encoder 1 der Reihe 1 drehen.")
            if not p.dry:
                time.sleep(4)
            rep["display"]["encoder 1 own text on turn"] = ask(p, "Beim Drehen: SEND 1 / TRACK 1 / 42?")

        # ---- 7
        if 7 in steps:
            say("7. Testbild: mehrere Varianten.")
            import mido
            img = bitmap()
            variants = [("F7, Ziel 32", 32, []), ("7F F7, Ziel 32", 32, [0x7F]),
                        ("F7, Ziel 33", 33, []), ("7F F7, Ziel 33", 33, [0x7F])]
            for name, tgt, tail in variants:
                p.layout(53, 0)
                time.sleep(0.2)
                p.clear()
                t = time.time()
                p.send(mido.Message("sysex", data=SX + [0x09, tgt] + img + tail))
                got = p.wait(first=2.0, quiet=0.2)
                ack = [msg_text(m) for m in got if m.type == "sysex"]
                res = {"answer": ack, "seconds": round(time.time() - t, 3)}
                print(f"   {name}: Antwort", ack or "keine")
                res["visible"] = ask(p, f"{name}: Rahmen mit Balken sichtbar?")
                if res["visible"]:
                    res["line_left_edge"] = ask(p, "Senkrechte Linie ganz am linken Rand?")
                rep["bitmap"][name] = res
                if res["visible"] and tgt == 32:
                    n, t = 0, time.time()
                    for k in range(10):
                        p.clear()
                        p.send(mido.Message("sysex", data=SX + [0x09, tgt] + img + tail))
                        if p.wait(first=1.0, quiet=0.05):
                            n += 1
                    rep["bitmap"][name]["10 frames"] = [n, round(time.time() - t, 2)]
                    print(f"   10 Bilder: {n} Antworten, {time.time() - t:.2f} s")
            p.layout(53, 0)

        # ---- 9: follow-up checks after the second run
        if 9 in steps:
            import mido
            say("9. Nachtests: Firmware, Encoder relativ nach Moduswechsel, Fader in DAW Control, Testbild.")
            p.clear()
            p.send(mido.Message("sysex", data=[0x7E, 0x7F, 0x06, 0x01]))     # device inquiry
            got = p.wait(first=1.5, quiet=0.2)
            rep["device_inquiry"] = [msg_text(m) for m in got if m.type == "sysex"]
            print("   Geräte-Antwort:", rep["device_inquiry"] or "keine")
            ccs = lambda got: sorted({(m.channel + 1, m.control) for m in got if m.type == "control_change"})
            chk = rep.setdefault("checks", {})

            def relative():
                time.sleep(0.15)
                for cc in ROWS.values():
                    p.cc(7, cc, 127)
                time.sleep(0.05)

            p.mode(1)
            relative()
            chk["mixer, relative sent 150 ms after: row1 enc1"] = ccs(p.capture("Reihe 1, Encoder 1 drehen"))
            print("     ", chk["mixer, relative sent 150 ms after: row1 enc1"])
            p.mode(2)
            time.sleep(0.2)
            chk["control, nothing re-sent: row1 enc1"] = ccs(p.capture("Reihe 1, Encoder 1 drehen"))
            print("     ", chk["control, nothing re-sent: row1 enc1"])
            relative()
            chk["control, relative re-sent: row1 enc1"] = ccs(p.capture("Reihe 1, Encoder 1 drehen"))
            print("     ", chk["control, relative re-sent: row1 enc1"])
            chk["control: fader 1"] = ccs(p.capture("Fader 1 bewegen"))
            print("     ", chk["control: fader 1"])
            chk["control: fader 8"] = ccs(p.capture("Fader 8 bewegen"))
            print("     ", chk["control: fader 8"])
            p.mode(1)
            relative()

            img = bitmap()
            tries = [("ohne Vorbereitung", [], 32),
                     ("nach layout 53 31", [(53, 31)], 32),
                     ("nach layout 53 2, 53 31", [(53, 2), (53, 31)], 32),
                     ("Overlay nach layout 54 31", [(54, 31)], 33)]
            for name, pre, tgt in tries:
                for tail in ([], [0x7F]):
                    for t, c in pre:
                        p.layout(t, c)
                    time.sleep(0.2)
                    p.clear()
                    p.send(mido.Message("sysex", data=SX + [0x09, tgt] + img + tail))
                    got = p.wait(first=1.5, quiet=0.2)
                    key = f"bitmap {name}{' +7F' if tail else ''}"
                    ack = [msg_text(m) for m in got if m.type == "sysex"]
                    print(f"   {key}: Antwort", ack or "keine")
                    chk[key] = {"answer": ack, "visible": ask(p, "Bild sichtbar?")}
                    if chk[key]["visible"]:
                        chk[key]["line_left_edge"] = ask(p, "Senkrechte Linie ganz am linken Rand?")
            p.layout(53, 0)

        # ---- 10: bitmap as the firmware (1.2 build 1563.1282) reads it
        if 10 in steps:
            import mido
            say("10. Testbild mit den Zielen aus der Firmware (53 / 54, Befehl 09 und 6F).")
            img = bitmap()
            chk = rep.setdefault("bitmap_fw", {})
            for name, data in [("09 Ziel 53 (stationär)", [0x09, 0x35] + img),
                               ("09 Ziel 54 (Overlay)", [0x09, 0x36] + img),
                               ("6F (stationär)", [0x6F] + img)]:
                p.layout(53, 0)
                time.sleep(0.3)
                p.clear()
                t = time.time()
                p.send(mido.Message("sysex", data=SX + data))
                got = p.wait(first=2.0, quiet=0.3)
                ack = [msg_text(m) for m in got if m.type == "sysex"]
                res = {"answer": ack, "seconds": round(time.time() - t, 3)}
                print(f"   {name}: Antwort", ack or "keine")
                res["visible"] = ask(p, "Rahmen mit Balken in der Mitte sichtbar?")
                if res["visible"]:
                    res["line_left_edge"] = ask(p, "Senkrechte Linie ganz am linken Rand?")
                chk[name] = res
            p.layout(53, 0)
    except KeyboardInterrupt:
        print("\nabgebrochen")
    finally:
        # ---- 8
        say("8. DAW-Modus aus.")
        try:
            p.daw(False)
        except Exception as e:  # noqa: BLE001
            print("  ", e)
        time.sleep(0.2)
        if inp is not None:
            inp.close()
        if out is not None:
            out.close()
        write(rep, p.log)


def write(rep, log):
    open(os.path.join(OUT, "lcxl3-log.txt"), "w").write("\n".join(log) + "\n")
    json.dump(rep, open(os.path.join(OUT, "lcxl3-report.json"), "w"), indent=1, ensure_ascii=False)
    L = ["LCXL3 test report", ""]
    for sec, d in rep.items():
        L.append(f"[{sec}]")
        if isinstance(d, dict):
            for k, v in d.items():
                L.append(f"  {k}: {v}")
        else:
            L.append(f"  {d}")
        L.append("")
    open(os.path.join(OUT, "lcxl3-report.txt"), "w").write("\n".join(L))
    print("\nGeschrieben: launchcontrol/lcxl3-report.txt, lcxl3-report.json, lcxl3-log.txt")
    print("Bitte lcxl3-report.txt und lcxl3-log.txt schicken.")


if __name__ == "__main__":
    main()
