#!/usr/bin/env python3
"""Minimal Pd patch writer, shared by the generators of all instruments (common/tools).

lines(top=True) first places the boxes for clean Pd code (skill pd-clean-code, P.clean): the
generator's x positions (its columns and groups) and its order stay; a box moves down until it
is below every box it gets a connection from and off every box placed before it, so every
connection runs down and no box lies on another. A connection that closes a loop becomes
[s $0-w<n>] / [r $0-w<n>] (signal connections never: [s~]/[r~] can add a block of delay).
Long connections are the generator's to avoid: group the objects, use named buses between
groups ([s $0-<name>] / [r $0-<name>]); pdclean.py reports what is left.
"""

FONT = 10
LONG = 300                       # px (|dx| + |dy|): the longest connection pdclean.py accepts
STEP = 30                        # px between a box and the next one below it
GAP = 6                          # px between boxes


def esc(t):
    return t.replace(",", " \\,").replace(";", " \\;").replace("$", "\\$")


class P:
    def __init__(s, name=None, w=700, h=500):
        s.o, s.c, s.name, s.w, s.h = [], [], name, w, h
        s.width = {}                             # box width in characters (", f N"): object index -> N

    def add(s, txt, x, y, kind="obj", width=None):
        s.o.append((kind, x, y, txt))
        if width:
            s.width[len(s.o) - 1] = width        # e.g. a wide box, so its inlets sit far apart
        return len(s.o) - 1

    def msg(s, txt, x, y):
        return s.add(txt, x, y, "msg")

    def note(s, txt, x, y):
        return s.add(txt, x, y, "text")

    def sub(s, p, x, y):
        s.o.append(("sub", x, y, p))
        return len(s.o) - 1

    def con(s, a, o, b, i):
        s.c.append((a, o, b, i))

    # ---- clean Pd code -----------------------------------------------------------------
    def _box(s, i):
        k, x, y, t = s.o[i]
        if k == "sub":
            t = "pd " + t.name
        if k == "text":
            n = min(max(len(t), 10), 100)
            rows = -(-len(t) // n)
        else:
            if t.split()[:1] and t.split()[0] in ("cnv",):
                return None
            ln = len(esc(t).replace("\\", "")) + 4 * t.count("$0-")   # room for a prefix ($0-pad-, instobj)
            n = s.width.get(i) or min(max(ln, 3), 60)
            rows = -(-ln // n)
        return (x, y, x + n * 6 + 6, y + rows * (FONT + 6) + 2)

    def port(s, i, k, n):
        """x of outlet (or inlet) k of n of box i: to put the next box right under it"""
        b = s._box(i)
        w = (b[2] - b[0]) if b else 20
        return s.o[i][1] + (0 if n <= 1 else round(k * (w - 8) / (n - 1)))

    @staticmethod
    def _signal(t):
        c = t.split()[0] if t.split() else ""
        return c.endswith("~")

    def clean(s, names=None):
        """Make this canvas and its subpatches clean (see the module comment)."""
        names = names if names is not None else [0]
        for k, x, y, t in s.o:
            if k == "sub":
                t.clean(names)
        s.o = [list(o) for o in s.o]
        s._convert(s._back_edges(), names)
        s._place()
        s._attach()
        s.o = [tuple(o) for o in s.o]
        right = max([b[2] for b in (s._box(i) for i in range(len(s.o))) if b] + [0])
        s.w = max(s.w, right + 40)

    def place(s):
        """Only the placement of clean(): boxes down below their sources and off each other; no
        [s]/[r] (for patches written by other means, e.g. instobj: the caller handles loops)."""
        s.o = [list(o) for o in s.o]
        s._back_edges()
        s._place()
        s.o = [tuple(o) for o in s.o]

    def _ports(s):
        nout, nin = {}, {}
        for a, o, b, i in s.c:
            nout[a] = max(nout.get(a, 1), o + 1)
            nin[b] = max(nin.get(b, 1), i + 1)
        return nout, nin

    def _segments(s):
        nout, nin = s._ports()
        segs = []
        for a, o, b, i in s.c:
            ba, bb = s._box(a), s._box(b)
            if ba and bb:
                segs.append((a, b, s.port(a, o, nout[a]) + 3, ba[3], s.port(b, i, nin[b]) + 3, bb[1]))
        return segs

    @staticmethod
    def _through(seg, bx):
        _, _, x1, y1, x2, y2 = seg
        l, t, r_, bt = bx[0] + 2, bx[1] + 2, bx[2] - 2, bx[3] - 2
        if max(x1, x2) < l or min(x1, x2) > r_ or max(y1, y2) < t or min(y1, y2) > bt:
            return False
        for n in range(1, 24):
            x, y = x1 + (x2 - x1) * n / 24, y1 + (y2 - y1) * n / 24
            if l < x < r_ and t < y < bt:
                return True
        return False

    def _wire(s, i):                                     # an [s]/[r] made by _convert
        t = s.o[i][3] if s.o[i][0] == "obj" else ""
        return t.startswith("s $0-w") or t.startswith("r $0-w")

    def _text(s, i):
        k, x, y, t = s.o[i]
        return "pd " + t.name if k == "sub" else t

    def _back_edges(s):
        """Kahn's order, ties by (y, x); an edge into a node from one not yet ordered is a back edge."""
        n = len(s.o)
        ins = [[] for _ in range(n)]
        for e, (a, o, b, i) in enumerate(s.c):
            ins[b].append((a, e))
        done, back, order = set(), [], []
        rest = set(range(n))
        while rest:
            ready = [v for v in rest if all(a in done or a == v for a, e in ins[v])]
            v = min(ready or rest, key=lambda q: (s.o[q][2], not s._wire(q), s.o[q][1]))
            back += [e for a, e in ins[v] if a not in done]
            done.add(v)
            rest.discard(v)
            order.append(v)
        s._order = order
        return back

    def _convert(s, edges, names):
        """Replace these connections by [s $0-w<n>] under the outlet and [r $0-w<n>] over the inlet."""
        for e in edges:
            a, o, b, i = s.c[e]
            if s._signal(s._text(a)):
                continue
            names[0] += 1
            nm = f"$0-w{names[0]}"
            A, B = s.o[a], s.o[b]
            s.o.append(["obj", A[1] + 20 * o, A[2] + STEP, f"s {nm}"])
            s.o.append(["obj", B[1] + 20 * i, B[2] - STEP, f"r {nm}"])
            sn, rn = len(s.o) - 2, len(s.o) - 1
            s.c[e] = (a, o, sn, 0)                       # same place: the outlet's order stays
            s.c.append((rn, 0, b, i))
        s._back_edges()

    def _free(s, v):
        bv = s._box(v)
        for q in range(len(s.o)):
            bq = s._box(q) if q != v else None
            if bq and bv[0] < bq[2] + GAP and bq[0] < bv[2] + GAP and bv[1] < bq[3] + GAP and bq[1] < bv[3] + GAP:
                return False
        return True

    def _attach(s):
        """Each [s $0-w..] right under its source, each [r $0-w..] right over its target, in the
        first free place to the right (then a row further away)."""
        src = {b: a for a, o, b, i in s.c}
        dst = {a: (b, i) for a, o, b, i in s.c}
        for v, o in enumerate(s.o):
            t = o[3] if o[0] == "obj" else ""
            if not (t.startswith("s $0-w") or t.startswith("r $0-w")):
                continue
            if t[0] == "s":
                A = s.o[src[v]]
                ba = s._box(src[v])
                x0, ys = A[1], [ba[3] + GAP + k * STEP for k in range(6)]
            else:
                b, i = dst[v]
                B = s.o[b]
                x0, ys = B[1] + 20 * i, [B[2] - STEP - k * STEP for k in range(6)]
            ok = False
            for y in ys:
                for dx in range(0, 400, 10):
                    o[1], o[2] = x0 + dx, y
                    if s._free(v):
                        ok = True
                        break
                if ok:
                    break

    def _free(s, v):
        bv = s._box(v)
        for q in range(len(s.o)):
            bq = s._box(q) if q != v else None
            if bq and bv[0] < bq[2] + GAP and bq[0] < bv[2] + GAP and bv[1] < bq[3] + GAP and bq[1] < bv[3] + GAP:
                return False
        return True

    def _attach(s):
        """Each [r $0-w..] to the first free place over its target (the target may have moved)."""
        dst = {a: (b, i) for a, o, b, i in s.c}
        for v, o in enumerate(s.o):
            if not (s._wire(v) and o[3].startswith("r ")):
                continue
            b, i = dst[v]
            B = s.o[b]
            old = (o[1], o[2])
            x0 = B[1] + 20 * i
            cands = sorted(((dx, dy) for dy in range(STEP, 300, 10) for dx in range(-200, 201, 10)),
                           key=lambda c: abs(c[0]) + c[1])
            for dx, dy in cands:
                o[1], o[2] = x0 + dx, B[2] - dy
                if o[1] >= 10 and o[2] >= 0 and s._free(v):
                    break
            else:
                o[1], o[2] = old

    def _place(s):
        """y: at least the generator's, below every source, below every box placed before."""
        preds = [[] for _ in s.o]
        for a, o, b, i in s.c:
            preds[b].append(a)
        placed = []
        for v in s._order:
            y = s.o[v][2]
            for a in preds[v]:
                ba = s._box(a)
                y = max(y, s.o[a][2] + max(STEP, (ba[3] - ba[1] + GAP) if ba else STEP))
            s.o[v][2] = y
            bv = s._box(v)
            if bv:
                moved = True
                while moved:
                    moved = False
                    for q in placed:
                        bq = s._box(q)
                        bv = s._box(v)
                        if bv[0] < bq[2] + GAP and bq[0] < bv[2] + GAP and bv[1] < bq[3] + GAP and bq[1] < bv[3] + GAP:
                            s.o[v][2] = bq[3] + GAP
                            moved = True
                placed.append(v)

    def lines(s, top=False, clean=True):
        if top and clean:
            s.clean()
        L = [f"#N canvas 0 50 {s.w} {s.h} {FONT};" if top else f"#N canvas 0 50 {s.w} {s.h} {s.name} 0;"]
        # Pd applies a [declare] only through its "#X declare" line right after the canvas header
        # (a patch saved by Pd has it); the object alone does nothing while the patch loads
        for k, x, y, t in s.o:
            if k == "obj" and t.split()[0] == "declare":
                L.append(f"#X declare {esc(' '.join(t.split()[1:]))};")
        for i, (k, x, y, t) in enumerate(s.o):
            if k == "sub":
                L += t.lines()
                L.append(f"#X restore {x} {y} pd {t.name};")
            elif k == "text":
                L.append(f"#X text {x} {y} {esc(t)}, f {min(max(len(t), 10), 100)};")
            else:
                L.append(f"#X {k} {x} {y} {esc(t)}" + (f", f {s.width[i]}" if i in s.width else "") + ";")
        for a, o, b, i in s.c:
            L.append(f"#X connect {a} {o} {b} {i};")
        return L


def table_data(rows):
    return "#A set " + " \\; ".join(rows) + " \\;;"
