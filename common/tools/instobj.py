#!/usr/bin/env python3
"""The instrument object <x>.i~: an external with its editor, controller layer, Launchkey pads
and display, MIDI in and out, in one Pd file. The same module for every instrument; the
instrument's own generator (tools/gen_<x>_inst.py) only calls write() with its names.

    [<x>.i~ <channel> <pads channel>]
    |        |        \\
    [dac~     ]        (messages: info ..., display ...)

  argument 1   MIDI channel of the external and the controller layer (0 or none = 1)
  argument 2   channel of the Launchkey pads (0 or none = 10, the Drums Channel)
  inlet        notes and messages, the same as inlet 1 of the external
  outlet 1, 2  left, right
  outlet 3     the messages of the external's last outlet (info, name, display ...), without
               MIDI bytes (floats), which go to [midiout] inside

The window of the object is the editor (its top canvas; its title becomes <x>.i~). The wiring
lies below it, aligned with it, grouped, every wire running downwards (checked here). The parts
talk over a bus local to the instance ($0-<short> / $0-<short>-out), so several instances do
not get in each other's way. The other parts (controller layer, pads, pad translator, display)
become subpatches; their own $0 names get a prefix, so they stay apart as they were as
abstractions.

User banks kept by the external (banks=[(write, read, file), ...]): each file beside the patch
that holds the object (Pd's [pdcontrol] dir 1). At load it is read if it is there; otherwise the
bank beside the external stays (the starting point). The write / read messages without a file
name use that file, with a file name they go on unchanged. save = store, then the first write.
banks=[] leaves all of that to the external or the editor.

MIDI in: ("raw", inlet) raw bytes from [midiin] into that inlet (("raw", inlet, "sysex"): also
the System Exclusive bytes from [sysexin]), or ("notein",) notes as lists
(note velocity channel) and bend as "bend -1..1" into inlet 1.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

OBJ_KINDS = ("obj", "msg", "text", "floatatom", "symbolatom", "listbox")


def read(path):
    with open(path) as fh:
        lines = fh.read().splitlines()
    assert lines and lines[0].startswith("#N canvas"), path
    return lines


def top_objects(lines):
    """(x, y) of every object on the top canvas, in Pd's order, and the top-level connections"""
    depth, objs, conns = 0, [], []
    for ln in lines[1:]:
        if ln.startswith("#N canvas"):
            depth += 1
            continue
        if ln.startswith("#X restore"):
            depth -= 1
            if depth == 0:
                p = ln.split()
                objs.append((int(p[2]), int(p[3])))
            continue
        if depth:
            continue
        p = re.split(r"(?<!\\) ", ln.rstrip(";"))
        if len(p) > 3 and p[0] == "#X" and p[1] in OBJ_KINDS:
            objs.append((int(p[2]), int(p[3])))
        elif len(p) > 5 and p[0] == "#X" and p[1] == "connect":
            conns.append(tuple(int(v) for v in p[2:6]))
    return objs, conns


def as_subpatch(lines, name, x, y):
    """an abstraction's lines as [pd name] (closed); its $0 names get a prefix of the name's first
    three letters ($0-cc-, $0-pad-, $0-lkd-): short, so the boxes keep the width patchwriter planned"""
    m = re.match(r"#N canvas (\d+) (\d+) (\d+) (\d+) \d+;$", lines[0])
    assert m, lines[0]
    body = [ln.replace("\\$0-", f"\\$0-{name[:3]}-") for ln in lines[1:]]
    return [f"#N canvas {m[1]} {m[2]} {m[3]} {m[4]} {name} 0;"] + body + [f"#X restore {x} {y} pd {name};"]


def subst(lines, rules, name):
    """regex replacements on whole lines, each must hit at least once"""
    out, hits = [], [0] * len(rules)
    for ln in lines:
        for k, (pat, rep) in enumerate(rules):
            ln, c = re.subn(pat, lambda m, rep=rep: m[1] + rep, ln)
            hits[k] += c
        out.append(ln)
    for (pat, _), c in zip(rules, hits):
        assert c, f"{name}: no match for {pat}"
    return out


def bank_rewrite(lines, f):
    """[ufread f <default> <text>] and [write f( -> the file beside the patch ($0-path0)"""
    out = []
    uf = re.compile(r"^#X obj (\d+) (\d+) ufread " + re.escape(f) + r" (\S+) (\S+);$")
    wr = re.compile(r"^#X msg (\d+) (\d+) write " + re.escape(f) + ";$")
    hits = 0
    for ln in lines:
        m = uf.match(ln)
        if m:
            x, y, default, text = m[1], m[2], m[3], m[4]
            out += ["#N canvas 0 50 460 300 bankread 0;",
                    "#X text 10 270 the user bank beside the patch \\, else as before (ufread), f 60;",
                    "#X obj 10 10 inlet;", "#X obj 10 40 t b;", "#X obj 150 10 r \\$0-path0;",
                    "#X obj 150 40 t b s;", "#X obj 10 70 symbol;", "#X obj 10 100 file isfile;",
                    "#X obj 10 130 t b;", "#X obj 10 160 symbol;", "#X obj 10 190 list prepend read;",
                    "#X obj 10 220 list trim;", "#X obj 10 250 s " + text + ";",
                    f"#X obj 200 160 ufread {f} {default} {text};",
                    "#X connect 1 0 2 0;", "#X connect 2 0 5 0;", "#X connect 3 0 4 0;",
                    "#X connect 4 1 5 1;", "#X connect 4 1 8 1;", "#X connect 4 0 5 0;",
                    "#X connect 5 0 6 0;", "#X connect 6 0 7 0;", "#X connect 7 0 8 0;",
                    "#X connect 8 0 9 0;", "#X connect 9 0 10 0;", "#X connect 10 0 11 0;",
                    "#X connect 6 1 12 0;",
                    f"#X restore {x} {y} pd bankread;"]
            hits += 1
            continue
        m = wr.match(ln)
        if m:
            out += ["#N canvas 0 50 360 220 bankwrite 0;",
                    "#X obj 10 10 inlet;", "#X obj 10 40 t b;", "#X obj 120 10 r \\$0-path0;",
                    "#X obj 10 70 symbol;", "#X obj 10 100 list prepend write;",
                    "#X obj 10 130 list trim;", "#X obj 10 160 outlet;",
                    "#X connect 0 0 1 0;", "#X connect 1 0 3 0;", "#X connect 2 0 3 1;",
                    "#X connect 3 0 4 0;", "#X connect 4 0 5 0;", "#X connect 5 0 6 0;",
                    f"#X restore {m[1]} {m[2]} pd bankwrite;"]
            hits += 1
            continue
        out.append(ln)
    assert hits >= 2, f"{f}: ufread / write not found"
    return out


def build(obj, ext, short, edit, cc, edit_title, banks, pads=None, nav=None, lkdisplay=None,
          midi=("raw", 2), pads_channel_rule=True, more_edits=(), save=True, store_writes=False,
          editor_bank=None, channel_msg="channel", clock=False, dir_msgs=(), sig_in=None, adc_in=False,
          surface=False, arg3=None, aux_dac=0, plugins=None, fx=None, cv_in=None):
    """obj: 'juno.i~', ext: the external with its arguments ('juno~'), short: bus name,
    edit / cc / pads / nav / lkdisplay: paths of the generated abstractions,
    edit_title: the title of the bare editor ('juno~ editor'), more_edits: [(path, name)] more
    editors on the same bus, as subpatches [pd name] (click to open). save: 'save' becomes store,
    then the first write (False: 'save' goes to the external unchanged, e.g. tx81z~'s battery RAM).
    store_writes: after every store the first bank is written beside the patch as well (for an
    external whose store writes its own file). editor_bank: the file of a user bank kept in Pd
    by the editor and the pad translator with [ufread <file> <default> <text>] and [write <file>(
    (pdoly8~): those become the file beside the patch (ufread as before when it is not there).
    channel_msg: the external's message for the receive channel ('ch1' for pdoly8~).
    dir_msgs: [(message, name)] sent at load as `message <folder of the patch>/<name>`, whether
    it is there or not (eps~: `library <dir>/eps`, its folder of instruments).
    sig_in: a signal inlet of the external (its index) that becomes inlet 2 of the object, an
    [inlet~] (eps~: the audio to sample). adc_in: Pd's audio inputs 1 and 2 go there as well,
    chosen by the external's reply `recset input n ...` (0 none, 1 in 1, 2 in 2, 3 both, 4 and more none:
    4 the external resamples its own output, 5-12 a plugin track).
    surface: the external drives the Launchkey itself (eps~): no controller layer and no pads
    abstraction (cc=None, pads=None); at load `padchannel <argument 2, 10 if none>` and `lk 1`.
    arg3: (message, text) with surface: argument 3 goes to the external at load as `message $3`
    (eps~: libarg, the library folder).
    plugins: (slot abstraction, first track, count, first signal inlet) (epsp.i~: epsp-slot,
    9, 8, 4): one [slot <track>] per track, fed by the external's messages, its two signal
    outlets into the external's inlets first + 2k, first + 2k + 1.
    fx: [(abstraction, first signal outlet)] (epsp.i~: epsp-fx 2 at 11, epsp-fx 3 at 13): effects
    on two signal outlets of the external each (its buses FX2 / FX3), fed by its messages; their
    output goes into the object's outlets, what they report back to the external over the bus."""
    bus = "\\$0-" + short
    extname = ext.split()[0]
    title_re = r"^(#X obj \d+ \d+ cnv 10 10 10 empty empty )" + re.escape(edit_title.replace(" ", "\\ ")) + "(?= )"
    ed = subst(read(edit), [
        (r"^(#X obj \d+ \d+ s )\\\$1;$", bus + ";"),
        (r"^(#X obj \d+ \d+ r )\\\$1-out;$", bus + "-out;"),
        (title_re, obj),
    ], edit)
    ccl = read(cc) if cc else None               # $1 = channel, the same as argument 1
    pdl = None
    if pads:
        pdl = read(pads)
        if pads_channel_rule:                    # the pads' channel is argument 2
            pdl = subst(pdl, [(r"^(#X obj \d+ \d+ f )\\\$1;$", "\\$2;")], pads)
    nvl = read(nav) if nav else None
    if editor_bank:
        ed = bank_rewrite(ed, editor_bank)
    lkl = read(lkdisplay) if lkdisplay else None

    n = len(top_objects(ed)[0])
    head = re.match(r"#N canvas (\d+) (\d+) (\d+) (\d+) (\d+);$", ed[0])
    width = int(head[3])
    y0 = int(head[4]) + 20                       # below the window: the editor's own height
    lines = [f"#N canvas {head[1]} {head[2]} {head[3]} {head[4]} {head[5]};"] + ed[1:]
    conns, blocks = [], []

    def add(block):
        blocks.append(block if isinstance(block, list) else [block])
        return n + len(blocks) - 1

    def con(a, o, b, i):
        conns.append(f"#X connect {a} {o} {b} {i};")

    def at(a):                                   # x, y of a wiring object
        m = re.match(r"#X \w+ (-?\d+) (-?\d+)", blocks[a - n][-1])
        return int(m[1]), int(m[2])

    def note(x, y, text, f):
        return add(f"#X text {x} {y} {text}, f {f};")

    X, Y = 10, y0
    XR = X + 390                                 # the right column
    # the external's inlets and outlets: with many (eps~ with plugins and CV) it is a wide box, so
    # each source sits right above its inlet and each sink right below its outlet
    ins = [0] + ([sig_in] if sig_in is not None else []) + \
        ([plugins[3] + 2 * plugins[2] - 1] if plugins else []) + \
        ([cv_in[0] + cv_in[1] - 1] if cv_in else []) + ([midi[1]] if midi[0] == "raw" else [])
    outs = [2] + ([2 + 2 * aux_dac] if aux_dac else []) + [fo + 1 for _, fo in (fx or [])]
    nin, nout = max(ins) + 1, max(outs) + 1
    # inlets 30 px apart, outlets 60 (room for a box under each)
    ext_w = -(-(max((nin - 1) * 30, (nout - 1) * 60) + 2) // 6) if max(nin, nout) > 8 else None   # characters
    ext_px = ext_w * 6 + 6 if ext_w else 6 * len(ext.split()[0]) + 6

    def pin(k):
        return X + (round(k * (ext_px - 8) / (nin - 1)) if nin > 1 else 0)

    def pout(k):
        return X + (round(k * (ext_px - 8) / (nout - 1)) if nout > 1 else 0)
    if ext_w:                                    # the right column beside the wide external
        XR = max(XR, X + ext_px + 40)
    parts = ((" \\, controller layer" if cc else "") + (" \\, pads" if pads else "") +
             (" \\, the Launchkey surface in the external" if surface else "") + (" \\, display" if lkdisplay else ""))
    args = "<channel> <pads channel>" if pads or surface else "<channel>"
    argtext = "Argument 1: MIDI channel (0 or none = 1)"
    if pads or surface:
        argtext += " \\, argument 2: Launchkey pads (0 or none = 10)"
    if arg3:
        args += " <" + arg3[1].split(" ")[0] + ">"
        argtext += " \\, argument 3: " + arg3[1]
    files = " and ".join([f for _, _, f in banks] + ([editor_bank] if editor_bank else []))
    nfiles = len(banks) + (1 if editor_bank else 0)
    banktext = (f" The user bank{'s are' if nfiles > 1 else ' is'} {files} beside the patch that "
                f"holds {obj}." if nfiles else "")
    note(X, Y, f"{obj} {args}: {extname} with the editor above{parts} \\, MIDI in and out. "
         f"{argtext}.{banktext} Generated by common/tools/instobj.py \\, do not edit by hand.", 104)
    Y += 70

    # ---- messages in (left): the bank messages without a file -> the files beside the patch
    if banks:
        note(X, Y, "messages in: save and the bank messages without a file use the files beside the patch", 60)
    else:
        note(X, Y, "messages in", 60)
    Y += 40
    inl = add(f"#X obj {X} {Y} inlet;")
    rb = add(f"#X obj {X + 60} {Y} r {bus};")
    sgi = None                                   # the audio inlet: made beside the external
    to_ext = []                                  # (object, outlet) -> external inlet 1
    to_ext_bus = False
    if banks:
        sel = (["save"] if save else []) + (["store"] if store_writes else []) + \
            [m for w, r, _ in banks for m in (w, r)]
        rtext = f"route {' '.join(sel)}"
        ru = add(f"#X obj {X} {Y + 30} {rtext};")
        for a in (inl, rb):
            con(a, 0, ru, 0)
        # everything else to the external: over {bus}-x (the route is wide, the external far below)
        sx = add(f"#X obj {max(X + 6 * len(rtext) + 20, X + 350)} {Y + 55} s {bus}-x;")
        con(ru, len(sel), sx, 0)
        to_ext_bus = True
        first_write = []                         # what bangs the path of the first bank
        if save:
            sv = add(f"#X obj {X} {Y + 60} t b b;")
            st = add(f"#X msg {X + 30} {Y + 120} store;")
            con(ru, sel.index("save"), sv, 0); con(sv, 1, st, 0)
            to_ext.append((st, 0))
            first_write.append((sv, 0))
        if store_writes:                         # store [n] on, then the file beside the patch
            tb_ = add(f"#X obj {X} {Y + 88} t b a;")
            lp = add(f"#X obj {X} {Y + 150} list prepend store;")
            lt = add(f"#X obj {X} {Y + 175} list trim;")
            con(ru, sel.index("store"), tb_, 0); con(tb_, 1, lp, 0); con(lp, 0, lt, 0)
            to_ext.append((lt, 0))
            first_write.append((tb_, 0))
        off = len(sel) - 2 * len(banks)
        for k, (w, r, _) in enumerate(banks):
            by = Y + 60 + k * 100
            bw = add(f"#X obj {X + 70} {by} route bang;")
            br = add(f"#X obj {X + 150} {by} route bang;")
            rp = add(f"#X obj {X + 240} {by} r \\$0-path{k};")
            sw = add(f"#X obj {X + 70} {by + 35} symbol;")    # bare: the path
            aw = add(f"#X obj {X + 120} {by + 35} symbol;")   # with a file name: that one
            sr = add(f"#X obj {X + 170} {by + 35} symbol;")
            ar = add(f"#X obj {X + 220} {by + 35} symbol;")
            mw = add(f"#X msg {X + 70} {by + 65} {w} \\$1;")
            mr = add(f"#X msg {X + 170} {by + 65} {r} \\$1;")
            con(ru, off + 2 * k, bw, 0); con(ru, off + 1 + 2 * k, br, 0)
            if k == 0:
                for a, o in first_write:         # save / store: then the first bank written
                    con(a, o, sw, 0)
            con(bw, 0, sw, 0); con(bw, 1, aw, 0)
            con(br, 0, sr, 0); con(br, 1, ar, 0)
            con(rp, 0, sw, 1); con(rp, 0, sr, 1)
            con(sw, 0, mw, 0); con(aw, 0, mw, 0)
            con(sr, 0, mr, 0); con(ar, 0, mr, 0)
            to_ext += [(mw, 0), (mr, 0)]
        my = Y + 60 + len(banks) * 100 + (60 if store_writes else 0)
    else:
        to_ext += [(inl, 0), (rb, 0)]
        my = Y + 40
    adc_out = False
    if sig_in is not None and adc_in:              # Pd's audio inputs, chosen by recset input n
        ar = add(f"#X obj {X + 100} {Y + 30} r {bus}-out;")
        a1 = add(f"#X obj {X + 100} {Y + 55} route recset;")
        a2 = add(f"#X obj {X + 100} {Y + 80} route input;")
        a3 = add(f"#X obj {X + 100} {Y + 105} sel 0 1 2 3;")   # 4 and more: the external records itself
        gm = [add(f"#X msg {X + 100 + 55 * k} {Y + 130} {g};") for k, g in enumerate(["0 0", "1 0", "0 1", "0.5 0.5", "0 0"])]
        up = add(f"#X obj {X + 100} {Y + 155} unpack f f;")
        g1 = add(f"#X obj {X + 100} {Y + 185} s {bus}-g1;")      # the gains: to the [*~] by the external
        g2 = add(f"#X obj {X + 180} {Y + 185} s {bus}-g2;")
        con(ar, 0, a1, 0); con(a1, 0, a2, 0); con(a2, 0, a3, 0)
        for k, g in enumerate(gm):
            con(a3, k, g, 0); con(g, 0, up, 0)
        con(up, 0, g1, 0); con(up, 1, g2, 0)
        adc_out = True
        my = max(my, Y + 210)

    # ---- MIDI in (left, above the external)
    if midi[0] == "raw":                         # over {bus}-m to the external's MIDI inlet
        mi = add(f"#X obj {X + 290} {my - 35} midiin;")
        smi = add(f"#X obj {X + 290} {my - 10} s {bus}-m;")
        con(mi, 0, smi, 0)
        midi_src = []
        midi_bus = midi[1]
        if len(midi) > 2 and midi[2] == "sysex":
            sxi = add(f"#X obj {X + 350} {my - 35} sysexin;")
            ssx = add(f"#X obj {X + 350} {my - 10} s {bus}-m;")
            con(sxi, 0, ssx, 0)
    else:
        midi_bus = None
        ni = add(f"#X obj {X + 130} {my - 35} notein;")
        pk = add(f"#X obj {X + 130} {my - 10} pack f f f;")
        bi = add(f"#X obj {X + 215} {my - 35} bendin;")
        bx = add(f"#X obj {X + 215} {my - 10} expr (\\$f1 - 8192) / 8192;")
        bm = add(f"#X msg {X + 215} {my + 15} bend \\$1;")
        for k in range(3):
            con(ni, k, pk, k)
        con(bi, 0, bx, 0); con(bx, 0, bm, 0)
        to_ext += [(pk, 0), (bm, 0)]
        midi_src = []
        if clock:                                # MIDI clock ticks (0xF8) -> midiclock (delay sync)
            rt = add(f"#X obj {X + 320} {my - 35} midirealtimein;")
            st = add(f"#X obj {X + 320} {my - 10} sel 248;")
            mc = add(f"#X msg {X + 320} {my + 15} midiclock;")
            con(rt, 0, st, 0); con(st, 0, mc, 0)
            to_ext.append((mc, 0))
        my += 15

    slots = []
    if plugins:                                  # the plugin tracks: above the external
        sab, ft, cnt, fin = plugins
        py = my + 10
        note(X, py, f"plugins: tracks {ft}-{ft + cnt - 1} ({sab} k \\, made when loaded)", 60)
        for i in range(cnt):                     # above its two inlets; two rows (wider than two)
            sx, sy0 = pin(fin + 2 * i), py + 30 + (i % 2) * 90
            rs = add(f"#X obj {sx} {sy0} r {bus}-out;")
            sl = add(f"#X obj {sx} {sy0 + 30} {sab} {ft + i};")
            ss_ = add(f"#X obj {sx + 40} {sy0 + 60} s {bus};")      # what the plugin reports
            con(rs, 0, sl, 0); con(sl, 2, ss_, 0)
            slots.append((sl, fin + 2 * i))
        my = py + 30 + 180 + 10

    # ---- the external and the outlets (left); above it in bands: the CV inputs, the audio to record
    # (the CV inputs beside the plugin tracks: their inlets are further right)
    cv_y = (py + 30) if plugins else my + 20
    sig_y = my + 10 if plugins else cv_y + (130 if cv_in else 0)
    jy = sig_y + (90 if (sig_in is not None and adc_out) else 40 if sig_in is not None else 0) + 30
    jn = add(f"#X obj {X} {jy} {ext}" + (f", f {ext_w};" if ext_w else ";"))
    # everything for inlet 1 comes over {bus}-x: an [s] under each source, one [r] over the external
    for a, o in to_ext:
        ax, ay = at(a)
        sa = add(f"#X obj {ax} {ay + 25} s {bus}-x;")
        con(a, o, sa, 0)
    if to_ext_bus or to_ext:
        rx = add(f"#X obj {X + 20} {jy - 25} r {bus}-x;")
        con(rx, 0, jn, 0)
    if midi_bus is not None:
        rm = add(f"#X obj {X + 200} {jy - 25} r {bus}-m;")
        con(rm, 0, jn, midi_bus)
    for a, o, i in midi_src:
        con(a, o, jn, i)
    for sl, i in slots:
        con(sl, 0, jn, i); con(sl, 1, jn, i + 1)
    if cv_in:                                    # (first inlet, count): catch~ <name>1 .. (the Bela's
        first, count, name = cv_in               # analog inputs throw~ there; nothing: 0)
        for c in range(count):                   # above its inlet; the s~ for the plugins in 3 rows
            cx = pin(first + c)
            cv = add(f"#X obj {cx} {cv_y} catch~ {name}{c + 1};")
            con(cv, 0, jn, first + c)
            cs = add(f"#X obj {cx + 30} {cv_y + 30 + 30 * (c % 3)} s~ {name}s{c + 1};")   # for the plugins
            con(cv, 0, cs, 0)
    if sig_in is not None:                       # the audio to record: inlet 2 (by x: right of inlet 1)
        sx = max(pin(sig_in), X + 50)
        sgi = add(f"#X obj {sx} {jy - 30} inlet~;")
        con(sgi, 0, jn, sig_in)
        if adc_out:                              # and Pd's audio inputs, by the gains above
            ad = add(f"#X obj {sx + 60} {sig_y} adc~ 1 2;")
            rg1 = add(f"#X obj {sx + 130} {sig_y} r {bus}-g1;")
            rg2 = add(f"#X obj {sx + 230} {sig_y} r {bus}-g2;")
            m1 = add(f"#X obj {sx + 60} {sig_y + 30} *~ 1;")
            m2 = add(f"#X obj {sx + 160} {sig_y + 30} *~ 0;")
            con(ad, 0, m1, 0); con(ad, 1, m2, 0); con(rg1, 0, m1, 1); con(rg2, 0, m2, 1)
            con(m1, 0, jn, sig_in); con(m2, 0, jn, sig_in)
    # below the external: the AUX DACs right under their outlets (first row), the effects of the
    # FX track under theirs; the outlets further down, so the long ways from the effects back to
    # outlet~ 1-2 (signals: no [s~]/[r~], which can add a block of delay) run below everything
    # else and through no box
    oy = jy + (90 + 90 * len(fx) + 50 if fx else 60)
    o1 = add(f"#X obj {X} {oy} outlet~;")
    o2 = add(f"#X obj {X + 60} {oy} outlet~;")
    if ext_w:                                    # the messages: over {bus}-o, below the outlets
        so2 = add(f"#X obj {pout(2) - 45} {jy + 30} s {bus}-o;")
        ro2 = add(f"#X obj {X + 130} {oy + 30} r {bus}-o;")
        rf = add(f"#X obj {X + 130} {oy + 60} route float;")
        mo = add(f"#X obj {X + 130} {oy + 95} midiout;")
        ta = add(f"#X obj {X + 190} {oy + 95} t a a;")
        so = add(f"#X obj {X + 250} {oy + 125} s {bus}-out;")
        o3 = add(f"#X obj {X + 190} {oy + 155} outlet;")
        con(jn, 2, so2, 0); con(ro2, 0, rf, 0)
    else:
        rf = add(f"#X obj {X + 130} {jy + 30} route float;")
        mo = add(f"#X obj {X + 130} {jy + 65} midiout;")
        so = add(f"#X obj {X + 210} {jy + 65} s {bus}-out;")
        o3 = add(f"#X obj {X + 320} {oy} outlet;")
    con(jn, 0, o1, 0); con(jn, 1, o2, 0)
    if not ext_w:
        con(jn, 2, rf, 0)
    for q, (fab, fo) in enumerate(fx or []):     # the effects: between the external and the outlets
        fx_x = max(pout(fo) - 26, X + 430 + 100 * q)
        fy = jy + 90 + 90 * q                    # each a step lower: its receive below the
        rq = add(f"#X obj {fx_x - 100} {fy - 30} r {bus}-out;")   # lines into the one before
        fq = add(f"#X obj {fx_x} {fy} {fab};")
        fs = add(f"#X obj {fx_x + 30} {fy + 30} s {bus};")
        con(rq, 0, fq, 0); con(jn, fo, fq, 1); con(jn, fo + 1, fq, 2)
        con(fq, 0, o1, 0); con(fq, 1, o2, 0); con(fq, 2, fs, 0)
    con(rf, 0, mo, 0)                            # MIDI bytes: SysEx, thru
    if ext_w:                                    # first the bus, then the outlet (as before)
        con(rf, 1, ta, 0); con(ta, 1, so, 0); con(ta, 0, o3, 0)
    else:
        con(rf, 1, so, 0); con(rf, 1, o3, 0)
    if aux_dac:                                  # the external's AUX outlets (after the message
        for j in range(aux_dac):                 # outlet) straight to Pd's DACs 3-4 ...
            d = add(f"#X obj {pout(3 + 2 * j)} {jy + 30} dac~ {2 * j + 3} {2 * j + 4};")
            con(jn, 3 + 2 * j, d, 0); con(jn, 4 + 2 * j, d, 1)
        note(X, oy + 140, "AUX outputs (outlets 4-11 of the external): straight to the DACs 3-4 ...", 60)

    # ---- at load (right): channel; per bank its path, read it if it is there
    ly = Y - 40
    note(XR, ly, "at load: MIDI channel" + (" \\, user bank" if banks or editor_bank else "") +
         (" \\, folder" if dir_msgs and not banks else ""), 40)
    ly += 40
    lb = add(f"#X obj {XR} {ly} loadbang;")
    tl = add(f"#X obj {XR} {ly + 25} t b b;")
    fa = add(f"#X obj {XR + 80} {ly + 50} f \\$1;")
    mx = add(f"#X obj {XR + 80} {ly + 75} max 1;")
    ch = add(f"#X msg {XR + 80} {ly + 100} {channel_msg} \\$1;")
    sc1 = add(f"#X obj {XR + 80} {ly + 125} s {bus};")
    con(lb, 0, tl, 0)
    con(tl, 1, fa, 0); con(fa, 0, mx, 0); con(mx, 0, ch, 0); con(ch, 0, sc1, 0)
    cy = ly + 160
    if editor_bank:
        dm = add(f"#X msg {XR} {ly + 50} dir 1;")
        pc = add(f"#X obj {XR} {ly + 75} pdcontrol;")
        mf = add(f"#X obj {XR} {ly + 155} makefilename %s/{editor_bank};")
        sp_ = add(f"#X obj {XR} {ly + 180} s \\$0-path0;")
        con(tl, 0, dm, 0); con(dm, 0, pc, 0); con(pc, 0, mf, 0); con(mf, 0, sp_, 0)
        cy = ly + 215
    if banks or dir_msgs:
        dm = add(f"#X msg {XR} {ly + 50} dir 1;")
        pc = add(f"#X obj {XR} {ly + 75} pdcontrol;")
        con(tl, 0, dm, 0); con(dm, 0, pc, 0)
        for k, (msg, name) in enumerate(dir_msgs):      # folders beside the patch, always sent
            dx = XR + 110 + k * 120                     # below the channel chain
            dmf = add(f"#X obj {dx} {ly + 155} makefilename %s/{name};")
            dmm = add(f"#X msg {dx} {ly + 180} {msg} \\$1;")
            dms = add(f"#X obj {dx} {ly + 205} s {bus};")
            con(pc, 0, dmf, 0); con(dmf, 0, dmm, 0); con(dmm, 0, dms, 0)
        cy = ly + 245
    if banks:
        fan = add(f"#X obj {XR} {ly + 155} t " + " ".join(["s"] * len(banks)) + ";")
        con(pc, 0, fan, 0)
        dy = 60 if dir_msgs else 0               # room for the folder messages
        for k, (_, r, f) in enumerate(banks):
            bx = XR                              # one chain below the other
            by = ly + 185 + dy + k * 130
            mf = add(f"#X obj {bx} {by} makefilename %s/{f};")
            con(fan, len(banks) - 1 - k, mf, 0)
            ts = add(f"#X obj {bx} {by + 25} t s s;")
            fi = add(f"#X obj {bx} {by + 50} file isfile;")
            sp_ = add(f"#X obj {bx + 120} {by + 50} s \\$0-path{k};")
            ur = add(f"#X msg {bx} {by + 75} {r};")
            sc2 = add(f"#X obj {bx} {by + 100} s {bus};")
            con(mf, 0, ts, 0)
            con(ts, 1, sp_, 0)                   # first the path
            con(ts, 0, fi, 0); con(fi, 0, ur, 0); con(ur, 0, sc2, 0)   # then: read it, if there
        cy = ly + 185 + dy + len(banks) * 130

    # ---- controller layer, pads, pad translator, Launchkey display (right, below): by the bus
    cy = max(cy, jy + 40)
    if surface:                                  # the pads' channel, the surface on
        note(XR, cy, "at load: the Launchkey surface (pads channel)", 40)
        cy += 30
        lb2 = add(f"#X obj {XR} {cy} loadbang;")
        tb2 = add(f"#X obj {XR} {cy + 25} t b b;")
        f2 = add(f"#X obj {XR} {cy + 50} f \\$2;")
        s0 = add(f"#X obj {XR} {cy + 75} sel 0;")
        m10 = add(f"#X msg {XR} {cy + 100} 10;")
        pch = add(f"#X msg {XR} {cy + 125} padchannel \\$1;")
        lk1 = add(f"#X msg {XR + 120} {cy + 125} lk 1;")
        if arg3:   # argument 3 from [pdcontrol] (a $3 in a message box is the message's own)
            pa = add(f"#X msg {XR + 160} {cy + 50} args;")
            pc = add(f"#X obj {XR + 160} {cy + 75} pdcontrol;")
            ls = add(f"#X obj {XR + 160} {cy + 100} list split 2;")
            rb = add(f"#X obj {XR + 260} {cy + 125} route bang;")
            a3 = add(f"#X msg {XR + 300} {cy + 150} {arg3[0]} \\$1;")
            con(tb2, 0, pa, 0); con(pa, 0, pc, 0); con(pc, 0, ls, 0); con(ls, 1, rb, 0); con(rb, 1, a3, 0)
        ss = add(f"#X obj {XR} {cy + 175} s {bus};")
        con(lb2, 0, tb2, 0); con(tb2, 1, f2, 0); con(f2, 0, s0, 0)
        con(s0, 0, m10, 0); con(s0, 1, pch, 0); con(m10, 0, pch, 0)
        con(tb2, 0, lk1, 0); con(pch, 0, ss, 0); con(lk1, 0, ss, 0)
        if arg3:
            sa3 = add(f"#X obj {XR + 300} {cy + 175} s {bus};")
            con(a3, 0, sa3, 0)
        cy += 215
    note(XR, cy, ("controller layer" if cc else "Launchkey") + (" \\, pads" if pads else "") +
         (" \\, display" if lkdisplay else ""), 40)
    cy += 30
    ro = add(f"#X obj {XR} {cy} r {bus}-out;")
    if ccl:
        pcc = add(as_subpatch(ccl, "cc", XR, cy + 30))
        sc = add(f"#X obj {XR} {cy + 60} s {bus};")
        con(ro, 0, pcc, 0); con(pcc, 0, sc, 0)   # info in, n <name> <value> out
    disp = (ro, 0)                               # what the display shows
    xp = XR + max(70, 6 * len(f"r $0-{short}-out") + 20)   # beside the receive, not over it
    if pdl:
        ppd = add(as_subpatch(pdl, "pads", xp, cy))
        if nvl:                                  # pads -> translator -> instrument, display
            nsub = as_subpatch(nvl, "nav", xp, cy + 30)
            if editor_bank:
                nsub = nsub[:1] + bank_rewrite(nsub[1:-1], editor_bank) + nsub[-1:]
            pnv = add(nsub)
            sp = add(f"#X obj {xp} {cy + 60} s {bus};")
            con(ppd, 0, pnv, 0); con(ro, 0, pnv, 1); con(pnv, 0, sp, 0)
            disp = (pnv, 1)
        else:
            sp = add(f"#X obj {xp} {cy + 30} s {bus};")
            con(ppd, 0, sp, 0)                   # pads (their save goes to the bank beside the patch)
    if lkl:
        plk = add(as_subpatch(lkl, "lkdisplay", xp + 80, cy + 90))
        ml = add(f"#X obj {xp + 80} {cy + 120} midiout;")
        con(disp[0], disp[1], plk, 0); con(plk, 0, ml, 0)
        if pdl:
            con(ppd, 1, plk, 0)                  # the pads' own display lines (own pads, init armed)

    # ---- more editors on the same bus (right, below): click to open
    if more_edits:
        ey = cy + 170
        note(XR, ey, "more editors on the same bus: click to open", 50)
        for k, (path, name) in enumerate(more_edits):
            el = subst(read(path), [(r"^(#X obj \d+ \d+ s )\\\$1;$", bus + ";"),
                                    (r"^(#X obj \d+ \d+ r )\\\$1-out;$", bus + "-out;")], path)
            add(as_subpatch(el, name, XR + k * 100, ey + 30))

    place(blocks, conns, n)
    for b in blocks:
        lines += b
    out = lines + conns
    check(out, n, width)
    return out


def place(blocks, conns, first):
    """clean Pd code: the boxes of the wiring part move down until each is below every box it gets
    a connection from and off every box placed before it (patchwriter's placement; the generator's
    x and order stay). blocks: one object each (a line, or a subpatch ending in #X restore)."""
    import patchwriter as G
    p = G.P(None)
    where = []
    for b in blocks:
        ln = b[-1]
        m = re.match(r"#X (obj|msg|text|restore|floatatom|symbolatom) (-?\d+) (-?\d+) ?(.*);$", ln)
        k = m[1]
        kind = "text" if k == "text" else ("msg" if k == "msg" else "obj")
        w = re.search(r", f (\d+)$", m[4])
        txt = re.sub(r", f \d+$", "", m[4]).replace("\\", "")
        p.o.append((kind, int(m[2]), int(m[3]), txt))
        if w and kind != "text":
            p.width[len(p.o) - 1] = int(w[1])
        where.append(m)
    for c in conns:
        a, o, b, i = (int(v) for v in c.rstrip(";").split()[2:6])
        if a >= first and b >= first:
            p.c.append((a - first, o, b - first, i))
    p.place()
    for k, (b, m) in enumerate(zip(blocks, where)):
        y = p.o[k][2]
        if y != int(m[3]):
            b[-1] = f"#X {m[1]} {m[2]} {y}" + b[-1][m.end(3):]


def check(lines, first, width):
    """every wire of the wiring part runs downwards; everything within the editor's width"""
    objs, conns = top_objects(lines)
    for a, _, b, _ in conns:
        if a >= first or b >= first:
            assert objs[b][1] > objs[a][1], f"wire {a} -> {b} does not run downwards"
    for x, _ in objs[first:]:
        assert 10 <= x <= width, f"object at x {x} outside the editor"


def write(path, **kw):
    out = build(**kw)
    with open(path, "w") as fh:
        fh.write("\n".join(out) + "\n")
    print("wrote", path)
