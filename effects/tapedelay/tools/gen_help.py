#!/usr/bin/env python3
"""Generates pd/tapedelay~-help.pd in the layout of pd-help-layout (do not edit the patch by hand).

usage: python3 tools/gen_help.py      (make gen)
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "common", "tools"))
import helpdraw as H  # noqa: E402

OUT = os.path.join(HERE, "..", "pd", "tapedelay~-help.pd")

SECTIONS = [
    ("text", "tapedelay~", [
        "Airwindows TapeDelay2 by Chris Johnson as a Pd object: a tape echo that changes its time by "
        "the speed of a full tape loop - turning time while it plays wobbles like a tape deck. The "
        "regeneration runs through a band-pass inside the loop (freq, reso), so every repeat comes "
        "out a little darker or thinner than the one before. The flutter follows the level of the "
        "input and is therefore irregular.",
        "A send effect by default (mix 127, wet only). [tapedelay~ insert] starts with mix 64: dry and "
        "wet both at full level, the echo only adds (as the plugin's 0.5). Light enough for the Bela.",
        "In epsp it is the effect TAPEDLY of the FX track (SEND 1 and SEND 2)."]),
    ("lines", "Inlets", [
        "1: signal left (or mono), messages",
        "2: signal right (not connected: the left alone)",
        "3: messages (the same set as inlet 1)"]),
    ("lines", "Outlets", [
        "1, 2: signal left, right",
        "3: messages - value <control> <v> <text> (answer to get),",
        "  dump tapedelay t r f q fl m, display <title> <text>",
        "  on every change (for the Launchkey display)"]),
    ("lines", "Controls (all 0..127)", [
        "time: the delay, 0 = 77 ms .. 127 = 2 s (default 43,",
        "  about 350 ms; at 48 kHz a little longer)",
        "regen: the feedback, squared (default 64 = 25 %)",
        "freq: the band-pass in the loop and at the output",
        "  (default 64)",
        "reso: its resonance (default 0)",
        "flutter: the wobble, following the input (default 0)",
        "mix: 0 dry only, 64 dry and wet both full, 127 wet only",
        "  (default 127, insert 64)"]),
    ("lines", "Messages", [
        "<control> <v>: set a control",
        "get <control>: -> value <control> <v> <text>",
        "dump: -> dump tapedelay ..., the same message restores it",
        "defaults / reset: the defaults of the mode",
        "send / insert: mix 127 / 64",
        "clear: empties the tape",
        "print: the controls to the Pd window"]),
]
CREDITS = ("Credits: TapeDelay2 by Chris Johnson (airwindows, MIT license, github.com/airwindows/airwindows) "
           "as a Pd object with help by Claude")


def build(p):
    y = H.YEL_Y + H.M
    if p:
        p.heading(H.CX, y, "tapedelay~", 22)
        p.heading(H.CX, y + 36, "Airwindows TapeDelay2 as a send effect", 16)
    y += 80
    if p:
        a = p.obj(H.CX, y, "adc~")
        ob = p.obj(H.CX, y + 40, "tapedelay~")
        p.comment(H.CX + 130, y + 40, ["<- time, regen, freq, reso, flutter, mix: see below"])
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
