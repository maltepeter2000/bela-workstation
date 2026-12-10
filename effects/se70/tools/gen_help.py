#!/usr/bin/env python3
"""Generates pd/se70~-help.pd in the layout of the other effects (../dep5/tools/rlfx_help.py, pd-help-layout):
demo row with the reference clap, the algorithm / preset / level boxes, the object with its info outlet, then the
reference sections. Do not edit the patch.

usage: python3 tools/gen_help.py      (make gen)
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "dep5", "tools"))
import rlfx_help as H  # noqa: E402
from rlfx_help import Patch, section, CX, TX, M, YEL_X, YEL_Y, YEL_W, PINK_X, PINK_TOP, PINK_W, BLUE_X, BLUE_TOP, BLUE_W, \
    DOLLAR, COMMA, SEMI, LINE, nlines, PINK, BLUE, WIDGET, INK  # noqa: E402

OUT = os.path.join(HERE, "..", "pd", "se70~-help.pd")
BUS = f"{DOLLAR}0-se70"

INLETS = [
    "0: signal left (mono)  ,  messages",
    "1: signal right. Not connected: mono (the left input",
    "  feeds both sides)",
    "2: messages (the same as inlet 0)",
]
OUTLETS = [
    "0: signal left  ,  1: signal right",
    "2: value <param> <0-127> <raw> <text>  ,  dump se70 ...",
    "  display <title> <text> on every change",
    "  algo <n> <name>  ,  preset <bank> <n> <name>",
    "  param <n> <name> <lo> <hi> <raw> <text>  (params)",
    "  entry <n> <name>  ,  ready 1|0  ,  status ...",
]
MESSAGES = [
    "<param> <0-127>: a parameter of the current algorithm,",
    "  e.g. revtime 40 (the names: params or print)",
    "val <param> <raw>: in the unit's steps, e.g. val revtime 30",
    "p <n> <raw>  ,  ctl <n> <0-127>: by number, 1 = the first",
    "get <param>: answers value <param> ...",
    "params: one param line per parameter of the algorithm",
    "algo <1-45>: the algorithm with its initial settings",
    "preset <1-100>  ,  guitar <1-100>: factory presets",
    "step <+1|-1>: next / previous in the last bank",
    "list: the last bank  ,  algos: the 45 algorithms",
    "level <0-100>: master level  ,  input <0-100>: INPUT knob",
    "dump: answers dump se70 <algorithm> <raw ...>, restores",
    "bypass 0|1  ,  library <folder>  ,  print",
    "status: answers status <ready> <algo> <bypass> <jit>",
]
ROM = [
    "se70~ runs the firmware of the SE-70 (1.01 or 1.03), and the ROM is not part of it: put the 512 KiB "
    "image of your unit (IC29, 27C4001) beside the patch, any name ending in .bin, or into the folder given as "
    "argument: [se70~ roms] or library roms.",
    "At every start the firmware runs its own factory reset (about 15 s of emulated time, around a second "
    "on the Mac) on a thread of its own. Until it is ready the input passes unchanged, then outlet 2 says "
    "ready 1 and the object loads standard preset 1. The presets come from the same ROM.",
    "Mac only. The object links Gearmulator's libraries; the README says how they are built.",
]
PARAMS = [
    "Each of the 45 algorithms has its own parameters (up to 92 in the guitar multis). The names are the "
    "plugin's, lower case, without the algorithm prefix: revtime, predelay, effectlevel ... When two blocks "
    "of a multi use the same name, the block goes first: reverb.level, chorus.rate. params lists them with "
    "their raw range, print shows them in the Pd window.",
    "<param> <0-127> spreads 0-127 over the raw range. val takes the raw step, as the unit counts it. A "
    "parameter of another algorithm is not there: load the algorithm (or a preset that uses it) first.",
    "A preset or an algorithm reprograms the DSP: the effect mutes for a moment and its tail is cut, as on "
    "the unit. Parameters change without a break.",
]
HOW = [
    "Not a model of the sound but of the unit: Gearmulator (The Usual Suspects, OL-3S) emulates the Hitachi "
    "H8/510 CPU with the SE-70's own firmware, the Roland CSP DSP running the firmware's programs (translated "
    "to native code by a JIT), the converters, the analog stages and the distortion circuit around them.",
    "A parameter reaches the firmware as the plugin's editor sends it: an edit of the patch record that the "
    "firmware applies itself. Presets and dumps go in as the whole record and a sound change request.",
    "With the JIT it takes about 4 % of a core on the Mac (less than dep5~). If this Pd may not create "
    "executable code (an app signed with the hardened runtime and without the JIT entitlement) the object "
    "says so in the Pd window and runs the DSP on its interpreter: about four times the CPU. status ends with "
    "jit 1 or 0.",
    "The direct sound runs through the unit as well: the mix is the algorithm's direct and effect level.",
]
CREDITS = [
    "Credits: Modelled on Gearmulator's OL-3S (The Usual",
    "Suspects, GPL-3.0) with help by Claude. skpreset from",
    "skandrums-pd (CC0). Reference: vrs23-clap.wav",
]
PRESETS = [
    "Choose slot 0-15: the current slot is stored, the new one loaded. An empty slot takes the current sound. "
    "A slot keeps the dump (algorithm and raw values) in [text define -k se70-slots], saved with this patch.",
]


def layout(p, y):
    for title, lines, para in [("Inlets", INLETS, False), ("Outlets", OUTLETS, False),
                               ("Messages", MESSAGES, False), ("Parameters", PARAMS, True),
                               ("The ROM", ROM, True)]:
        y = section(p, y, title, lines, para)
    y_pre = y
    if p:
        p.heading(CX, y, "Presets", 14)
        ys = y + 28
        hr = p.add(f"#X obj {CX} {ys} hradio 19 1 0 16 empty empty empty 0 -8 0 10 {WIDGET} {INK} {INK} 0;")
        ro = p.obj(CX + 160, ys + 30, f"r {BUS}-out")
        sk = p.obj(CX, ys + 56, "skpreset se70-slots")
        p.obj(CX + 240, ys + 56, "text define -k se70-slots")
        sks = p.obj(CX, ys + 82, f"s {BUS}")
        p.conn(hr, 0, sk, 1)
        p.conn(ro, 0, sk, 0)
        p.conn(sk, 0, sks, 0)
        p.comment(TX, ys + 110, PRESETS, para=True)
    y = y_pre + 28 + 110 + LINE * nlines(PRESETS) + 14
    y = section(p, y, "How it works", HOW, True)
    if p:
        p.heading(CX, y, "Credits", 14)
        p.comment(TX, y + 24, CREDITS)
    return y + 24 + LINE * len(CREDITS) + 20


def build():
    y_title = YEL_Y + 16
    y_demo = 110
    y_ctl = y_demo + 130
    y_obj = y_ctl + 150
    y_sections = y_obj + 360
    bottom = layout(None, y_sections)
    p = Patch()
    p.cnv(YEL_X, YEL_Y, YEL_W, bottom - YEL_Y)
    p.cnv(PINK_X, PINK_TOP, PINK_W, bottom - PINK_TOP, bg=PINK)
    p.cnv(BLUE_X, BLUE_TOP, BLUE_W, bottom - BLUE_TOP, bg=BLUE)
    p.heading(CX, y_title, "se70~", 22)
    p.heading(CX, y_title + 36, "Boss SE-70 - its own firmware on Gearmulator (Mac)", 16)

    # demo row: clap every 2 s, utility messages
    t = p.add(f"#X obj {CX} {y_demo} tgl 19 0 empty empty empty 0 -10 0 12 {WIDGET} {INK} {INK} 0 1;")
    me = p.obj(CX, y_demo + 28, "metro 2000")
    hb = p.add(f"#X obj {CX + 6} {y_demo + 56} bng 19 250 50 0 empty empty empty 17 7 0 10 {WIDGET} {INK} {INK};")
    hs = p.obj(CX, y_demo + 86, f"s {DOLLAR}0-clap")
    p.conn(t, 0, me, 0)
    p.conn(me, 0, hb, 0)
    p.conn(hb, 0, hs, 0)
    p.comment(CX + 30, y_demo, ["<- clap every 2 s"])
    p.comment(CX + 30, y_demo + 56, ["<- play the clap"])
    us = p.obj(CX + 430, y_demo + 86, f"s {BUS}")
    for i, u in enumerate(["params", "print", "dump", "algos", "list", "status"]):
        m = p.msg(CX + 170 + (i % 3) * 85, y_demo + 28 + (i // 3) * 30, u)
        p.conn(m, 0, us, 0)

    # algorithm, presets, level, input
    yc = y_ctl
    cs = p.obj(CX + 430, yc + 100, f"s {BUS}")
    for c, (label, msg, lo, hi, rcv) in enumerate([("algo", "algo", 1, 45, "algonum"), ("preset", "preset", 1, 100, "-"),
                                                   ("guitar", "guitar", 1, 100, "-"), ("level", "level", 0, 100, "-")]):
        a = p.add(f"#X floatatom {CX + c * 105} {yc} 4 {lo} {hi} 2 {label} "
                  f"{DOLLAR + '0-' + rcv if rcv != '-' else '-'} - 0;")
        m = p.msg(CX + c * 105, yc + 26, f"{msg} {DOLLAR}1")
        p.conn(a, 0, m, 0)
        p.conn(m, 0, cs, 0)
    sa = p.add(f"#X symbolatom {CX} {yc + 60} 24 0 0 0 - {DOLLAR}0-algoname - 0;")
    del sa
    sp = p.add(f"#X symbolatom {CX + 210} {yc + 60} 16 0 0 0 - {DOLLAR}0-presetname - 0;")
    del sp
    s1 = p.msg(CX, yc + 96, "step -1")
    s2 = p.msg(CX + 70, yc + 96, "step 1")
    ex = p.msg(CX + 140, yc + 96, "revtime 60")
    ex2 = p.msg(CX + 240, yc + 96, "val effectlevel 50")
    for m in (s1, s2, ex, ex2):
        p.conn(m, 0, cs, 0)

    # the object
    yo = y_obj
    p.comment(CX + 200, yo, ["reference: vrs23-clap.wav"])
    lb = p.obj(CX + 200, yo + 26, "loadbang")
    f0 = p.obj(CX + 280, yo + 26, f"f {DOLLAR}0")
    rd = p.msg(CX + 200, yo + 52, f"read -resize vrs23-clap.wav {DOLLAR}1-clap")
    sf = p.obj(CX + 200, yo + 78, "soundfiler")
    up = p.obj(CX + 280, yo + 104, "unpack f")
    pk = p.obj(CX + 200, yo + 130, "pack f f")
    exr = p.obj(CX + 200, yo + 156, f"expr {DOLLAR}f1 {SEMI} {DOLLAR}f1/{DOLLAR}f2*1000")
    pk2 = p.obj(CX + 200, yo + 182, "pack f f")
    p.obj(CX + 300, yo + 182, f"array define {DOLLAR}0-clap")
    for a, ao, b, bi in [(lb, 0, f0, 0), (f0, 0, rd, 0), (rd, 0, sf, 0), (sf, 0, pk, 0), (sf, 1, up, 0),
                         (up, 0, pk, 1), (pk, 0, exr, 0), (exr, 0, pk2, 0), (exr, 1, pk2, 1)]:
        p.conn(a, ao, b, bi)
    rh = p.obj(CX, yo, f"r {DOLLAR}0-clap")
    li = p.obj(CX, yo + 26, "list")
    vm = p.msg(CX, yo + 52, f"0 {COMMA} {DOLLAR}1 {DOLLAR}2")
    vl = p.obj(CX, yo + 78, "vline~")
    tr = p.obj(CX, yo + 104, f"tabread4~ {DOLLAR}0-clap")
    for a, ao, b, bi in [(rh, 0, li, 0), (pk2, 0, li, 1), (li, 0, vm, 0), (vm, 0, vl, 0), (vl, 0, tr, 0)]:
        p.conn(a, ao, b, bi)
    rb = p.obj(CX + 140, yo + 104, f"r {BUS}")
    sv = p.obj(CX, yo + 136, "se70~")
    p.conn(tr, 0, sv, 0)
    p.conn(rb, 0, sv, 2)
    gl = p.obj(CX, yo + 170, "*~ 0.5")
    gr = p.obj(CX + 60, yo + 170, "*~ 0.5")
    dac = p.obj(CX, yo + 204, "dac~")
    p.conn(sv, 0, gl, 0)
    p.conn(sv, 1, gr, 0)
    p.conn(gl, 0, dac, 0)
    p.conn(gr, 0, dac, 1)
    pr = p.obj(CX + 200, yo + 216, "print se70")
    so = p.obj(CX + 200, yo + 242, f"s {BUS}-out")
    p.conn(sv, 2, pr, 0)
    p.conn(sv, 2, so, 0)
    # [pd names]: algo / preset answers -> the boxes (set, so they do not send again)
    sub = ["#N canvas 0 0 600 260 names 0;",
           f"#X obj 20 20 r {DOLLAR}0-se70-out;",
           "#X obj 20 50 route algo preset;",
           "#X obj 20 80 unpack f s;",
           f"#X msg 20 110 set {DOLLAR}1;",
           f"#X msg 120 110 set {DOLLAR}1;",
           f"#X obj 20 140 s {DOLLAR}0-algonum;",
           f"#X obj 120 170 s {DOLLAR}0-algoname;",
           "#X obj 300 80 unpack s f s;",
           f"#X msg 400 110 set {DOLLAR}1;",
           f"#X obj 400 140 s {DOLLAR}0-presetname;",
           "#X connect 0 0 1 0;", "#X connect 1 0 2 0;", "#X connect 2 0 3 0;", "#X connect 2 1 4 0;",
           "#X connect 3 0 5 0;", "#X connect 4 0 6 0;", "#X connect 1 1 7 0;", "#X connect 7 2 8 0;",
           "#X connect 8 0 9 0;"]
    p.add("\n".join(sub) + f"\n#X restore {CX + 110} {yo + 136} pd names;")
    p.comment(TX, yo + 270, ["Right inlet not connected: mono in, stereo out. The",
                             "direct sound comes out of the unit (direct level of the",
                             "algorithm). The ROM: beside this help, see The ROM."])

    assert layout(p, y_sections) == bottom
    head = f"#N canvas 348 20 820 {bottom + M} 12;"
    open(OUT, "w").write("\n".join([head] + p.lines + p.conns) + "\n")
    print("wrote", os.path.normpath(OUT))


if __name__ == "__main__":
    build()
