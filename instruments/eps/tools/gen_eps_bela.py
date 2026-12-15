#!/usr/bin/env python3
"""Generates bela/eps/_main.pd: eps~ as a Pd project on Bela (made for the Bela Gem), no GUI.

usage: python3 tools/gen_eps_bela.py [outfile]

- [eps~] on the bus eps / eps-out, channel 1, the library in the folder eps beside the patch,
  audio on outputs 1 / 2, the AUX outlets (track OUTPUT DAC 3-4 ...) on dac~ 3 4 .. 9 10,
  the sampling input from adc~ 1
- MIDI from Bela (hw:1,0,0 the Launchkey on the USB host port, hw:2,0,0 a second device on its hub,
  e.g. the Cirklon, and hw:0,0,0 the computer over
  USB, bela_setMidi; Bela gives Pd parsed MIDI): notes, CC, bend, program change and pressure are put
  back together as bytes for eps~'s raw MIDI inlet, the pads (channel 10) too: eps~ drives the
  Launchkey itself (lk 1, padchannel 10), its display with [lkdisplay] (custom firmware)
- outlet 3 floats -> [midiout]: the Launchkey's LEDs and encoder values, SysEx
- OLED via O2O (/display-strings-and-numbers to 127.0.0.1:7562): eps~'s display line
- OSC on UDP 7564: /eps/<message> <args> goes to eps~ as <message> <args>
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(1, os.path.join(HERE, "..", "..", "..", "common", "tools"))   # shared: ctlayer, patchwriter
import patchwriter as G      # noqa: E402

PAD_CH = 10
OSC_PORT = 7564
LIB = "/root/eps-lib"
GFX_GAP = 3                   # ms between the display's SysEx pieces (Bela drops faster ones)               # the library on the Bela (USB stick / SD card)


def midi_sub():
    p = G.P("midi", 900, 420)
    p.note("MIDI from Bela -> raw bytes for eps~ (inlet 3). Bela passes MIDI to Pd parsed, so it is "
           f"put back together here. Channels of a second port (17-32) fold to 1-16. The pads (channel "
           f"{PAD_CH}) go in too: eps~ takes them on its pad channel.", 10, 10)
    s = []
    # notes: note, velocity, channel
    ni = p.add("notein", 10, 60)
    pk = p.add("pack f f f", 10, 90); p.con(ni, 0, pk, 0); p.con(ni, 1, pk, 1); p.con(ni, 2, pk, 2)
    ex = p.add("expr 144 + ($f3 - 1) % 16; $f1; $f2", 10, 120)
    p.con(pk, 0, ex, 0)
    pb = p.add("pack f f f", 10, 150)
    p.con(ex, 0, pb, 0); p.con(ex, 1, pb, 1); p.con(ex, 2, pb, 2)
    s.append((pb, 0))
    # controllers: value, number, channel
    ci = p.add("ctlin", 330, 60)
    cp = p.add("pack f f f", 330, 90); p.con(ci, 0, cp, 0); p.con(ci, 1, cp, 1); p.con(ci, 2, cp, 2)
    ce = p.add("expr 176 + ($f3 - 1) % 16; $f2; $f1", 330, 120); p.con(cp, 0, ce, 0)
    cb = p.add("pack f f f", 330, 150)
    p.con(ce, 0, cb, 0); p.con(ce, 1, cb, 1); p.con(ce, 2, cb, 2)
    s.append((cb, 0))
    # bend: 0..16383, channel
    bi = p.add("bendin", 560, 60)
    bp = p.add("pack f f", 560, 90); p.con(bi, 0, bp, 0); p.con(bi, 1, bp, 1)
    be = p.add("expr 224 + ($f2 - 1) % 16; $f1 % 128; int($f1 / 128)", 560, 120); p.con(bp, 0, be, 0)
    bb = p.add("pack f f f", 560, 150)
    p.con(be, 0, bb, 0); p.con(be, 1, bb, 1); p.con(be, 2, bb, 2)
    s.append((bb, 0))
    # program change 1..128, channel
    gi = p.add("pgmin", 10, 240)
    gp = p.add("pack f f", 10, 270); p.con(gi, 0, gp, 0); p.con(gi, 1, gp, 1)
    ge = p.add("expr 192 + ($f2 - 1) % 16; $f1 - 1", 10, 300); p.con(gp, 0, ge, 0)
    gb = p.add("pack f f", 10, 330); p.con(ge, 0, gb, 0); p.con(ge, 1, gb, 1)
    s.append((gb, 0))
    # channel pressure
    ti = p.add("touchin", 330, 240)
    tp = p.add("pack f f", 330, 270); p.con(ti, 0, tp, 0); p.con(ti, 1, tp, 1)
    te = p.add("expr 208 + ($f2 - 1) % 16; $f1", 330, 300); p.con(tp, 0, te, 0)
    tb = p.add("pack f f", 330, 330); p.con(te, 0, tb, 0); p.con(te, 1, tb, 1)
    s.append((tb, 0))
    for o, k in s:                                  # each into the bus, right under it
        p.con(o, k, p.add("s eps-raw", p.o[o][1], p.o[o][2] + 30), 0)
    return p


def oled_sub():
    """clean Pd code: the line, the 50 ms tick and the sending, over $0-oline / $0-oshow / $0-ogate"""
    p = G.P("oled", 700, 520)
    p.note("OLED via O2O (127.0.0.1:7562), one line: eps~'s display title and value - a turned "
           "control, the instrument that plays, Loading, Saved. At most every 50 ms.", 10, 10)
    # the line: title and value -> one symbol "title value"
    p.note("the line", 10, 50)
    ro = p.add("r eps-out", 10, 80)
    rd = p.add("route display", 10, 110); p.con(ro, 0, rd, 0)
    tba = p.add("t b a", 10, 140, width=20); p.con(rd, 0, tba, 0)   # outlets 10 128
    li = p.add("list", 128, 170); p.con(tba, 1, li, 0)     # title arrives as the selector
    one = p.msg("1", 10, 170); p.con(tba, 0, one, 0)
    p.con(one, 0, p.add("s $0-ogate", 10, 200), 0)       # something to show
    tl = p.add("t l l", 128, 200, width=20); p.con(li, 0, tl, 0)    # outlets 128 246
    sv = p.add("list split 1", 246, 230); p.con(tl, 1, sv, 0)
    fv = p.add("list fromsymbol", 246, 260); p.con(sv, 1, fv, 0)
    pv = p.add("list prepend 32", 246, 290); p.con(fv, 0, pv, 0)
    st = p.add("list split 1", 128, 230); p.con(tl, 0, st, 0)
    ft = p.add("list fromsymbol", 128, 260); p.con(st, 0, ft, 0)
    ap = p.add("list append", 128, 320); p.con(ft, 0, ap, 0); p.con(pv, 0, ap, 1)
    sy = p.add("list tosymbol", 128, 350); p.con(ap, 0, sy, 0)
    p.con(sy, 0, p.add("s $0-oline", 128, 380), 0)
    # the tick: every 50 ms, when there is something to show
    xt = 400
    p.note("every 50 ms", xt, 50)
    lb = p.add("loadbang", xt, 80)
    mt = p.add("metro 50", xt, 110); p.con(lb, 0, mt, 0)
    rg = p.add("r $0-ogate", xt + 70, 110)
    gate = p.add("spigot", xt, 140); p.con(mt, 0, gate, 0); p.con(rg, 0, gate, 1)
    tb = p.add("t b b", xt, 170, width=16); p.con(gate, 0, tb, 0)   # outlets xt xt+94
    zero = p.msg("0", xt + 94, 200); p.con(tb, 1, zero, 0)
    p.con(zero, 0, p.add("s $0-ogate", xt + 94, 230), 0)
    p.con(tb, 0, p.add("s $0-oshow", xt, 230), 0)
    lb2 = p.add("loadbang", xt + 200, 80)                   # at the start: EPS
    init = p.msg("symbol EPS", xt + 200, 110); p.con(lb2, 0, init, 0)
    p.con(init, 0, p.add("s $0-oline", xt + 200, 170), 0)
    one2 = p.msg("1", xt + 280, 140); p.con(init, 0, one2, 0)
    p.con(one2, 0, p.add("s $0-ogate", xt + 280, 170), 0)
    # send it
    p.note("to O2O", xt, 290)
    rl = p.add("r $0-oline", xt + 70, 320)
    rs = p.add("r $0-oshow", xt, 320)
    line = p.add("symbol", xt, 350); p.con(rs, 0, line, 0); p.con(rl, 0, line, 1)
    ls = p.add("list", xt, 380); p.con(line, 0, ls, 0)
    of = p.add("oscformat display-strings-and-numbers", xt, 410); p.con(ls, 0, of, 0)
    ps = p.add("list prepend send", xt, 440); p.con(of, 0, ps, 0)
    lt = p.add("list trim", xt, 470); p.con(ps, 0, lt, 0)
    lb3 = p.add("loadbang", 560, 440)
    cm = p.msg("connect 127.0.0.1 7562", 560, 470); p.con(lb3, 0, cm, 0)
    ns = p.add("netsend -u -b", 350, 500); p.con(lt, 0, ns, 0); p.con(cm, 0, ns, 0)
    return p


def remote_sub():
    p = G.P("remote", 600, 260)
    p.note(f"OSC on UDP {OSC_PORT}: /eps/<message> <args> -> eps~ (e.g. /eps/preset 3, "
           "/eps/inst 2, /eps/n cut 64, /eps/lk sync).", 10, 10)
    nr = p.add(f"netreceive -u -b {OSC_PORT}", 10, 60)
    op = p.add("oscparse", 10, 90); p.con(nr, 0, op, 0)
    lt = p.add("list trim", 10, 120); p.con(op, 0, lt, 0)
    rt = p.add("route eps", 10, 150); p.con(lt, 0, rt, 0)
    l2 = p.add("list trim", 10, 180); p.con(rt, 0, l2, 0)
    st = p.add("s eps", 10, 210); p.con(l2, 0, st, 0)
    return p


def build():
    """clean Pd code (skill pd-clean-code): eps~ is a wide box, so each source sits right above its
    inlet and each sink right below its outlet; messages go over the buses eps (into eps~) and
    eps-out (out of it). Signals stay cables (an [s~]/[r~] pair could add a block of delay)."""
    top = G.P(None, 1000, 900)
    top.note("EPS on Bela: eps~ (Ensoniq EPS-16 PLUS sampler with effects) - MIDI in, the Launchkey "
             f"surface (eps~ drives it: pads on channel {PAD_CH}, encoders, display), OLED, OSC "
             f"remote (UDP {OSC_PORT}). eps~ and lkdisplay come from the folder bela-workstation "
             "(branch pd, git pull) in pd-externals; the library (instruments, images, banks, effects, "
             f"the ROM and OS files) in {LIB}, set below. Generated by tools/gen_eps_bela.py, "
             "do not edit by hand.", 10, 10)
    top.add("declare -path ../pd-externals/bela-workstation", 700, 60)

    # ---- setup (top): the library, eps~'s settings, Bela's MIDI ports
    top.note("setup", 10, 70)
    lb = top.add("loadbang", 10, 100)
    tb = top.add("t b b", 10, 130); top.con(lb, 0, tb, 0)
    # THE LIBRARY: its folder on the Bela (a USB stick or SD card), edit this line
    lh = top.msg(f"library {LIB}", 10, 220); top.con(tb, 0, lh, 0)
    top.con(lh, 0, top.add("s eps", 10, 250), 0)
    top.note("<- the library's folder on the Bela: change the path here (in the IDE: _main.pd, "
             "the line with library)", 180, 220)
    # thru 0: the MIDI coming in is not sent out again (it went to the Launchkey: the Cirklon's notes)
    st = top.msg(f"channel 1, padchannel {PAD_CH}, lkgfxgap {GFX_GAP}, thru 0, lk 1, midiin hw:2", 38, 160)
    top.con(tb, 1, st, 0)                           # first (right outlet), then the library
    top.con(st, 0, top.add("s eps", 38, 190), 0)
    # Bela opens only hw:1,0,0 (the first device on its USB host port) by itself: the computer over
    # USB (the Bela as a MIDI device, f_midi, hw:0) and a second device on the host port's hub (the
    # Cirklon, hw:2) are opened here. Their channels (17-32, 33-48) fold to 1-16 in [pd midi].
    # verbose 0: Bela prints no MIDI message (it printed every one in and every byte out, from the
    # audio thread; the console was full and eps~'s own messages could not be read)
    # hw:2 (the Cirklon on the hub) is read by eps~ itself (midiin above): Bela's MIDI input came
    # late under load, in bursts up to half a second
    lb2 = top.add("loadbang", 450, 190)
    um = top.msg("; bela_setMidi verbose 0; bela_setMidi hw 0 0 0", 450, 220)
    top.con(lb2, 0, um, 0)
    top.note("<- MIDI from the computer (USB, hw:0) and a second device on the hub (hw:2, e.g. the "
             "Cirklon): Bela itself opens only hw:1,0,0, the Launchkey must be that one (pads, display). "
             "amidi -l on the Bela lists the devices", 450, 250)

    # ---- eps~ and what goes into it: each source above its inlet
    W = 140                                         # eps~ as a wide box: 28 inlets, 15 outlets
    jy = 640
    top.note("eps~: messages (bus eps), raw MIDI, the sampling input, the plugin tracks 9-16 "
             "(epsp-slot: made when loaded, audio back), the 8 CV inputs (MOD matrix)", 10, 330)
    j = top.add("eps~", 10, jy, width=W)
    ip = lambda k: top.port(j, k, 28)
    op = lambda k: top.port(j, k, 15)
    # one row of narrow boxes (", f 3" / 5: wrapped, no wider than the 31 px between two inlets),
    # each right above its inlet: every line runs straight down through no box
    ry = jy - 110
    top.con(top.add("r eps", ip(0), ry, width=8), 0, j, 0)
    top.con(top.add("r eps-raw", ip(2), ry, width=3), 0, j, 2)
    top.con(top.add("adc~ 1", ip(3), ry, width=3), 0, j, 3)
    for i in range(8):                              # the plugin tracks, on the bus eps themselves
        sl = top.add(f"epsp-slot {9 + i} eps", ip(4 + 2 * i), ry, width=5)
        top.con(sl, 0, j, 4 + 2 * i); top.con(sl, 1, j, 5 + 2 * i)
    # the MOD matrix's CV inputs: the 8 analog inputs into eps~ inlets 21-28 (0..1). In Pd on Bela
    # the analog channels follow the audio channels: the Gem Multi has 10, so adc~ 11-18
    adcs = "adc~ " + " ".join(str(CV_ADC + c) for c in range(8))
    cva = top.add(adcs, ip(20), jy - 30, width=round((ip(27) - ip(20) + 2) / 6))
    for c in range(8):
        top.con(cva, c, j, 20 + c)

    # ---- out of eps~: each sink below its outlet
    top.note("out: audio 1 2, the AUX outlets (track OUTPUT DAC 3-4 ...: on Bela the channels after "
             "the two audio outputs), messages (bus eps-out), the FX track's effects SEND 1 / SEND 2 "
             "(epsp-fx, on the tracks' sends; their output into dac~ 1 2 too)", 10, jy + 60)
    d = top.add("dac~ 1 2", op(0), jy + 100); top.con(j, 0, d, 0); top.con(j, 1, d, 1)
    top.con(j, 2, top.add("s eps-out", op(2), jy + 130), 0)
    for k in range(4):
        a_ = top.add(f"dac~ {2 * k + 3} {2 * k + 4}", op(3 + 2 * k), jy + 100)
        top.con(j, 3 + 2 * k, a_, 0); top.con(j, 4 + 2 * k, a_, 1)
    for q in (2, 3):
        o = 11 + 2 * (q - 2)
        x = op(o) - 26
        fy = jy + 160 + 90 * (q - 2)               # each a step lower: its receive below the
        fq = top.add(f"epsp-fx {q}", x, fy)        # lines into the one before
        top.con(top.add("r eps-out", x - 60, fy - 30), 0, fq, 0)
        top.con(j, o, fq, 1); top.con(j, o + 1, fq, 2)
        fd = top.add("dac~ 1 2", x, fy + 30); top.con(fq, 0, fd, 0); top.con(fq, 1, fd, 1)
        top.con(fq, 2, top.add("s eps", x + 60, fy + 30), 0)

    # ---- MIDI out, the CV inputs for the plugins, the subpatches
    yb = jy + 350
    top.note("midiout, the first MIDI port (the Launchkey): LEDs, encoder values, display", 10, yb)
    ro = top.add("r eps-out", 10, yb + 30)
    rf = top.add("route float", 10, yb + 60); top.con(ro, 0, rf, 0)
    lk = top.add("lkdisplay", 90, yb + 90); top.con(rf, 1, lk, 0)
    mo = top.add("midiout", 10, yb + 120); top.con(rf, 0, mo, 0); top.con(lk, 0, mo, 0)
    top.note("the CV inputs for the plugins (epsp-slot: r~ epsp-cvs1..8)", 400, yb)
    cvb = top.add(adcs, 400, yb + 30, width=90)
    for c in range(8):                              # under its outlet, two rows
        top.con(cvb, c, top.add(f"s~ epsp-cvs{c + 1}", top.port(cvb, c, 8), yb + 60 + 30 * (c % 2)), 0)
    top.note("subpatches: MIDI from Bela as raw bytes (eps-raw), the OLED, OSC remote", 10, yb + 180)
    top.sub(midi_sub(), 10, yb + 210)
    top.sub(oled_sub(), 110, yb + 210)
    top.sub(remote_sub(), 210, yb + 210)
    return "\n".join(top.lines(top=True)) + "\n"


CV_ADC = 11   # the first analog input in Pd: after the Gem Multi's 10 audio channels


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "bela", "eps", "_main.pd")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, "w").write(build())
    print("wrote", out)
