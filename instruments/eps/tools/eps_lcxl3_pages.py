#!/usr/bin/env python3
"""The Launch Control XL 3 surface of eps (EPSP): the menus of TRACK MODE and EDIT, each three
encoder rows of eight (R1 CC 77-84, R2 85-92, R3 93-100, relative), and the 16 EDIT pads.
Peter's layout of 2026-12-21 (sheet "EPSP Edit-Belegung LCXL3", project doc lcxl3-surface.md).
Writes pd/engine/eps_lcxl3_pages.h; the surface (engine) and eps~ read it.

A cell: (name for the display, <= 12; target), the targets as in eps_pages.py:
  e:<param>  a parameter of eps_edit_params.py     c:<control> a control of eps_params.py
  r:<rec>    a sampler setting                      q:<k>       EDIT PITCH TABLE
  y:<k>      the effect's select / file             f:<k>       parameter k of the effect
  t:<k>      the mixer of a track (TRACK MODE: one encoder per track of the group)
  m:<macro>  a macro over the EPS parameters (MACROS below), built step by step
  -          not there yet                           None        empty
usage: python3 tools/eps_lcxl3_pages.py
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import eps_params as T                            # noqa: E402
import eps_edit_params as E                       # noqa: E402
from eps_pages import REC                         # noqa: E402

# The macros: name -> what it writes (all into the EPS parameters, the file stays the EPS's).
MACROS = {
    "env1type": "ENV1 form: morph 0-127 as poly800, GATE .. LONG PAD, then complex forms; below 0 EIGENE",
    "env1scale": "ENV1 time of the form",
    "env2type": "ENV2 form (follows ENV3 until turned)", "env2scale": "ENV2 time of the form",
    "env3type": "ENV3 form", "env3scale": "ENV3 time of the form",
    "envtype": "the form of the envelope shown (ENV menu)", "envscale": "its time",
    "envlevel": "all levels of the form 0-200 %", "envvel": "VEL LEVEL: soft levels = hard minus this",
    "envview": "R3 shows HARD / SOFT / BOTH levels",
    "envl0": "level 0 of the view", "envl1": "level 1", "envl2": "level 2", "envl3": "level 3", "envl4": "level 4",
    "mono": "LAYER MONO/POLY (glide mode)",
    "cut2res": "CUT 2, or RESONANCE in filter mode LP RES",
    "fmsrc": "FILTER MOD SOURCE (ENV2 = the filters' ENV2 amounts)", "fmamt": "its amount (F1 and F2)",
    "fkey": "KEY FILTER AMOUNT (F1 and F2 keyboard)",
    "keylevel": "KEY LEVEL: velocity on the amp (ENV3 soft vs hard levels)",
    "lfodest": "LFO MOD DEST: NONE, PITCH, FILTER, AMP, PAN, LOOP", "lfodepth": "LFO DEPTH (and the amount at the destination)",
    "envmoddest": "ENV1 MOD DEST: NONE, PITCH, FILTER, AMP, PAN, LOOP", "envmodamt": "its amount",
    "patchview": "PATCH: which patch's layers are shown (00 0* *0 **)", "inpatch": "the layer shown in that patch on/off",
    "insttype": "INST TYPE: STANDARD, TRANSWAVE", "engine": "ENGINE: EPS, ASR, CLASSIC, MIRAGE",
    "fxmode": "FX MODE: OFF, INST, BANK, ROM 1..",
}


def row(*cells):
    assert len(cells) == 8
    return list(cells)


N = None
# id, title, rows R1-R3 (8 cells each)
MENUS = [
    ("PS", "PERFORM", [
        row(("SMP START", "e:w_sst"), ("SMP END", "e:w_send"), ("ENV3 TYPE", "m:env3type"), ("ENV3 SCALE", "m:env3scale"),
            ("ENV2 TYPE", "m:env2type"), ("ENV2 SCALE", "m:env2scale"), ("MONO/POLY", "m:mono"), ("AMP LEVEL", "e:w_vol")),
        row(("FILT MODE", "e:w_fmode"), ("CUT 1", "e:w_cut1"), ("CUT 2 / REZO", "m:cut2res"), ("FILT MOD SRC", "m:fmsrc"),
            ("FILT MOD AMT", "m:fmamt"), ("KEY FILTER", "m:fkey"), ("KEY LEVEL", "m:keylevel"), ("LOOP TYPE", "e:w_loop")),
        row(("LOOP START", "e:w_lst"), ("LOOP END", "e:w_lend"), ("LOOP MOD TYPE", "e:w_wmtype"), ("LOOP MOD SRC", "e:w_wmsrc"),
            ("LOOP MOD AMT", "e:w_wmamt"), ("LFO DEST", "m:lfodest"), ("LFO SPEED", "e:w_lspeed"), ("LFO DEPTH", "m:lfodepth"))]),
    ("PT", "PERFORM TW", [
        row(("LOOP POS", "e:w_lpos"), ("LOOP MOD SRC", "e:w_wmsrc"), ("LOOP MOD AMT", "e:w_wmamt"), ("LOOP MOD RNG", "e:w_wmrng"),
            ("ENV3 TYPE", "m:env3type"), ("ENV3 SCALE", "m:env3scale"), ("KEY LEVEL", "m:keylevel"), ("AMP LEVEL", "e:w_vol")),
        row(("FILT MODE", "e:w_fmode"), ("CUT 1", "e:w_cut1"), ("CUT 2 / REZO", "m:cut2res"), ("FILT MOD SRC", "m:fmsrc"),
            ("FILT MOD AMT", "m:fmamt"), ("KEY FILTER", "m:fkey"), ("ENV2 TYPE", "m:env2type"), ("ENV2 SCALE", "m:env2scale")),
        row(("ENV1 TYPE", "m:env1type"), ("ENV1 SCALE", "m:env1scale"), ("ENV MOD DEST", "m:envmoddest"), ("ENV MOD AMT", "m:envmodamt"),
            ("LFO DEST", "m:lfodest"), ("LFO SPEED", "e:w_lspeed"), ("LFO WAVE", "e:w_lwave"), ("LFO DEPTH", "m:lfodepth"))]),
    ("INST", "INST", [
        row(("PATCH", "m:patchview"), ("IN PATCH", "m:inpatch"), ("MIDI OUT CH", "e:i_mout"), ("MIDI OUT PRG", "e:i_prog"),
            ("KEY UP", "e:l_keyup"), ("MIDI STATUS", "-"), ("SIZE", "-"), ("PRESSURE", "e:i_press")),
        row(("PATCH SELECT", "e:i_psel"), N, ("NAME", "-"), N, ("KEY LOW", "e:i_keylo"), ("KEY HIGH", "e:i_keyhi"),
            ("TRANSPOSE", "e:i_trans"), ("XCTRL CC", "c:xcc")),
        row(("INST TYPE", "m:insttype"), ("ENGINE", "m:engine"), N, N, N, N, N, N)]),
    ("WAVE", "WAVE", [
        row(("MODE", "e:w_loop"), ("SAMPLE START", "e:w_sst"), ("SAMPLE END", "e:w_send"), ("LOOP START", "e:w_lst"),
            ("LOOP END", "e:w_lend"), ("LOOP POS", "e:w_lpos"), ("WAVE MOD TYPE", "e:w_wmtype"), ("WAVE MOD AMT", "e:w_wmamt")),
        row(("WAVE MOD SRC", "e:w_wmsrc"), ("WAVE RANGE", "e:w_wmrng"), ("START FINE", "e:w_sstf"), ("END FINE", "e:w_sendf"),
            ("LSTART FINE", "e:w_lstf"), ("LEND FINE", "e:w_lendf"), ("LPOS FINE", "e:w_lposf"), ("AUTO LOOP", "c:alf")),
        row(N, N, N, N, N, N, N, N)]),
    ("PITCH", "PITCH", [
        row(("ROOT KEY", "e:w_root"), ("FINE TUNE", "e:w_fine"), ("LFO AMOUNT", "e:w_plfo"), ("ENV1 AMOUNT", "e:w_penv"),
            ("RANDOM FREQ", "e:w_rfreq"), ("RANDOM AMT", "e:w_rand"), ("BEND RANGE", "e:w_bend"), N),
        row(("PITCH MOD", "e:w_psrc"), ("PITCH MOD AMT", "e:w_pamt"), ("WS KEY LOW", "e:w_keylo"), ("WS KEY HIGH", "e:w_keyhi"),
            ("TABLE KEY", "q:src"), ("TABLE NOTE", "q:note"), ("TABLE FINE", "q:frac"), N),
        row(N, N, N, N, N, N, N, N)]),
    ("FILTER", "FILTER", [
        row(("MODE", "e:w_fmode"), ("F1 CUTOFF", "e:w_cut1"), ("F2 CUTOFF", "e:w_cut2"), ("F1 ENV2 AMT", "e:w_env1"),
            ("F2 ENV2 AMT", "e:w_env2"), ("F1 KBD AMT", "e:w_key1"), ("F2 KBD AMT", "e:w_key2"), ("F1 MOD", "e:w_fsrc1")),
        row(("F1 MOD AMT", "e:w_famt1"), ("F2 MOD", "e:w_fsrc2"), ("F2 MOD AMT", "e:w_famt2"), N, N, N, N, N),
        row(("RESONANCE", "e:w_res"), ("RES ENV2 AMT", "e:w_renv"), ("RES KBD AMT", "e:w_rkey"), ("RES MOD", "e:w_rsrc"),
            ("RES MOD AMT", "e:w_ramt"), ("DRIVE", "e:w_drive"), N, N)]),
    ("AMP", "AMP", [
        row(("WS VOLUME", "e:w_vol"), ("PAN", "e:w_pan"), ("VOLUME MOD", "e:w_asrc"), ("VOL MOD AMT", "e:w_aamt"),
            ("PAN MOD", "e:w_pnsrc"), ("PAN MOD AMT", "e:w_pnamt"), ("FADE IN A", "e:w_xfa"), ("FADE IN B", "e:w_xfb")),
        row(("FADE OUT C", "e:w_xfc"), ("FADE OUT D", "e:w_xfd"), ("XFADE ON", "e:w_xfcrv"), ("BOOST", "e:w_boost"),
            ("OUT BUS", "e:w_bus"), N, N, N),
        row(N, N, N, N, N, N, N, N)]),
    ("LFO", "LFO", [
        row(("LFO WAVE", "e:w_lwave"), ("LFO SPEED", "e:w_lspeed"), ("LFO DEPTH", "e:w_ldepth"), ("LFO DELAY", "e:w_ldelay"),
            ("LFO MODE", "e:w_lmode"), ("LFO MOD", "e:w_ldsrc"), ("LFO MOD AMT", "e:w_ldamt"), ("RATE MOD", "e:w_lrsrc")),
        row(("RATE MOD AMT", "e:w_lramt"), N, N, N, N, N, N, N),
        row(N, N, N, N, N, N, N, N)]),
    ("ENV", "ENV", [
        row(("TYPE", "m:envtype"), ("SCALE", "m:envscale"), ("LEVEL", "m:envlevel"), ("VEL LEVEL", "m:envvel"),
            ("VEL TIME", "e:e_t1vel"), ("KEY TIME", "e:e_kbs"), ("MODE", "e:e_mode"), ("VIEW", "m:envview")),
        row(("TIME 1", "e:e_t1"), ("TIME 2", "e:e_t2"), ("TIME 3", "e:e_t3"), ("TIME 4", "e:e_t4"),
            ("RELEASE", "e:e_t5"), ("2ND REL TIME", "e:e_t6"), ("2ND REL LVL", "e:e_l5"), ("SOFT CURVE", "e:e_type")),
        row(("L0", "m:envl0"), ("L1", "m:envl1"), ("L2", "m:envl2"), ("L3", "m:envl3"), ("L4", "m:envl4"),
            ("VEL SWITCH", "e:e_vsw"), N, N)]),
    ("LAYER", "LAYER", [
        row(("GLIDE MODE", "e:l_glmode"), ("GLIDE TIME", "e:l_gltime"), ("LEGATO", "e:l_legato"), ("VEL LOW", "e:l_vello"),
            ("VEL HIGH", "e:l_velhi"), ("PITCH TABLE", "e:l_ptable"), ("LAYER NAME", "-"), ("DELAY", "e:l_delay")),
        row(("DELAY VEL", "e:l_dlyvel"), ("RESTRIKE", "e:l_restrk"), ("STEREO LINK", "e:l_stlink"), N, N, N, N, N),
        row(N, N, N, N, N, N, N, N)]),
    ("FX", "FX", [
        row(("FX MODE", "m:fxmode"), ("ROM EFFECT", "y:sel"), ("EFFECT FILE", "y:file"), ("CATEGORY", "y:cat"), N, N, N, N),
        row(N, N, N, N, N, N, N, N),
        row(N, N, N, N, N, N, N, N)]),
    ("FXEDIT", "FX EDIT", [row(*[("FX %d" % (k + 1), "f:%d" % k) for k in range(r * 8, r * 8 + 8)]) for r in range(3)]),
    # the effect tracks FX 1 / FX 2 (EDIT, Track > after track 16): pad 11 opens this, pad 12 FX EDIT.
    # TYPE: EPS or an effect of the native host (D50 REV, SVERB, VRS HALL, VRS ECHO), whose controls
    # fill rows 2 and 3 (its pages; the host names them, tp<page><slot>)
    ("FXTRK", "FX TRACK", [
        row(("ROM EFFECT", "y:tsel"), ("EFFECT FILE", "y:tfile"), ("CATEGORY", "y:cat"), ("RETURN", "y:tret"),
            ("BYPASS", "y:tbyp"), ("TYPE", "y:ttype"), ("PRESET", "y:tpre"), N),
        row(*[("FX CTL", "y:tp0%d" % e) for e in range(8)]),
        row(*[("FX CTL", "y:tp1%d" % e) for e in range(8)])]),
    ("SAMPLE", "SAMPLE", [
        row(("RATE", "r:rate"), ("THRESHOLD", "r:thresh"), ("PRE TRIG", "r:pre"), ("INPUT", "r:input"),
            ("CHOP SENS", "r:chopsens"), ("CHOP LIMIT", "r:choplimit"), ("MONITOR", "r:monitor"), ("IN FILTER", "r:filter")),
        row(N, N, N, N, N, N, N, N),
        row(N, N, N, N, N, N, N, N)]),
    ("SAMPLEOPT", "SAMPLE OPT", [
        row(("DEST", "r:dest"), N, N, N, N, N, N, N),
        row(("AS SOURCE", "-"), ("AS CHANNEL", "-"), ("AS INPUT", "-"), ("AS LOW", "-"), ("AS HIGH", "-"),
            ("AS COUNT", "-"), ("AS VEL STEPS", "-"), ("AS HOLD", "-")),
        row(("AS REL", "-"), ("AS ROOT", "-"), ("AS LOOP", "-"), ("AS SIZE", "-"), ("AS RATE", "-"), N, N, N)]),
    ("MOD", "MOD", [
        row(("CV IN", "-"), ("TRACK", "-"), ("TARGET", "-"), ("AMOUNT", "-"), ("RANGE", "-"), N, N, N),
        row(N, N, N, N, N, N, N, N),
        row(N, N, N, N, N, N, N, N)]),
]

# TRACK MODE: the mixer pages; each row one setting, its eight encoders the tracks of the group.
MIXER = [
    ("S1", ["t:send1", "t:send2", "t:send3"]),
    ("S2", ["t:drive", "t:ins1", "t:ins2"]),  # OVERDRIVE (LXR-02 distortion), INSERT 1, INSERT 2 (eps_insert.h): as they sound
    ("S3", ["t:pan", "t:ch", "t:mout"]),
    ("S4", ["t:out", "t:fx", None]),
]
MIXER_NAMES = {"S1": ["SEND 1", "SEND 2", "SEND 3"], "S2": ["OVERDRIVE", "INSERT 1", "INSERT 2"],
               "S3": ["PAN", "MIDI IN", "MIDI OUT"], "S4": ["OUTPUT", "FX", ""]}

# EDIT pads 1-16 (top row 1-8): the menu each opens (Peter 2026-12-21, PERFORM first 2026-12-22).
PADS = ["PERFORM", "INST", "LAYER", "WAVE", "PITCH", "FILTER", "AMP", "LFO", "ENV", "ENV", "ENV", "FX",
        "FXEDIT", "MOD", "", ""]   # PERFORM on pad 1 (Peter 2026-12-22), the others one pad on

TRACK_KEYS = ("sel", "ch", "pan", "out", "fx", "cmd", "vol", "mout", "send1", "send2", "send3", "drive", "ins1", "ins2")


def check():
    ids = [m[0] for m in MENUS]
    assert len(set(ids)) == len(ids)
    for mid, title, rows in MENUS:
        assert len(rows) == 3 and len(title) <= 10, mid
        for r in rows:
            assert len(r) == 8, mid
            for c in r:
                if c is None:
                    continue
                nm, tg = c
                assert len(nm) <= 13, c
                k, _, n = tg.partition(":")
                assert tg == "-" or (k == "e" and n in E.P) or (k == "c" and n in T.CONTROLS) or \
                    (k == "r" and n in REC) or (k == "q" and n in ("src", "note", "frac")) or \
                    (k == "y" and (n in ("sel", "file", "cat", "tsel", "tfile", "tret", "tbyp", "ttype", "tpre")
                                or (len(n) == 4 and n[:2] == "tp" and n[2:].isdigit()))) or (k == "f" and n.isdigit()) or \
                    (k == "m" and n in MACROS), (mid, c)
    for _, cells in MIXER:
        for tg in cells:
            assert tg in (None, "-") or (tg.startswith("t:") and tg[2:] in TRACK_KEYS), tg
    for p in PADS:
        assert p in ("", "PERFORM", "ENV") or p in ids, p


def cell(c):
    if c is None:
        return '{"", 0, ""}'
    nm, tg = c
    k, _, n = tg.partition(":")
    return f'{{"{nm}", \'{k}\', "{n}"}}'


def write_header(path):
    check()
    L = ["// Generated by tools/eps_lcxl3_pages.py -- do not edit.",
         "// The Launch Control XL 3 surface of eps: menus of three encoder rows of eight (R1-R3),",
         "// cells (display name, target kind, target); kinds as in eps_pages.h, plus m a macro",
         "// (kLcxMacros), '-' not there yet, 0 empty. The mixer pages of TRACK MODE and the EDIT pads.",
         "#pragma once",
         "namespace eps {",
         "struct LcxCell { const char *name; char kind; const char *target; };",
         "struct LcxMenu { const char *id, *title; LcxCell cell[3][8]; };",
         "static const LcxMenu kLcxMenus[] = {"]
    for mid, title, rows in MENUS:
        rs = ", ".join("{" + ", ".join(cell(c) for c in r) + "}" for r in rows)
        L.append(f'    {{"{mid}", "{title}", {{{rs}}}}},')
    L.append("};")
    L.append(f"constexpr int kLcxMenuCount = {len(MENUS)};")
    L.append("struct LcxMixer { const char *id; LcxCell row[3]; };")
    L.append("static const LcxMixer kLcxMixer[] = {")
    for mid, cells in MIXER:
        cs = []
        for i, tg in enumerate(cells):
            nm = MIXER_NAMES[mid][i]
            cs.append(cell((nm, tg)) if tg else cell(None))
        L.append(f'    {{"{mid}", {{{", ".join(cs)}}}}},')
    L.append("};")
    L.append(f"constexpr int kLcxMixerCount = {len(MIXER)};")
    L.append("static const char *const kLcxPads[16] = {" + ", ".join(f'"{p}"' for p in PADS) + "};")
    L.append("struct LcxMacro { const char *name, *what; };")
    L.append("static const LcxMacro kLcxMacros[] = {")
    for n, w in MACROS.items():
        L.append(f'    {{"{n}", "{w}"}},')
    L.append("};")
    L.append(f"constexpr int kLcxMacroCount = {len(MACROS)};")
    L.append("} // namespace eps")
    open(path, "w").write("\n".join(L) + "\n")


if __name__ == "__main__":
    out = os.path.join(ROOT, "pd", "engine", "eps_lcxl3_pages.h")
    write_header(out)
    print("wrote", out, f"({len(MENUS)} menus, {len(MACROS)} macros)")
