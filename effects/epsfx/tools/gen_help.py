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
    "  source <n> <name> <folder> (list)  ,  asleep 0/1",
    "  status <thread> <idle> <asleep> <overruns> <cores>",
]
MESSAGES = [
    "library <folder>: read the ROM, the OS and the effect files",
    "list: all effects (source ...), ROM first",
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
    "MIT); the effects and the OS are those of your EPS-16 PLUS.",
    "With help by Claude.",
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



def build():
    y_title = YEL_Y + 16
    y_demo = 110
    y_obj = y_demo + 150
    y = y_obj + 220
    plan = []
    for args in [("epsfx~", ABOUT, True), ("Arguments", ARGS, False), ("Inlets", INLETS, False),
                 ("Outlets", OUTLETS, False), ("Messages", MESSAGES, False)]:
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

    # ---- messages to try ----
    msgs = ["list", "rom 1", "rom 6", "step 1", "step -1", "var step 1", "params", "status",
            "bypass 1", "bypass 0", "idle 0", "idle 1"]
    # three rows of four, each row into its own [s] below it
    for r in range(3):
        snd = p.obj(CX + 400, y_demo + 46 * r + 22, f"s {BUS}")
        for c in range(4):
            m = p.msg(CX + c * 95, y_demo + 46 * r, msgs[4 * r + c])
            p.conn(m, 0, snd, 0)
    mx = p.add(f"#X floatatom {CX + 470} {y_demo} 4 0 127 2 mix - - 0;")
    mm = p.msg(CX + 470, y_demo + 30, f"mix {DOLLAR}1")
    ms = p.obj(CX + 470, y_demo + 56, f"s {BUS}")
    p.conn(mx, 0, mm, 0)
    p.conn(mm, 0, ms, 0)

    # ---- the object ----
    yo = y_obj
    p.comment(TX, yo, ["a test tone, or connect your send here:"])
    ph = p.obj(CX, yo + 26, "phasor~ 110")
    ex = p.obj(CX, yo + 52, "*~ 0.2")
    tg = p.add(f"#X obj {CX + 120} {yo + 26} tgl 19 0 empty empty tone 22 10 0 12 #fcfcfc #000000 #000000 0 1;")
    rb = p.obj(CX + 200, yo + 52, f"r {BUS}")
    p.conn(ph, 0, ex, 0)
    p.conn(tg, 0, ex, 1)
    fx = p.obj(CX, yo + 90, f"{OBJ} eps-lib")
    p.conn(ex, 0, fx, 0)
    p.conn(ex, 0, fx, 1)
    p.conn(rb, 0, fx, 0)
    dac = p.obj(CX, yo + 130, "dac~")
    p.conn(fx, 0, dac, 0)
    p.conn(fx, 1, dac, 1)
    pr = p.obj(CX + 200, yo + 130, f"print {SHORT}")
    p.conn(fx, 2, pr, 0)
    p.comment(TX + 260, yo + 90, ["<- eps-lib: the library beside this patch"])
    p.comment(TX, yo + 170, ["The test tone goes into both inputs of FX1. Outlet 2 tells",
                             "the effect and its parameters (see the Pd window)."])

    for args, yy in plan:
        section(p, yy, *args)
    p.heading(CX, y_credits, "Credits", 14)
    p.comment(TX, y_credits + 24, CREDITS)

    head = f"#N canvas 348 20 820 {bottom + M} 12;"
    open(OUT, "w").write("\n".join([head] + p.lines + p.conns) + "\n")
    print("wrote", os.path.normpath(OUT))


if __name__ == "__main__":
    build()
