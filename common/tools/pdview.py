#!/usr/bin/env python3
"""Draws a canvas of a Pd patch as PNG, to look at the layout: boxes, ports, connections
(signal lines thick); a connection through another box red (as pdclean.py reports it).

usage: python3 common/tools/pdview.py file.pd out.png [canvas name or index, default top]
"""
import sys

from PIL import Image, ImageDraw

import pdclean as C


def draw(path, out, which="0"):
    cvs = C.parse(open(path).read())
    c = cvs[int(which)] if which.isdigit() else next(v for v in cvs if v["name"] == which)
    objs, f = c["objs"], c["font"]
    boxes = {k: C._box(*o, f) for k, o in enumerate(objs)}
    W = max([b[2] for b in boxes.values() if b] + [o[1] + 200 for o in objs]) + 20
    H = max([b[3] for b in boxes.values() if b] + [o[2] + 20 for o in objs]) + 20
    im = Image.new("RGB", (W, H), "white")
    d = ImageDraw.Draw(im)
    port = C.ports(c)
    for k, (kind, x, y, t) in enumerate(objs):
        if kind == "text":
            d.text((x, y), t[:110], fill=(110, 110, 110))
            continue
        b = boxes[k]
        if not b:
            continue
        d.rectangle(b, outline="black", fill=(240, 240, 255) if kind == "msg" else "white")
        d.text((x + 2, y + 2), t.replace("\\", "")[:int((b[2] - b[0]) / 6)], fill="black")
    for a, o, bb, i in c["conns"]:
        if not boxes.get(a) or not boxes.get(bb):
            continue
        x1, y1, x2, y2 = port(a, o, True) + 3, boxes[a][3], port(bb, i) + 3, boxes[bb][1]
        hit = any(C._crosses(x1, y1, x2, y2, bx) for k, bx in boxes.items() if bx and k not in (a, bb))
        sig = "~" in objs[a][3].split()[0] if objs[a][3] else False
        d.line((x1, y1, x2, y2), fill=(220, 0, 0) if hit else (0, 0, 0), width=2 if sig else 1)
    im.save(out)


if __name__ == "__main__":
    draw(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "0")
