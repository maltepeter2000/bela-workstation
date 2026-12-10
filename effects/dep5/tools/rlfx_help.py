#!/usr/bin/env python3
"""The help patches of dep5~ and re3~ (effects/dep5/tools/gen_help.py, effects/re3/tools/gen_help.py) in the
layout of pd-help-layout, the effect form of sverb~ and vrs23~: demo row with the reference clap, the main
controls as number boxes, the factory memories, then the reference sections and blocks for the other controls.

    import rlfx_help
    rlfx_help.write(out_path, cfg)      cfg: a dict, see dep5's gen_help.py
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "common", "tools"))
from style import PINK, YELLOW, BLUE, INK, WIDGET  # noqa: E402

BS = chr(92)
SEMI, COMMA, DOLLAR, SPACE = BS + ";", BS + ",", BS + "$", BS + " "
M = 20
YEL_X, YEL_Y, YEL_W = 2 * M, M, 700
PINK_X, PINK_W, PINK_TOP = M, M, YEL_Y + 3 * M
BLUE_W = 200
BLUE_X = YEL_X + YEL_W + M - BLUE_W
BLUE_TOP = PINK_TOP + 3 * M
CX = YEL_X + M
LBL = 24
TX = CX + LBL - 2
LINE = 16
MAXCH = 62
GAP = 4


def esc(s):
    return s.replace(",", " " + COMMA).replace(";", SEMI).replace("$", DOLLAR)


class Patch:
    def __init__(self):
        self.lines, self.conns = [], []

    def add(self, t):
        self.lines.append(t)
        return len(self.lines) - 1

    def conn(self, a, ao, b, bi):
        self.conns.append(f"#X connect {a} {ao} {b} {bi};")

    def obj(self, x, y, t):
        return self.add(f"#X obj {x} {y} {t};")

    def msg(self, x, y, t):
        return self.add(f"#X msg {x} {y} {t};")

    def cnv(self, x, y, w, h, lbl="empty", xo=20, yo=12, fs=30, bg=YELLOW, sel=19):
        return self.add(f"#X obj {x} {y} cnv {sel} {w} {h} empty empty {lbl} {xo} {yo} 0 {fs} {bg} {INK} 0;")

    def heading(self, x, y, text, fs):
        assert "," not in text and ";" not in text, text
        return self.cnv(x, y, 10, 10, text.replace(" ", SPACE), LBL, 6, fs, BLUE, 10)

    def comment(self, x, y, lines, para=False):
        if not para:
            assert all(len(l) <= MAXCH for l in lines), [l for l in lines if len(l) > MAXCH]
        return self.add(f"#X text {x} {y} " + (" " + SEMI + " ").join(esc(l) for l in lines)
                        + f", f {MAXCH + 2};")


def wrap(t, w=MAXCH):
    out, cur = [], ""
    for word in t.split():
        if cur and len(cur) + 1 + len(word) > w:
            out.append(cur)
            cur = word
        else:
            cur = (cur + " " + word).strip()
    return out + [cur]


def nlines(paras):
    return sum(len(wrap(t)) for t in paras)


def section(p, y, title, lines, para=False):
    if p:
        p.heading(CX, y, title, 14)
        p.comment(TX, y + 24, lines, para)
    n = nlines(lines) if para else len(lines)
    return y + 24 + LINE * n + 14


def boxes(p, y, names, bus):
    """number boxes 0-127 in rows of four, each into [<name> $1( -> the bus"""
    for k in range(0, len(names), 4):
        row = names[k:k + 4]
        if p:
            snd = p.obj(CX + 430, y + 24, f"s {bus}")
            for c, nm in enumerate(row):
                a = p.add(f"#X floatatom {CX + c * 105} {y} 4 0 127 2 {nm} {DOLLAR}0-n-{nm} - 0;")
                m = p.msg(CX + c * 105, y + 24, f"{nm} {DOLLAR}1")
                p.conn(a, 0, m, 0)
                p.conn(m, 0, snd, 0)
        y += 60
    return y


def draw_block(p, title, names, examples, paras, y, bus):
    if p:
        p.heading(CX, y, title, 14)
    y += 28
    if names:
        y = boxes(p, y + 12, names, bus) - 8
    if examples:
        if p:
            sp = p.obj(CX + 430, y, f"s {bus}")
            for i, txt in enumerate(examples):
                r, c = divmod(i, 3)
                m = p.msg(CX + c * 140, y + 30 * r, txt)
                p.conn(m, 0, sp, 0)
        y += 30 * ((len(examples) + 2) // 3) + 4
    if paras:
        if p:
            p.comment(TX, y, paras, para=True)
        y += LINE * nlines(paras) + GAP
    return y + 10


def values_subpatch(p, x, y, short, names):
    """[pd values]: value <name> <0-127> ... from the object -> the number boxes, memory <n> <name> -> the name"""
    sub = ["#N canvas 0 0 900 300 values 0;",
           f"#X obj 20 20 r {DOLLAR}0-{short}-out;",
           "#X obj 20 50 route value memory;",
           "#X obj 20 80 route " + " ".join(names) + ";",
           "#X obj 650 80 unpack f s;",
           f"#X msg 650 110 set {DOLLAR}1;",
           f"#X msg 720 110 set {DOLLAR}1;",
           f"#X obj 650 140 s {DOLLAR}0-memnum;",
           f"#X obj 720 170 s {DOLLAR}0-memname;"]
    conns = ["#X connect 0 0 1 0;", "#X connect 1 0 2 0;", "#X connect 1 1 3 0;",
             "#X connect 3 0 4 0;", "#X connect 3 1 5 0;", "#X connect 4 0 6 0;", "#X connect 5 0 7 0;"]
    for i, n in enumerate(names):
        sub.append(f"#X obj {20 + (i % 12) * 52} {120 + (i // 12) * 90} unpack f;")
        sub.append(f"#X msg {20 + (i % 12) * 52} {145 + (i // 12) * 90} set {DOLLAR}1;")
        sub.append(f"#X obj {20 + (i % 12) * 52} {170 + (i // 12) * 90} s {DOLLAR}0-n-{n};")
        u, m, s = 8 + 3 * i, 9 + 3 * i, 10 + 3 * i
        conns += [f"#X connect 2 {i} {u} 0;", f"#X connect {u} 0 {m} 0;", f"#X connect {m} 0 {s} 0;"]
    return p.add("\n".join(sub + conns) + f"\n#X restore {x} {y} pd values;")


def write(out, cfg):
    OBJ, SHORT = cfg["obj"], cfg["short"]
    BUS = f"{DOLLAR}0-{SHORT}"
    names = [c[0] for c in cfg["controls"]]
    y_title = YEL_Y + 16
    y_demo = 110
    y_main = y_demo + 130
    y_mem = y_main + 2 * 60 + 6
    y_objs = y_mem + 90
    y_sections = y_objs + 330

    def layout(p):
        y = y_sections
        for title, lines, para in [("Inlets", cfg["inlets"], False), ("Outlets", cfg["outlets"], False),
                                   ("Messages", cfg["messages"], False),
                                   ("The ROM", cfg["rom"], True),
                                   ("Controls (raw range - default)", [c[1] for c in cfg["controls"]], True)]:
            y = section(p, y, title, lines, para)
        for b in cfg["blocks"]:
            y = draw_block(p, *b, y, BUS)
        y_pre = y
        if p:
            p.heading(CX, y, "Presets", 14)
            ys = y + 28
            hr = p.add(f"#X obj {CX} {ys} hradio 19 1 0 16 empty empty empty 0 -8 0 10 {WIDGET} {INK} {INK} 0;")
            ro = p.obj(CX + 160, ys + 30, f"r {BUS}-out")
            sk = p.obj(CX, ys + 56, f"skpreset {SHORT}-slots")
            p.obj(CX + 240, ys + 56, f"text define -k {SHORT}-slots")
            sks = p.obj(CX, ys + 82, f"s {BUS}")
            p.conn(hr, 0, sk, 1)
            p.conn(ro, 0, sk, 0)
            p.conn(sk, 0, sks, 0)
            p.comment(TX, ys + 110, cfg["presets"], para=True)
        y = y_pre + 28 + 110 + LINE * nlines(cfg["presets"]) + 14
        y = section(p, y, cfg["algo"][0], cfg["algo"][1], True)
        if p:
            p.heading(CX, y, "Credits", 14)
            p.comment(TX, y + 24, cfg["credits"])
        return y + 24 + LINE * len(cfg["credits"]) + 20

    bottom = layout(None)
    p = Patch()
    p.cnv(YEL_X, YEL_Y, YEL_W, bottom - YEL_Y)
    p.cnv(PINK_X, PINK_TOP, PINK_W, bottom - PINK_TOP, bg=PINK)
    p.cnv(BLUE_X, BLUE_TOP, BLUE_W, bottom - BLUE_TOP, bg=BLUE)
    p.heading(CX, y_title, OBJ, 22)
    p.heading(CX, y_title + 36, cfg["subtitle"], 16)

    # ---- demo row (as in sverb~ and vrs23~) ----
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
    for i, u in enumerate(cfg["util"]):
        m = p.msg(CX + 170 + (i % 3) * 85, y_demo + 28 + (i // 3) * 30, u)
        p.conn(m, 0, us, 0)

    boxes(p, y_main, cfg["main"], BUS)

    # ---- factory memories ----
    ym = y_mem
    p.comment(CX, ym, [f"factory memory 1-{cfg['memories']}:"])
    na = p.add(f"#X floatatom {CX + 200} {ym} 4 1 {cfg['memories']} 0 - {DOLLAR}0-memnum - 0;")
    nm = p.msg(CX + 200, ym + 26, f"memory {DOLLAR}1")
    sa = p.add(f"#X symbolatom {CX + 250} {ym} 24 0 0 0 - {DOLLAR}0-memname - 0;")
    st1 = p.msg(CX, ym + 26, "step -1")
    st2 = p.msg(CX + 70, ym + 26, "step 1")
    ls = p.msg(CX + 140, ym + 26, "list")
    ms = p.obj(CX + 430, ym + 52, f"s {BUS}")
    p.conn(na, 0, nm, 0)
    for m in (nm, st1, st2, ls):
        p.conn(m, 0, ms, 0)
    del sa

    # ---- object area ----
    yo = y_objs
    p.comment(CX + 200, yo, ["reference: vrs23-clap.wav"])
    lb = p.obj(CX + 200, yo + 26, "loadbang")
    f0 = p.obj(CX + 280, yo + 26, f"f {DOLLAR}0")
    rd = p.msg(CX + 200, yo + 52, f"read -resize vrs23-clap.wav {DOLLAR}1-clap")
    sf = p.obj(CX + 200, yo + 78, "soundfiler")
    up = p.obj(CX + 280, yo + 104, "unpack f")
    pk = p.obj(CX + 200, yo + 130, "pack f f")
    ex = p.obj(CX + 200, yo + 156, f"expr {DOLLAR}f1 {SEMI} {DOLLAR}f1/{DOLLAR}f2*1000")
    pk2 = p.obj(CX + 200, yo + 182, "pack f f")
    p.obj(CX + 300, yo + 182, f"array define {DOLLAR}0-clap")
    p.conn(lb, 0, f0, 0)
    p.conn(f0, 0, rd, 0)
    p.conn(rd, 0, sf, 0)
    p.conn(sf, 0, pk, 0)
    p.conn(sf, 1, up, 0)
    p.conn(up, 0, pk, 1)
    p.conn(pk, 0, ex, 0)
    p.conn(ex, 0, pk2, 0)
    p.conn(ex, 1, pk2, 1)

    rh = p.obj(CX, yo, f"r {DOLLAR}0-clap")
    li = p.obj(CX, yo + 26, "list")
    vm = p.msg(CX, yo + 52, f"0 {COMMA} {DOLLAR}1 {DOLLAR}2")
    vl = p.obj(CX, yo + 78, "vline~")
    tr = p.obj(CX, yo + 104, f"tabread4~ {DOLLAR}0-clap")
    p.conn(rh, 0, li, 0)
    p.conn(pk2, 0, li, 1)
    p.conn(li, 0, vm, 0)
    p.conn(vm, 0, vl, 0)
    p.conn(vl, 0, tr, 0)
    rb = p.obj(CX + 140, yo + 104, f"r {BUS}")
    sv = p.obj(CX, yo + 136, OBJ)
    p.conn(tr, 0, sv, 0)
    p.conn(rb, 0, sv, 2)
    gl = p.obj(CX, yo + 170, "*~ 0.3")
    gr = p.obj(CX + 60, yo + 170, "*~ 0.3")
    dry = p.obj(CX + 120, yo + 170, "*~ 0.3")
    dac = p.obj(CX, yo + 204, "dac~")
    p.conn(sv, 0, gl, 0)
    p.conn(sv, 1, gr, 0)
    p.conn(tr, 0, dry, 0)
    p.conn(gl, 0, dac, 0)
    p.conn(gr, 0, dac, 1)
    p.conn(dry, 0, dac, 0)
    p.conn(dry, 0, dac, 1)
    pr = p.obj(CX + 200, yo + 216, f"print {SHORT}")
    so = p.obj(CX + 200, yo + 242, f"s {BUS}-out")
    p.conn(sv, 2, pr, 0)
    p.conn(sv, 2, so, 0)
    values_subpatch(p, CX + 110, yo + 136, SHORT, names)
    p.comment(TX, yo + 270, cfg["demo_note"])

    assert layout(p) == bottom
    head = f"#N canvas 348 20 820 {bottom + M} 12;"
    open(out, "w").write("\n".join([head] + p.lines + p.conns) + "\n")
    print("wrote", os.path.normpath(out))
