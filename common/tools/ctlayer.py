#!/usr/bin/env python3
"""Controller layer: one MIDI channel per instrument, the same CC pages for every instrument.

The pages (what the Launchkey sends, encoder 1-8 on page 1-11). Left out: 32 (bank LSB),
38 (data LSB), 64-69 (pedals), 84 (portamento control), 88 (high-res velocity),
96-101 (data inc/dec, NRPN, RPN), 120-127 (channel mode). 10 full pages and one of 4.

    page  1: 20 21 22 23 24 25 26 27        page  7: 76 77 78 79 80 81 82 83
    page  2: 28 29 30 31 33 34 35 36        page  8: 85 86 87 89 90 91 92 93
    page  3: 37 39 40 41 42 43 44 45        page  9: 94 95 102 103 104 105 106 107
    page  4: 46 47 48 49 50 51 52 53        page 10: 108 109 110 111 112 113 114 115
    page  5: 54 55 56 57 58 59 60 61        page 11: 116 117 118 119
    page  6: 62 63 70 71 72 73 74 75

An instrument puts its settings in rows (row k = page k); free places stay empty.
build(rows) makes the layer abstraction [<name> <channel>] (channel 0 = all):
  [ctlin] inside, CC on its channel -> outlet: n <name> <0-127>  (to the instrument)
  inlet: the instrument's reports "info <name> <0-127> <text>" (every change, also its own)
         pickup 0/1   (default 1)      sync   (asks for all its settings: ninfo ...)
         channel <0-16>  the instrument reports its receive channel: the layer follows it
         txchannel <1-16>  the instrument reports a send channel: the feedback goes out on it
                           (without it, or with 0, the feedback uses the receive channel)
  CC 3 on its channel (any value) = sync request from the controller (the Launchkey firmware sends
  it before its first CC on a new channel): all values go back to the controller.
  Feedback: a change that did not come from the encoder itself (preset, editor, message)
  goes back to the controller as CC on the same channel and number ([ctlout]), so a
  controller that takes incoming CC knows the new value. Pickup: after such a change the
  encoder acts only when it reaches the value (within 3) or crosses it, so nothing jumps
  with a controller that ignores the feedback. A change from the encoder is not echoed:
  the instrument reports it in the same logical time, which marks it as its own.
The instrument needs: n <name> <0-127>, ninfo <name>, and "info <name> <0-127> <text>" on
an outlet for every change. Other selectors: write(..., sel=("fm", "fminfo", "fm"))
(set, ask, report), e.g. the FM view of tx81zn~.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

# Shared by all instruments (common/tools). Joins the three versions that had grown apart:
# the feedback queue and the selector option (tx81z-pd) and txchannel (CZ4, pico-vintage-synths).

RESERVED = {32, 38, 64, 65, 66, 67, 68, 69, 84, 88, 96, 97, 98, 99, 100, 101}
FREE = [c for c in range(20, 120) if c not in RESERVED]
PAGES = [FREE[k:k + 8] for k in range(0, len(FREE), 8)]
assert len(PAGES) == 11 and len(PAGES[-1]) == 4


def cc_pairs(rows):
    """rows: [(title, [name or None, ...]), ...] -> [(name, cc), ...] in page order. A name may
    be on two pages (juno: the envelope on PERFORM and on ENV); never twice on one page."""
    assert len(rows) <= len(PAGES), "more rows than pages"
    v = []
    for (title, names), page in zip(rows, PAGES):
        assert len(names) <= len(page), f"row {title}: {len(names)} > {len(page)} places"
        ns = [n for n in names if n]
        assert len(ns) == len(set(ns)), f"row {title}: a name twice"
        v += [(nm, cc) for nm, cc in zip(names, page) if nm]
    return v


def cc_map(rows):
    """rows -> {name: cc}, the first CC of a name"""
    m = {}
    for nm, cc in cc_pairs(rows):
        m.setdefault(nm, cc)
    return m


def row_ccs(rows, k):
    """the CC numbers of row k, one per name (None for an empty place)"""
    return [cc if nm else None for nm, cc in zip(rows[k][1], PAGES[k])]


def page_text(k):
    pg = PAGES[k]
    runs, a = [], pg[0]
    for i in range(1, len(pg) + 1):
        if i == len(pg) or pg[i] != pg[i - 1] + 1:
            runs.append(f"{a}-{pg[i - 1]}" if pg[i - 1] != a else f"{a}"); a = pg[i] if i < len(pg) else 0
    return " ".join(runs)


def build(title, rows, sel=("n", "ninfo", "info")):
    """The layer as clean Pd code (skill pd-clean-code): groups with a comment each, buses between
    them ($0-init, $0-t0, $0-chin, $0-ch, $0-txch, $0-fbch, $0-pickup, $0-sync, $0-out, $0-fbcc,
    $0-fbval); patchwriter places the boxes downwards."""
    s_set, s_ask, s_info = sel
    import patchwriter as G                      # the patch writer P
    m = cc_map(rows)
    p = G.P(None, 1300, 900)
    p.note(f"{title}: controller layer - CC pages 20-119 (without 32 38 64-69 84 88 96-101) on channel $1 "
           f"(0 = all) -> {s_set} <name> <0-127>. Inlet: {s_info} <name> <0-127> <text> from the instrument, "
           "pickup 0/1, sync (also CC 3 from the controller), channel <n> (0 = all; the instrument reports its channel), txchannel <n> (feedback channel). Changes from elsewhere go back to the controller as CC (ctlout), "
           "pickup avoids jumps. Table: line = CC number, the setting or -. "
           "Generated by common/tools/ctlayer.py, do not edit by hand.", 10, 6)
    A = lambda t, x, y: p.add(t, x, y)
    M = lambda t, x, y: p.msg(t, x, y)

    # ---- init (left top): tables, timers, channel, pickup on, sync after 500 ms
    p.note("init", 10, 70)
    lb = A("loadbang", 10, 100)
    tb = A("t b b b b", 10, 130); p.con(lb, 0, tb, 0)
    dl = A("del 500", 10, 160); p.con(tb, 0, dl, 0)
    ssy = A("s $0-sync", 10, 190); p.con(dl, 0, ssy, 0)
    on1 = M("1", 80, 160); p.con(tb, 0, on1, 0)
    spu = A("s $0-pickup", 80, 190); p.con(on1, 0, spu, 0)
    sch = A("s $0-chin", 160, 160); p.con(tb, 1, sch, 0)
    st0 = A("s $0-t0", 240, 160); p.con(tb, 2, st0, 0)
    si = A("s $0-init", 180, 190); p.con(tb, 3, si, 0)
    ri = A("r $0-init", 10, 230)
    c1 = M("const 1", 10, 260); p.con(ri, 0, c1, 0)
    c2 = M("const -1000", 100, 260); p.con(ri, 0, c2, 0)   # -1000: no last position yet
    apk = A("array define $0-pk 128", 10, 290); p.con(c1, 0, apk, 0)
    aow = A("array define $0-own 128", 180, 320); p.con(c2, 0, aow, 0)
    apv = A("array define $0-prev 128", 180, 350); p.con(c2, 0, apv, 0)
    A("array define $0-cur 128", 10, 380)
    A("text define -k $0-map", 10, 410)
    two = len(cc_pairs(rows)) > len(m)               # names on two pages: their second CC too
    if two:
        A("text define -k $0-map2", 180, 410)

    # ---- channel (right top): receive channel, feedback channel
    p.note("channel: receive ($0-ch) and feedback ($0-fbch)", 700, 70)
    rci = A("r $0-chin", 700, 100)
    ch = A("f $1", 700, 130); p.con(rci, 0, ch, 0)
    tch = A("t f f", 700, 160); p.con(ch, 0, tch, 0)
    rtx = A("r $0-txch", 850, 160)
    chmax = A("expr if($f2 > 0, $f2, max($f1, 1))", 760, 190)
    p.con(tch, 0, chmax, 0); p.con(rtx, 0, chmax, 1)
    sch2 = A("s $0-ch", 700, 220); p.con(tch, 1, sch2, 0)
    sfb = A("s $0-fbch", 760, 220); p.con(chmax, 0, sfb, 0)

    # ---- CC in (left): channel filter, the encoder's state, pickup test, n <name> <value>
    # (the state above the inlets of the test: value, pk, cur, prev, pickup, name known)
    p.note("CC in: channel filter -> state of the encoder -> pickup -> " + s_set + " <name> <value>", 10, 470)
    ci = A("ctlin", 10, 500)
    pk = A("pack f f f", 10, 530)
    p.con(ci, 2, pk, 2); p.con(ci, 1, pk, 1); p.con(ci, 0, pk, 0)
    tl = A("t l l", 10, 560); p.con(pk, 0, tl, 0)
    u1 = A("unpack f f f", 100, 590); p.con(tl, 1, u1, 0)
    rch = A("r $0-ch", 230, 590)
    chok = A("expr $f1 == $f2 || $f2 == 0", 100, 620); p.con(u1, 2, chok, 0); p.con(rch, 0, chok, 1)
    sp = A("spigot", 10, 650); p.con(tl, 0, sp, 0); p.con(chok, 0, sp, 1)
    u2 = A("unpack f f f", 10, 680); p.con(sp, 0, u2, 0)
    tc = A("t f f f f f", 100, 710); p.con(u2, 1, tc, 0)     # the cc: name, state, index (right first)
    s3 = A("sel 3", 190, 710); p.con(u2, 1, s3, 0)              # CC 3: sync request
    ssy2 = A("s $0-sync", 190, 740); p.con(s3, 0, ssy2, 0)
    sidx = A("s $0-idx", 100, 740); p.con(tc, 0, sidx, 0)
    rpk = A("tabread $0-pk", 170, 760); p.con(tc, 2, rpk, 0)
    rcur = A("tabread $0-cur", 250, 790); p.con(tc, 3, rcur, 0)
    rpv = A("tabread $0-prev", 260, 830); p.con(tc, 1, rpv, 0)
    tg = A("text get $0-map", 370, 740); p.con(tc, 4, tg, 0)      # name (or -)
    ltr = A("list trim", 370, 770); p.con(tg, 0, ltr, 0)
    rdash = A("route -", 370, 800); p.con(ltr, 0, rdash, 0)
    nm = A("list", 430, 830); p.con(rdash, 1, nm, 0)
    tbl = A("t b l", 430, 860); p.con(nm, 0, tbl, 0)
    snm = A("s $0-name", 500, 890); p.con(tbl, 1, snm, 0)
    v0 = M("0", 370, 890); v1 = M("1", 430, 890)
    p.con(rdash, 0, v0, 0); p.con(tbl, 0, v1, 0)
    rpu = A("r $0-pickup", 300, 890)
    tv = A("t f f f", 10, 890); p.con(u2, 0, tv, 0)            # the value
    spos = A("s $0-pos", 100, 910); p.con(tv, 2, spos, 0)       # the position: prev, always
    sval = A("s $0-val", 170, 910); p.con(tv, 1, sval, 0)
    pass_ = A("expr if($f6 == 0, 0, if($f5 == 0, 1, $f2 != 0 || abs($f1 - $f3) <= 3 "
              "|| ($f4 >= 0 && ($f4 - $f3) * ($f1 - $f3) <= 0)))", 10, 930)
    p.con(tv, 0, pass_, 0); p.con(rpk, 0, pass_, 1); p.con(rcur, 0, pass_, 2); p.con(rpv, 0, pass_, 3)
    p.con(rpu, 0, pass_, 4); p.con(v0, 0, pass_, 5); p.con(v1, 0, pass_, 5)
    # passed: mark as own (now), picked up, n <name> <value>; prev: the position, always
    ridx = A("r $0-idx", 330, 1010)
    sel = A("sel 1", 10, 980); p.con(pass_, 0, sel, 0)
    tp = A("t b b b", 10, 1010); p.con(sel, 0, tp, 0)
    rval = A("r $0-val", 130, 1010)
    sv = A("f", 100, 1040); p.con(rval, 0, sv, 1)
    rpos = A("r $0-pos", 470, 1010)
    wpv = A("tabwrite $0-prev", 400, 1040); p.con(rpos, 0, wpv, 0)
    rt0 = A("r $0-t0", 330, 1010)
    t1 = A("timer", 290, 1040); p.con(rt0, 0, t1, 0); p.con(tp, 2, t1, 1)
    wow = A("tabwrite $0-own", 290, 1070); p.con(t1, 0, wow, 0)
    one = M("1", 180, 1040); p.con(tp, 1, one, 0)
    wpk = A("tabwrite $0-pk", 180, 1070); p.con(one, 0, wpk, 0)
    for w in (wpv, wpk, wow):
        p.con(ridx, 0, w, 1)
    p.con(tp, 0, sv, 0)
    rnm = A("r $0-name", 160, 1100)
    lp = A("list prepend", 100, 1130); p.con(sv, 0, lp, 0); p.con(rnm, 0, lp, 1)
    lpn = A(f"list prepend {s_set}", 100, 1160); p.con(lp, 0, lpn, 0)
    ltr2 = A("list trim", 100, 1190); p.con(lpn, 0, ltr2, 0)
    rout = A("r $0-out", 200, 1190)
    out = A("outlet", 100, 1220); p.con(ltr2, 0, out, 0); p.con(rout, 0, out, 0)

    # ---- inlet (right): info / pickup / sync / channel / txchannel
    p.note(f"inlet: {s_info} <name> <0-127> <text>, pickup, sync, channel, txchannel", 700, 280)
    inl = A("inlet", 700, 310)
    rin = A(f"route {s_info} pickup sync channel txchannel", 700, 340); p.con(inl, 0, rin, 0)
    spu2 = A("s $0-pickup", 760, 400); p.con(rin, 1, spu2, 0)
    ssy3 = A("s $0-sync", 850, 400); p.con(rin, 2, ssy3, 0)
    sch3 = A("s $0-chin", 940, 400); p.con(rin, 3, sch3, 0)     # channel <0-16>: follow it (0 = all)
    txt = A("t b f", 1030, 370); p.con(rin, 4, txt, 0)          # txchannel <1-16>: the feedback channel
    stx = A("s $0-txch", 1070, 400); p.con(txt, 1, stx, 0)
    sch4 = A("s $0-chin", 1030, 430); p.con(txt, 0, sch4, 0)
    lst = A("list", 700, 400); p.con(rin, 0, lst, 0)          # "har1 37 .." (selector har1) -> list
    ui = A("unpack s f s", 700, 460); p.con(lst, 0, ui, 0)
    sval = A("s $0-ival", 790, 490); p.con(ui, 1, sval, 0)       # the value: right inlets below
    li = A("list", 700, 490); p.con(ui, 0, li, 0)
    ts = A("text search $0-map", 700, 520); p.con(li, 0, ts, 0)
    mo = A("moses 0", 700, 550); p.con(ts, 0, mo, 0)
    ti = A("t f b f", 700, 610); p.con(mo, 1, ti, 0)
    if two:
        ts2 = A("text search $0-map2", 840, 520); p.con(li, 0, ts2, 0)
        mo2 = A("moses 0", 840, 550); p.con(ts2, 0, mo2, 0); p.con(mo2, 1, ti, 0)
    sfc = A("s $0-fbcc", 900, 640); p.con(ti, 2, sfc, 0)       # the cc: right inlets first
    rt02 = A("r $0-t0", 790, 610)
    t2 = A("timer", 760, 640); p.con(rt02, 0, t2, 0); p.con(ti, 1, t2, 1)
    rown = A("tabread $0-own", 700, 670); p.con(ti, 0, rown, 0)
    own = A("expr $f2 - $f1 < 0.5", 700, 700)                  # marked in this logical time
    p.con(rown, 0, own, 0); p.con(t2, 0, own, 1)
    tw = A("t f b", 700, 730); p.con(own, 0, tw, 0)
    rval = A("r $0-ival", 830, 730)
    fv = A("f", 790, 760); p.con(rval, 0, fv, 1); p.con(tw, 1, fv, 0)
    rfc1 = A("r $0-fbcc", 900, 760)                                 # the cc (set first)
    wcur = A("tabwrite $0-cur", 790, 790); p.con(fv, 0, wcur, 0)  # always: the current value
    p.con(rfc1, 0, wcur, 1)
    sel0 = A("sel 0", 700, 790); p.con(tw, 0, sel0, 0)
    # a change from elsewhere: this encoder must pick up again, the value goes to the controller
    tf = A("t b b", 700, 820); p.con(sel0, 0, tf, 0)
    z = M("0", 790, 850); p.con(tf, 1, z, 0)
    wpk2 = A("tabwrite $0-pk", 790, 880); p.con(z, 0, wpk2, 0); p.con(rfc1, 0, wpk2, 1)
    rval2 = A("r $0-ival", 730, 850)
    fv2 = A("f", 700, 880); p.con(rval2, 0, fv2, 1); p.con(tf, 0, fv2, 0)
    sfv = A("s $0-fbval", 700, 910); p.con(fv2, 0, sfv, 0)

    # ---- sync (right): ninfo for every setting
    p.note(f"sync: {s_ask} for every setting -> outlet", 700, 970)
    rsy = A("r $0-sync", 700, 1000)
    allm = p.msg(", ".join(f"{s_ask} {n}" for n in m), 700, 1030); p.con(rsy, 0, allm, 0)
    so = A("s $0-out", 700, 1250); p.con(allm, 0, so, 0)

    feedback_queue(p)
    return p, m


FB_GAP_MS = 2   # feedback: one CC per 2 ms


def feedback_queue(p):
    """[ctlout] with a queue: a change marks its CC, a metro sends one marked CC every FB_GAP_MS
    (round robin, the newest value). A voice change or a sync request reports ~80 values in one
    logical time; sent at once they overflowed the MIDI output (Bela) or the controller's input,
    and the encoders of the later pages kept stale values (pickup then blocked them).
    In: $0-fbcc (the cc, first), $0-fbval (its value), $0-fbch (the channel), $0-init."""
    A = lambda t, x, y: p.add(t, x, y)
    M = lambda t, x, y: p.msg(t, x, y)
    x, y = 10, 1310
    p.note(f"feedback to the controller: a queue, one CC every {FB_GAP_MS} ms (ctlout)", x, y)
    y += 30
    # a change: value at index cc, mark cc, start the metro
    rv = A("r $0-fbval", x, y)
    rcc = A("r $0-fbcc", x + 120, y)
    q = A("t b f", x, y + 30); p.con(rv, 0, q, 0)
    wv = A("tabwrite $0-fbv", x + 120, y + 60); p.con(q, 1, wv, 0); p.con(rcc, 0, wv, 1)
    one = M("1", x, y + 60); p.con(q, 0, one, 0)
    wd = A("tabwrite $0-dirty", x + 60, y + 90); p.con(one, 0, wd, 0); p.con(rcc, 0, wd, 1)
    roff = A("r $0-qoff", x + 60, y + 120)
    chg = A("change", x, y + 150); p.con(one, 0, chg, 0); p.con(roff, 0, chg, 0)
    A("array define $0-fbv 128", x + 300, y)
    ri = A("r $0-init", x + 300, y + 30)
    z0 = M("const 0", x + 300, y + 60); p.con(ri, 0, z0, 0)
    dirty = A("array define $0-dirty 128", x + 300, y + 90); p.con(z0, 0, dirty, 0)
    # tick: reset found, scan up to 128 places from the last one, stop at the first marked one
    mt = A(f"metro {FB_GAP_MS}", x, y + 180); p.con(chg, 0, mt, 0)
    t3 = A("t b b b", x, y + 210); p.con(mt, 0, t3, 0)
    sdone = A("s $0-scanned", x, y + 240); p.con(t3, 0, sdone, 0)
    n128 = M("128", x + 80, y + 240); p.con(t3, 1, n128, 0)
    zf = M("0", x + 300, y + 240); p.con(t3, 2, zf, 0)
    shit = A("s $0-hit", x + 300, y + 270); p.con(zf, 0, shit, 0)    # found: 0 at the start
    rstop = A("r $0-stop", x + 150, y + 240)
    un = A("until", x + 80, y + 270); p.con(n128, 0, un, 0); p.con(rstop, 0, un, 1)
    rptr = A("r $0-ptr", x + 150, y + 270)
    ptr = A("f", x + 80, y + 300); p.con(un, 0, ptr, 0); p.con(rptr, 0, ptr, 1)
    inc = A("+ 1", x + 80, y + 330); p.con(ptr, 0, inc, 0)
    md = A("mod 128", x + 80, y + 360); p.con(inc, 0, md, 0)
    sptr = A("s $0-ptr", x + 160, y + 390); p.con(md, 0, sptr, 0)
    tff = A("t f f", x + 80, y + 390); p.con(md, 0, tff, 0)
    rd = A("tabread $0-dirty", x + 80, y + 420); p.con(tff, 0, rd, 0)
    s1 = A("sel 1", x + 80, y + 450); p.con(rd, 0, s1, 0)
    tb3 = A("t b b b", x + 80, y + 480); p.con(s1, 0, tb3, 0)
    fl = M("1", x + 80, y + 510); p.con(tb3, 0, fl, 0)
    shit1 = A("s $0-hit", x + 80, y + 540); p.con(fl, 0, shit1, 0)   # ... 1 when a mark is found
    cur = A("f", x + 200, y + 510); p.con(tff, 1, cur, 1); p.con(tb3, 1, cur, 0)
    sstop = A("s $0-stop", x + 260, y + 510); p.con(tb3, 2, sstop, 0)   # stop scanning
    rdone = A("r $0-scanned", x, y + 510)
    rhit = A("r $0-hit", x + 40, y + 540)
    found = A("f", x, y + 570); p.con(rdone, 0, found, 0); p.con(rhit, 0, found, 1)
    s0 = A("sel 0", x, y + 600); p.con(found, 0, s0, 0)
    stop = M("0", x, y + 630); p.con(s0, 0, stop, 0)
    soff = A("s $0-qoff", x, y + 660); p.con(stop, 0, soff, 0)
    # send: index, value -> ctlout (cc, channel set first), clear the mark
    t4 = A("t f f f", x + 200, y + 540); p.con(cur, 0, t4, 0)
    zc = M("0", x + 200, y + 570); p.con(t4, 0, zc, 0)
    rfv = A("tabread $0-fbv", x + 260, y + 570); p.con(t4, 1, rfv, 0)
    wd0 = A("tabwrite $0-dirty", x + 200, y + 600); p.con(zc, 0, wd0, 0); p.con(t4, 2, wd0, 1)
    rfc = A("r $0-fbch", x + 420, y + 600)
    co = A("ctlout", x + 330, y + 630); p.con(rfv, 0, co, 0); p.con(t4, 2, co, 1); p.con(rfc, 0, co, 2)


def write(path, title, rows, sel=("n", "ninfo", "info")):
    import patchwriter as G
    p, m = build(title, rows, sel)
    pairs = cc_pairs(rows)
    by = {cc: nm for nm, cc in pairs}                # CC in: every CC of a name
    data = [by.get(k, "-") for k in range(128)]
    second = {cc: nm for nm, cc in pairs if m[nm] != cc}   # feedback: the second CCs
    data2 = [second.get(k, "-") for k in range(128)]
    out = []
    for ln in p.lines(top=True):
        out.append(ln)
        if ln.endswith("text define -k \\$0-map;"):
            out.append(G.table_data(data))
        if ln.endswith("text define -k \\$0-map2;"):
            out.append(G.table_data(data2))
    open(path, "w").write("\n".join(out) + "\n")
    return m
