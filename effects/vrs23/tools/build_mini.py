#!/usr/bin/env python3
"""The minimal VRS 23 (first made for the beladrumrack, November 2026): writes into effects/vrs23

  vm-wr.pd, vm-tap.pd, vm-sat.pd   the bucket brigade building blocks of vrsm-delay~ / vrsm-rev~
  vrsm-echo~.pd, vrsm-hall~.pd     the two modes as effects of the FX track (epsp-fx 2 / 3)

vrsm-delay~.pd and vrsm-rev~.pd are the beladrumrack's files as they were (not written here).
Keeps the logic of the original: the bucket brigade counts clock ticks (a tap is n * 768 ticks
behind the input, a clock change pitches what is already in the line), echo = one long chain with
one tap, reverb = two lines on two clocks (19 / 30.75 kHz), cross-coupled, saturation and a lowpass
in the loop. Left out: compander, 6th order filters, emphasis, clock artefacts, LFO.

python3 tools/build_mini.py
"""
import os

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
BS = chr(92)


class P:
    def __init__(self, name, w, h):
        self.name, self.w, self.h = name, w, h
        self.o, self.c = [], []

    def add(self, text, x, y):
        self.o.append(("obj", x, y, text))
        return len(self.o) - 1

    def msg(self, text, x, y):
        self.o.append(("msg", x, y, text))
        return len(self.o) - 1

    def note(self, text, x, y):
        self.o.append(("text", x, y, text))
        return len(self.o) - 1

    def con(self, a, ao, b, bi):
        self.c.append((a, ao, b, bi))

    def write(self):
        def esc(t):
            return t.replace("$", BS + "$").replace(",", " " + BS + ",").replace(";", " " + BS + ";")
        L = [f"#N canvas 0 50 {self.w} {self.h} 10;"]
        for kind, x, y, t in self.o:
            L.append(f"#X {kind} {x} {y} {esc(t)};")
        L += [f"#X connect {a} {ao} {b} {bi};" for a, ao, b, bi in self.c]
        path = os.path.join(OUT, self.name + ".pd")
        with open(path, "w") as f:
            f.write("\n".join(L) + "\n")
        print("wrote", path)


def hdr(p, lines):
    for k, t in enumerate(lines):
        p.note(t, 10, 6 + 14 * k)


def vm_wr():
    p = P("vm-wr", 420, 200)
    hdr(p, ["vm-wr <name>: write side of one BBD line.", "inlet 0: audio  inlet 1: clock in Hz (stored next to the audio)"])
    a = p.add("inlet~", 10, 50); f = p.add("inlet~", 200, 50)
    wa = p.add("delwrite~ $1-a 1500", 10, 90); wf = p.add("delwrite~ $1-f 1500", 200, 120)
    p.con(a, 0, wa, 0); p.con(f, 0, wf, 0)
    return p


def vm_tap():
    p = P("vm-tap", 760, 420)
    hdr(p, ["vm-tap <name> <ticks>: one tap of a BBD line that is <ticks> clock periods behind the input (768 per chip).",
            "The delay d follows the clock like a real bucket brigade:  d' = 1 - f(now) / f(when the sample went in).",
            "A slow pull towards ticks/f (0.5 s) keeps it from drifting. Only native objects."])
    f = p.add("inlet~", 10, 60)
    rd = p.add("receive~ $0-d", 250, 60)
    fd = p.add("delread4~ $1-f", 250, 90); mxd = p.add("max~ 1", 250, 115)
    mxf = p.add("max~ 1", 10, 90)
    ra = p.add("/~", 10, 140); m1 = p.add("-~ 1", 10, 165); t1 = p.add("*~ 0", 10, 190)
    p.con(f, 0, mxf, 0); p.con(rd, 0, fd, 0); p.con(fd, 0, mxd, 0); p.con(mxf, 0, ra, 0); p.con(mxd, 0, ra, 1)
    p.con(ra, 0, m1, 0); p.con(m1, 0, t1, 0)
    p.note("(f/fd - 1) * -1000/sr  = change of d per sample (ms)", 80, 190)
    ft = p.add("f $2", 450, 140); mk = p.add("* 1000", 450, 165); sg = p.add("sig~", 450, 190)
    tg = p.add("/~", 450, 215); et = p.add("*~ 0", 450, 240)
    p.con(ft, 0, mk, 0); p.con(mk, 0, sg, 0); p.con(sg, 0, tg, 0); p.con(mxf, 0, tg, 1); p.con(tg, 0, et, 0)
    p.note("target ticks*1000/f (ms) * eps", 530, 240)
    sm = p.add("+~", 10, 270); rp = p.add("rpole~ 1", 10, 295); cl = p.add("clip~ 0 1400", 10, 320)
    p.con(t1, 0, sm, 0); p.con(et, 0, sm, 1); p.con(sm, 0, rp, 0); p.con(rp, 0, cl, 0)
    sd = p.add("send~ $0-d", 250, 350); da = p.add("delread4~ $1-a", 10, 350); o = p.add("outlet~", 10, 385)
    p.con(cl, 0, sd, 0); p.con(cl, 0, da, 0); p.con(da, 0, o, 0)
    lb = p.add("loadbang", 450, 60); sr = p.add("samplerate~", 450, 85); tf = p.add("t f f f", 450, 110)
    p.con(lb, 0, ft, 0); p.con(lb, 0, sr, 0); p.con(sr, 0, tf, 0)
    k1 = p.add("expr -1000/$f1", 600, 270); k2 = p.add("expr 1/(0.5*$f1)", 600, 295); k3 = p.add("expr 1-1/(0.5*$f1)", 600, 320)
    p.con(tf, 2, k1, 0); p.con(tf, 1, k2, 0); p.con(tf, 0, k3, 0)
    p.con(k1, 0, t1, 1); p.con(k2, 0, et, 1); p.con(k3, 0, rp, 1)
    p.note("constants from the sample rate", 600, 245)
    return p


def vm_sat():
    p = P("vm-sat", 520, 300)
    hdr(p, ["vm-sat: cheap BBD saturation (soft cubic clip) with a small offset for even harmonics.",
            "Same idea as tanh with bias in vrs23~ but only native objects."])
    i = p.add("inlet~", 10, 50); b = p.add("+~ 0.1", 10, 75); c = p.add("clip~ -1.2 1.2", 10, 100)
    z2 = p.add("*~", 10, 130); z3 = p.add("*~", 10, 155); k = p.add("*~ 0.2315", 10, 180)
    d = p.add("-~", 10, 210); dc = p.add("-~ 0.0998", 10, 235); o = p.add("outlet~", 10, 265)
    p.con(i, 0, b, 0); p.con(b, 0, c, 0); p.con(c, 0, z2, 0); p.con(c, 0, z2, 1); p.con(z2, 0, z3, 0); p.con(c, 0, z3, 1)
    p.con(z3, 0, k, 0); p.con(c, 0, d, 0); p.con(k, 0, d, 1); p.con(d, 0, dc, 0); p.con(dc, 0, o, 0)
    p.note("x - 0.2315 x^3 (flat at +-1.2)  then remove the offset", 120, 180)
    return p


def bus_effect(name, inner, title):
    """vrsm-echo~ / vrsm-hall~: an effect for a bus of the FX track (epsp-fx 2 / 3). Inlets: L, R,
    messages (ctl <0-3> <0-127> to the effect, dry <0-127>). The effect gets (L + R) / 2, the dry
    signal is added: out = effect + dry * in. Outlet 3: reports (none; for the host's wiring)."""
    p = P(name, 640, 380)
    hdr(p, [f"{name}: {title} of the minimal VRS 23 ({inner}) as an effect on a bus of the FX track (epsp-fx).",
            "inlets: L R  messages: ctl <0-3> <0-127> (the effect), dry <0-127> (default 127)",
            "outlets: L R = effect + dry * input, 3: nothing (reports). Generated by tools/build_mini.py."])
    il = p.add("inlet~", 10, 60); ir = p.add("inlet~", 120, 60); im = p.add("inlet", 300, 60)
    sm = p.add("+~", 10, 100); hv = p.add("*~ 0.5", 10, 125)
    p.con(il, 0, sm, 0); p.con(ir, 0, sm, 1); p.con(sm, 0, hv, 0)
    rd = p.add("route dry defaults dump", 300, 90)   # defaults / dump of epsp-fx: nothing to do
    fx = p.add(inner, 10, 170)
    p.con(hv, 0, fx, 0); p.con(im, 0, rd, 0); p.con(rd, 3, fx, 1)
    lb = p.add("loadbang", 450, 60); d0 = p.msg("127", 450, 85)
    dv = p.add("/ 127", 400, 120); dm = p.msg("$1 30", 400, 145); dl = p.add("line~", 400, 170)
    p.con(lb, 0, d0, 0); p.con(d0, 0, dv, 0); p.con(rd, 0, dv, 0); p.con(dv, 0, dm, 0); p.con(dm, 0, dl, 0)
    gl = p.add("*~", 120, 210); gr = p.add("*~", 250, 210)
    p.con(il, 0, gl, 0); p.con(dl, 0, gl, 1); p.con(ir, 0, gr, 0); p.con(dl, 0, gr, 1)
    ol = p.add("outlet~", 10, 300); orr = p.add("outlet~", 120, 300); om = p.add("outlet", 300, 300)
    p.con(fx, 0, ol, 0); p.con(gl, 0, ol, 0); p.con(fx, 1, orr, 0); p.con(gr, 0, orr, 0)
    p.note("dry in: the whole track goes into the bus, the effect adds to it", 300, 210)
    return p


if __name__ == "__main__":
    for p in (vm_wr(), vm_tap(), vm_sat(), bus_effect("vrsm-echo~", "vrsm-delay~", "echo mode"),
              bus_effect("vrsm-hall~", "vrsm-rev~", "reverb mode")):
        p.write()
