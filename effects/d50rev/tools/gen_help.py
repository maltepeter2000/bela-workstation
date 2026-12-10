#!/usr/bin/env python3
"""Generates pd/d50rev~-help.pd in the layout of pd-help-layout (do not edit the patch by hand).

usage: python3 tools/gen_help.py      (make gen)
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "common", "tools"))
import helpdraw as H  # noqa: E402

OUT = os.path.join(HERE, "..", "pd", "d50rev~-help.pd")

TYPES = ["Small Hall", "Medium Hall", "Large Hall", "Chapel", "Box", "Small Metal Room", "Small Room",
         "Medium Room", "Medium Large Room", "Large Room", "Single Delay 102", "Cross Delay 180",
         "Cross Delay 224", "Cross Delay 148", "Short Gate", "Long Gate", "Bright Hall", "Large Cave",
         "Steel Pan", "Delay 248", "Delay 338", "Cross Delay 157", "Cross Delay 252", "Cross Delay 274",
         "Gate Reverb", "Reverse Gate 360", "Reverse Gate 480", "Slap Back Short", "Slap Back Mid",
         "Slap Back Long", "Twisted Space", "Space"]

SECTIONS = [
    ("text", "d50rev~", [
        "The reverb of d50~ as an effect of its own: the 32 reverb types of the Roland D-50 on the "
        "Boss reverb core of its sister machine, the MT-32. A send effect by default (balance 100, "
        "wet only), [d50rev~ insert] starts with balance 50 to use it in line.",
        "It runs as in the D-50 at 32 kHz on a mono send: the input (L+R)/2 goes down to 32 kHz, the "
        "stereo reverb comes back to the rate of Pd. The dry part stays at the rate of Pd. Light enough "
        "for the Bela (about half a percent of a desktop core).",
        "In epsp it is the effect D50REV of the FX track (SEND 1 and SEND 2), the 32 types as presets."]),
    ("lines", "Inlets", [
        "1: signal left (or mono), messages",
        "2: signal right (not connected: the left alone)",
        "3: messages (the same set as inlet 1)"]),
    ("lines", "Outlets", [
        "1, 2: signal left, right",
        "3: messages - value <control> <v> <text> (answer to get),",
        "  dump d50rev type balance level, display <title> <text>",
        "  on every change (for the Launchkey display)"]),
    ("lines", "Controls", [
        "type 1..32: the reverb type (default 1 Small Hall)",
        "balance 0..100: the D-50's reverb balance - below 50 the",
        "  wet rises, above 50 the dry falls, 100 = wet only",
        "  (default 100, insert 50)",
        "level 0..127: the output level, 100 = unity (default 100)"]),
    ("lines", "Messages", [
        "<control> <v>: set a control (type, balance, level)",
        "get <control>: -> value <control> <v> <text>",
        "dump: -> dump d50rev t b l, the same message restores it",
        "defaults / reset: the defaults of the mode",
        "send / insert: balance 100 / 50",
        "clear: empties the reverb",
        "print: the controls to the Pd window"]),
    ("lines", "The 32 types", [f"{k + 1:2d} {n}" for k, n in enumerate(TYPES)]),
    ("text", "The types", [
        "Halls, rooms and plates are the three Boss cores (room, hall, plate) with the decay times of "
        "the D-50 measured on Roland's D-50 VST. The delays (Single, Cross, Delay, Slap Back) are a "
        "tapped delay line. The gates (Short Gate, Long Gate, Gate Reverb) follow the input: they stay "
        "open while there is signal and close the gate time after it. The reverse gates start again "
        "whenever the input comes back after 100 ms of silence (the D-50 restarts them with the note).",
        "It is a stand-in for the D-50's own reverb chip, whose programs are not readable, not the chip "
        "itself."]),
]
CREDITS = ("Credits: the reverb of d50~ (Michi71, PicoFace D-50, GPL-3.0) on the model of the MT-32's "
           "Boss reverb from the munt project (BReverbModel, LGPL-2.1+) with help by Claude")


def build(p):
    y = H.YEL_Y + H.M
    if p:
        p.heading(H.CX, y, "d50rev~", 22)
        p.heading(H.CX, y + 36, "The D-50 reverb as a send effect", 16)
    y += 80
    if p:
        a = p.obj(H.CX, y, "adc~")
        ob = p.obj(H.CX, y + 40, "d50rev~")
        p.comment(H.CX + 130, y + 40, ["<- type 1..32, balance, level: see below"])
        da = p.obj(H.CX, y + 80, "dac~")
        p.conn(a, 0, ob, 0)
        p.conn(a, 1, ob, 1)
        p.conn(ob, 0, da, 0)
        p.conn(ob, 1, da, 1)
    y += 126
    for sec in SECTIONS:
        y = H.section(p, y, sec[1], sec[2], para=sec[0] == "text")
    y += 6
    if p:
        p.comment(H.TX, y, [CREDITS], para=True, semi=True)
    return y + H.LINE * H.nlines([CREDITS]) + H.M


def main():
    bottom = build(None)
    p = H.Patch()
    p.cnv(H.YEL_X, H.YEL_Y, H.YEL_W, bottom - H.YEL_Y)
    p.cnv(H.PINK_X, H.PINK_TOP, H.PINK_W, bottom - H.PINK_TOP, bg=H.PINK)
    p.cnv(H.BLUE_X, H.BLUE_TOP, H.BLUE_W, bottom - H.BLUE_TOP, bg=H.BLUE)
    assert build(p) == bottom
    with open(OUT, "w") as f:
        f.write(f"#N canvas 348 20 820 {bottom + H.M} 12;\n")
        f.write("\n".join(p.lines) + "\n")
        f.write("\n".join(p.conns) + "\n")
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
