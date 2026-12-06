#!/usr/bin/env python3
"""Generates pd/epsfx~-help.pd in the layout of pd-help-layout (do not edit the patch by hand).

usage: python3 tools/gen_help.py      (make gen)
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "pd", "epsfx~-help.pd")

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
PINK, YELLOW, BLUE = "#ffcfd6", "#fafaf2", "#1e3791"

OBJ, SHORT = "epsfx~", "epsfx"
BUS = f"{DOLLAR}0-{SHORT}"
SUBTITLE = "the effects of the Ensoniq EPS-16 PLUS on their own"

ABOUT = [
    "epsfx~ runs the effects of the EPS-16 PLUS: the 13 in its ROM and every effect file "
    "(EFE type 24, also inside disk images) in the library folder, on the model of the ES5510 "
    "effect chip that eps~ uses. The ROM and the OS of your EPS must be in the library: the "
    "two ROM dumps (*.u27, *.u28, or both as eps16plus-rom.bin) and the OS v1.30 "
    "(eps16plus-os.efe or the OS EFE as it is). Nothing of Ensoniq is part of the object.",
    "As a send effect it is 100 % wet by default (mix 127): put it on an aux send, the mixer "
    "adds the dry signal. mix 0..127 blends towards the dry input for an insert.",
    "Efficient: the 68000 of the EPS only runs when an effect loads, a parameter changes and "
    "77 times a second for the effect's own control routine. The chip sleeps when the input "
    "has been silent for longer than its delay memory and the output stands still (idle 1, "
    "the default, outlet 2 says asleep 1 or 0). On a machine with more than one core the chip "
    "runs on a core of its own, one block later (thread 1, the default there - the Bela Gem "
    "has 4).",
]
ARGS = [
    "1: the library folder (relative to the patch, ~/... or /...)",
    "2: 1 (default) or 2 stereo pairs in: FX1, or FX1 and FX2",
    "  as the EPS has them (the order of the two does not matter)",
]
INLETS = [
    "0: signal FX1 left  ,  messages",
    "1: signal FX1 right",
    "2, 3: signal FX2 left, right (with 2 pairs)",
]
OUTLETS = [
    "0: signal left  ,  1: signal right",
    "2: effect <n> <name> <rate> <parameters>  ,  then for each",
    "  var / param <k> <name> <value> <text> <lo> <hi>",
    "  source <n> <name> <category> (list)  ,  asleep 0/1",
    "  status <thread> <idle> <asleep> <overruns> <cores>",
]
MESSAGES = [
    "library <folder>: read the ROM, the OS and the effect files",
    "list: all effects (source ...), each once, by category (how",
    "  they use FX1 / FX2: SINGLE, PRE+REVERB, CHAIN, PARALLEL,",
    "  SPECIAL, OTHER; own ones: FXCAT.TXT in the library, as eps~)",
    "rom <n>: ROM effect 1-13  ,  load <n> / load <name>",
    "step 1 / step -1: the next / previous effect  ,  unload",
    "var <n>: variation n  ,  var step 1 / -1: the next / prev.",
    "param <k> <value>  ,  param127 <k> <0-127>: parameter k",
    "params: the parameters again (outlet 2)",
    "mix <0-127>: 127 wet only (default), 0 dry only",
    "bypass 0/1: the input passes, the chip stops",
    "idle 0/1: sleep when silent (default 1)",
    "thread 0/1: the chip on a core of its own (1 block later)",
    "wheel pedal xctrl pressure volume <0-127>, bend <0-127, 64",
    "  centre>, sustain 0/1: the effect's mod sources",
    "write <file>: the effect as it is now, as an EFE (type 24)",
    "status: thread, idle, asleep, overruns, cores",
]
CREDITS = [
    "Credits: Modelled on the ES5510 emulation of MAME (Christian",
    "Brunschen, BSD-3) and the 68000 core Musashi (Karl Stenerud,",
    "MIT) - the effects and the OS are those of your EPS-16 PLUS.",
    "With help by Claude. Reference: vrs23-clap.wav",
]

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
        return self.add(f"#X obj {x} {y} cnv {sel} {w} {h} empty empty {lbl} {xo} {yo} 0 {fs} {bg} #000000 0;")

    def heading(self, x, y, text, fs):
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



NPAR = 8                                   # parameter boxes p0..p7 (param <k> <value> reaches all)
MAIN = [("rom", 1, 13, "rom"), ("effect", 1, 999, "load"), ("var", 0, 99, "var"), ("mix", 0, 127, "mix")]
MODS = ["wheel", "pedal", "xctrl", "pressure"]
UTIL = ["list", "step 1", "step -1", "var step 1", "params", "status", "bypass 1", "bypass 0", "unload"]
PARAM_TEXT = [
    "p0 .. p7: the parameters of the loaded effect, 0-127 over each one's own range (param127 "
    "<k> <0-127>). After a load and after every change the boxes and the name and value "
    "beside them follow what the effect reports. Effects with more than 8 parameters: param "
    "<k> <value> in the effect's own unit reaches all of them. The variation is a parameter "
    "too (var).",
]
MOD_TEXT = [
    "wheel, pedal, xctrl, pressure: the mod sources the effect can use (as the keyboard of the "
    "EPS sends them). Which parameter they move is part of the effect, e.g. the wheel on the "
    "rotating speaker of a ROM effect.",
]


def show_subpatch(p, x, y):
    """[pd show]: what outlet 2 reports goes into the boxes (effect, name, p0..p7, asleep)"""
    L, C = [], []

    def add(t):
        L.append(t)
        return len(L) - 1
    r = add(f"#X obj 20 20 r {DOLLAR}0-{SHORT}-out;")
    rt = add("#X obj 20 50 route effect param var asleep;")
    C.append((r, 0, rt, 0))
    ue = add("#X obj 20 80 unpack f s;")
    C.append((rt, 0, ue, 0))
    se = add(f"#X msg 20 110 set {DOLLAR}1;")
    sn = add(f"#X msg 100 110 set {DOLLAR}1;")
    C += [(ue, 0, se, 0), (ue, 1, sn, 0)]
    oe = add(f"#X obj 20 140 s {DOLLAR}0-n-effect;")
    C.append((se, 0, oe, 0))
    on = add(f"#X obj 100 140 s {DOLLAR}0-name;")
    C.append((sn, 0, on, 0))
    sl = add(f"#X obj 600 80 s {DOLLAR}0-asleep;")
    C.append((rt, 3, sl, 0))
    rk = add("#X obj 200 80 route " + " ".join(str(k) for k in range(NPAR)) + ";")
    C += [(rt, 1, rk, 0), (rt, 2, rk, 0)]
    for k in range(NPAR):
        x0 = 200 + k * 150
        u = add(f"#X obj {x0} 120 unpack s f s f f;")
        C.append((rk, k, u, 0))
        pk = add(f"#X obj {x0} 150 pack f f f;")
        C += [(u, 1, pk, 0), (u, 3, pk, 1), (u, 4, pk, 2)]
        ex = add(f"#X obj {x0} 180 expr int(({DOLLAR}f1-{DOLLAR}f2)*127/max(1 {COMMA} {DOLLAR}f3-{DOLLAR}f2)+0.5);")
        C.append((pk, 0, ex, 0))
        m1 = add(f"#X msg {x0} 210 set {DOLLAR}1;")
        C.append((ex, 0, m1, 0))
        C.append((m1, 0, add(f"#X obj {x0} 240 s {DOLLAR}0-n-p{k};"), 0))
        m2 = add(f"#X msg {x0} 270 set {DOLLAR}1;")
        C.append((u, 0, m2, 0))
        C.append((m2, 0, add(f"#X obj {x0} 300 s {DOLLAR}0-pn-{k};"), 0))
        m3 = add(f"#X msg {x0 + 70} 270 set {DOLLAR}1;")
        C.append((u, 2, m3, 0))
        C.append((m3, 0, add(f"#X obj {x0 + 70} 330 s {DOLLAR}0-pt-{k};"), 0))
    body = ["#N canvas 0 0 1450 380 show 0;"] + L + [f"#X connect {a} {o} {b} {i};" for a, o, b, i in C]
    return p.add("\n".join(body) + f"\n#X restore {x} {y} pd show;")


def controls_row(p, yy, items, bus):
    """four number boxes (label above) -> message -> one [s] below them"""
    snd = p.obj(CX + 410, yy + 50, f"s {bus}")
    for c, (nm, lo, hi, msg) in enumerate(items):
        a = p.add(f"#X floatatom {CX + c * 105} {yy} 4 {lo} {hi} 2 {nm} {DOLLAR}0-n-{nm} - 0;")
        m = p.msg(CX + c * 105, yy + 24, f"{msg} {DOLLAR}1")
        p.conn(a, 0, m, 0)
        p.conn(m, 0, snd, 0)


def build():
    y_title = YEL_Y + 16
    y_demo = 110
    y_main = y_demo + 140
    y_par = y_main + 2 * 90
    y_names = y_par + 28 + 2 * 90
    y_ptext = y_names + 22 + 4 * 24 + 6
    y_objs = y_ptext + LINE * nlines(PARAM_TEXT) + GAP + 24
    y = y_objs + 320
    plan = []
    for args in [("epsfx~", ABOUT, True), ("Arguments", ARGS, False), ("Inlets", INLETS, False),
                 ("Outlets", OUTLETS, False), ("Messages", MESSAGES, False),
                 ("Mod sources", MOD_TEXT, True)]:
        plan.append((args, y))
        y = section(None, y, *args)
    y_credits = y
    bottom = y_credits + 24 + LINE * len(CREDITS) + 20

    p = Patch()
    p.cnv(YEL_X, YEL_Y, YEL_W, bottom - YEL_Y)
    p.cnv(PINK_X, PINK_TOP, PINK_W, bottom - PINK_TOP, bg=PINK)
    p.cnv(BLUE_X, BLUE_TOP, BLUE_W, bottom - BLUE_TOP, bg=BLUE)
    p.heading(CX, y_title, OBJ, 22)
    p.heading(CX, y_title + 36, SUBTITLE, 16)

    # ---- demo row (as in sverb~ and vrs23~) ----
    t = p.add(f"#X obj {CX} {y_demo} tgl 19 0 empty empty empty 0 -10 0 12 #fcfcfc #000000 #000000 0 1;")
    me = p.obj(CX, y_demo + 28, "metro 2000")
    hb = p.add(f"#X obj {CX + 6} {y_demo + 56} bng 19 250 50 0 empty empty empty 17 7 0 10 #fcfcfc #000000 #000000;")
    hs = p.obj(CX, y_demo + 86, f"s {DOLLAR}0-clap")
    p.conn(t, 0, me, 0)
    p.conn(me, 0, hb, 0)
    p.conn(hb, 0, hs, 0)
    p.comment(CX + 30, y_demo, ["<- clap every 2 s"])
    p.comment(CX + 30, y_demo + 56, ["<- play the clap"])
    us = p.obj(CX + 180, y_demo + 100, f"s {BUS}")
    for i, u in enumerate(UTIL):
        m = p.msg(CX + 180 + (i % 3) * 85, y_demo + (i // 3) * 30, u)
        p.conn(m, 0, us, 0)
    p.add(f"#X obj {CX + 450} {y_demo} tgl 19 0 empty {DOLLAR}0-asleep asleep 0 -10 0 12 #fcfcfc #000000 #000000 0 1;")

    # ---- effect and mod sources ----
    controls_row(p, y_main, MAIN, BUS)
    p.add(f"#X symbolatom {CX + 410} {y_main} 12 0 0 2 effect {DOLLAR}0-name - 0;")
    controls_row(p, y_main + 90, [(m, 0, 127, m) for m in MODS], BUS)

    # ---- parameters of the effect ----
    p.heading(CX, y_par, "Parameters of the effect", 14)
    for row in range(2):
        yy = y_par + 28 + row * 90
        controls_row(p, yy, [(f"p{k}", 0, 127, f"param127 {k}") for k in range(row * 4, row * 4 + 4)], BUS)
    p.comment(CX, y_names, ["name and value of p0 .. p3  |  p4 .. p7"])
    for k in range(NPAR):
        c, r = divmod(k, 4)
        x0, yy = CX + c * 250, y_names + 22 + r * 24
        p.add(f"#X symbolatom {x0} {yy} 14 0 0 0 - {DOLLAR}0-pn-{k} - 0;")
        p.add(f"#X symbolatom {x0 + 125} {yy} 10 0 0 0 - {DOLLAR}0-pt-{k} - 0;")
    p.comment(TX, y_ptext, PARAM_TEXT, para=True)

    # ---- object area: the reference clap through epsfx~ ----
    yo = y_objs
    p.comment(CX + 200, yo, ["reference: vrs23-clap.wav"])
    lb = p.obj(CX + 200, yo + 26, "loadbang")
    f0 = p.obj(CX + 280, yo + 26, f"f {DOLLAR}0")
    rd = p.msg(CX + 200, yo + 52, f"read -resize vrs23-clap.wav {DOLLAR}1-clap")
    sf = p.obj(CX + 200, yo + 78, "soundfiler")
    up = p.obj(CX + 280, yo + 104, "unpack f")
    pk = p.obj(CX + 200, yo + 130, "pack f f")
    ex = p.obj(CX + 200, yo + 156, f"expr {DOLLAR}f1 {SEMI} {DOLLAR}f1/{DOLLAR}f2*1000")
    pk2 = p.obj(CX + 200, yo + 192, "pack f f")
    p.obj(CX + 300, yo + 192, f"array define {DOLLAR}0-clap")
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
    fx = p.obj(CX, yo + 216, f"{OBJ} eps-lib")
    p.conn(tr, 0, fx, 0)
    p.conn(tr, 0, fx, 1)
    p.conn(rb, 0, fx, 0)
    gl = p.obj(CX, yo + 250, "*~ 0.3")
    gr = p.obj(CX + 60, yo + 250, "*~ 0.3")
    dry = p.obj(CX + 120, yo + 250, "*~ 0.3")
    p.conn(tr, 0, dry, 0)
    dac = p.obj(CX, yo + 284, "dac~")
    p.conn(fx, 0, gl, 0)
    p.conn(fx, 1, gr, 0)
    p.conn(gl, 0, dac, 0)
    p.conn(gr, 0, dac, 1)
    p.conn(dry, 0, dac, 0)
    p.conn(dry, 0, dac, 1)
    pr = p.obj(CX + 220, yo + 250, f"print {SHORT}")
    so = p.obj(CX + 220, yo + 276, f"s {BUS}-out")
    p.conn(fx, 2, pr, 0)
    p.conn(fx, 2, so, 0)
    show_subpatch(p, CX + 320, yo + 250)
    p.comment(TX + 110, yo + 216, ["<- eps-lib: the library beside this patch"])

    for args, yy in plan:
        section(p, yy, *args)
    p.heading(CX, y_credits, "Credits", 14)
    p.comment(TX, y_credits + 24, CREDITS)

    head = f"#N canvas 348 20 820 {bottom + M} 12;"
    open(OUT, "w").write("\n".join([head] + p.lines + p.conns) + "\n")
    print("wrote", os.path.normpath(OUT))


if __name__ == "__main__":
    build()
