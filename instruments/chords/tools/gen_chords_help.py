#!/usr/bin/env python3
"""Generates pd/chords~-help.pd and pd/lofichords~-help.pd in the layout of pd-help-layout (do
not edit the patches by hand). Controls and presets are read from pd/chords_core.h (kParams...,
kPresets...), so the help stays in step with the objects.   usage: python3 tools/gen_chords_help.py
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "common", "tools"))
import helpdraw as H  # noqa: E402

CORE = open(os.path.join(HERE, "..", "pd", "chords_core.h")).read()


def params(arr):
    body = CORE.split(arr + "[kParamCount]")[1].split("};")[0]
    return [(n, lb, d) for n, lb, d in re.findall(r'\{"(\w+)", "([^"]*)", (\d+)\}', body) if lb]


def presets(arr):
    return re.findall(r'\{"([A-Z ]+)",', CORE.split(arr + "[]")[1].split("};")[0])


WHAT = {
    "chord": "OCTAVE, FIFTH, SUS 4, MINOR, MINOR 7, MINOR 9, MINOR 11, 6/9, MAJOR 9, MAJOR 7, MAJOR",
    "inversion": "the inversions over five octaves, faded into each other; 51 = root position, "
                 "the root is the key played; 25 steps = an octave",
    "spread": "the notes between left and right",
    "color": "0: the envelope sets the level only, 127: it also closes a 12 dB low-pass, like a "
             "low pass gate",
    "level": "the output",
    "attack": "how fast the level follows the envelope",
    "decay": "from the touch down to the sustain (1 ms .. 8 s)",
    "sustain": "the level while the key is held",
    "release": "after the key",
    "velocity": "how much the touch counts",
    "transpose": "semitones, 64 = none (-48 .. 48)",
    "detune": "the four notes against each other, 127 = up to 27 cents",
    "wobble": "the pitch wavers like a tape (at 127 about -30 .. +50 cents)",
    "dust": "hiss and crackle with the key, to its release (0 = off)",
    "chordsrc": "the source that moves CHORD: OFF WHEEL PEDAL XCTRL PRESS VEL ENV RANDM",
    "chordmod": "how far, 64 = none, +10 goes through all eleven chords",
    "invsrc": "the source that moves INVERSION",
    "invmod": "how far, 64 = none (in steps of INVERSION)",
    "wavesrc": "the source that moves WAVE",
    "wavemod": "how far, 64 = none (in steps of WAVE)",
}
VARIANTS = {
    "chords~": dict(params="kParamsChords", presets="kPresetsChords", prog="CHORDS",
                    sub="chord synthesizer after the chord model of Plaits",
                    wave="0-59 organ and strings, from 69 on eight wavetable waves, all gliding",
                    rows="CHORD, ENVELOPE, MOD"),
    "lofichords~": dict(params="kParamsLofi", presets="kPresetsLofi", prog="LOFI CHORDS",
                        sub="chords like out of an old sampler",
                        wave="sixteen own waves, coarser upwards (7 to 3 bits): FELT ROUND TINE HOLLOW "
                             "DUSTY STRING OOH AAH REED GLASS BELL NASAL WIRE PRIME GRIT BROKEN",
                        rows="CHORD, ENVELOPE, MOD"),
}


def build(p, obj, v):
    PARAMS, PRESETS = params(v["params"]), presets(v["presets"])
    what = dict(WHAT, wave=v["wave"])
    sections = [
        ("text", "What it is", [
            f"{obj}: one key plays a chord of four notes, {v['sub']}. "
            f"It is Peter's ESP program {v['prog']} for the effect chip of the Ensoniq EPS 16+ rebuilt "
            "as a plain C++ synth: the same controls and its four variations as presets. One voice "
            "like a sampler: a new key cuts the old chord off without a click and starts anew.",
            "The chord model (chords, inversions, organ and wavetable waves) is the one of Plaits by "
            "Emilie Gillet (Mutable Instruments, MIT licence).",
            f"In epsp it is a plugin (tracks 9-16), its controls on the rows {v['rows']}."]),
        ("lines", "Inlets", ["1: raw MIDI bytes (floats, as [midiin] gives them),",
                             "  note lists (note velocity; velocity 0 = off)", "  and the messages"]),
        ("lines", "Outlets", ["1, 2: signal left, right",
                              "3: info <name> <0-127> <text> on every change,",
                              "  preset <i> <name> (answer to presets)"]),
        ("lines", "MIDI", ["notes and note off, bend (2 semitones),", "CC 1 wheel, CC 2 XCTRL, CC 4 pedal,",
                           "CC 64 sustain, pressure (PRESS), CC 120 / 123"]),
        ("lines", "Messages", [
            "n <name> <0-127>: set a control  ,  <name> [<0-127>]",
            "ninfo <name>: report it  ,  dump: report all",
            *H.entry("preset <i>: " + ", ".join(f"{i} {n}" for i, n in enumerate(PRESETS))),
            "presets: list them  ,  init: the defaults",
            "random <kind> [seed]: a sound by chance",
            "bend <-1..1>: 2 semitones  ,  mod <0..1>: the wheel",
            "stop: silence at once"]),
        ("lines", "Controls (0-127)",
         [l for n, lb, d in PARAMS for l in H.entry(f"{n}: {lb}, default {d} - {what[n]}")]),
    ]
    credits = (f"Credits: Peter's ESP program {v['prog']}, the chord model of Plaits (Emilie Gillet, "
               "MIT), with help by Claude. Generated by tools/gen_chords_help.py, do not edit by hand.")
    y = H.YEL_Y + H.M
    if p:
        p.heading(H.CX, y, obj, 22)
        p.heading(H.CX, y + 36, v["sub"], 16)
    y += 80
    if p:
        nums = [p.add(f"#X msg {H.CX + 34 * i} {y} {i};") for i in range(len(PRESETS))]
        pm = p.add(f"#X msg {H.CX} {y + 34} preset {H.DOLLAR}1;")
        ni = p.obj(H.CX + 180, y, "notein")
        pk = p.obj(H.CX + 180, y + 34, "pack f f")
        ob = p.obj(H.CX + 180, y + 70, obj)
        p.comment(H.CX + 290, y + 70, ["<- notes from a keyboard, presets"])
        da = p.obj(H.CX + 180, y + 110, "dac~")
        for m in nums:
            p.conn(m, 0, pm, 0)
        p.conn(pm, 0, ob, 0)
        p.conn(ni, 0, pk, 0)
        p.conn(ni, 1, pk, 1)
        p.conn(pk, 0, ob, 0)
        p.conn(ob, 0, da, 0)
        p.conn(ob, 1, da, 1)
    y += 156
    for kind, title, lines in sections:
        y = H.section(p, y, title, lines, para=kind == "text")
    y += 6
    if p:
        p.comment(H.TX, y, [credits], para=True, semi=True)
    return y + H.LINE * H.nlines([credits]) + H.M


def main():
    for obj, v in VARIANTS.items():
        out = os.path.join(HERE, "..", "pd", obj + "-help.pd")
        bottom = build(None, obj, v)
        p = H.Patch()
        p.cnv(H.YEL_X, H.YEL_Y, H.YEL_W, bottom - H.YEL_Y)
        p.cnv(H.PINK_X, H.PINK_TOP, H.PINK_W, bottom - H.PINK_TOP, bg=H.PINK)
        p.cnv(H.BLUE_X, H.BLUE_TOP, H.BLUE_W, bottom - H.BLUE_TOP, bg=H.BLUE)
        assert build(p, obj, v) == bottom
        with open(out, "w") as f:
            f.write(f"#N canvas 348 20 820 {bottom + H.M} 12;\n")
            f.write("\n".join(p.lines) + "\n")
            f.write("\n".join(p.conns) + "\n")
        print(f"wrote {os.path.normpath(out)}")


if __name__ == "__main__":
    main()
