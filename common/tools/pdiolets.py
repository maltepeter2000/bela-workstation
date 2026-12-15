"""Inlet / outlet counts of common Pd objects, from the box text (None: unknown).

Used by pdclean.py and pdview.py to place the ports where Pd draws them (evenly over the box
width), not only over the ports a patch happens to use.
"""
import re

FIXED = {  # name: (inlets, outlets)
    "inlet": (0, 1), "inlet~": (0, 1), "outlet": (1, 0), "outlet~": (1, 0),
    "f": (2, 1), "float": (2, 1), "i": (2, 1), "int": (2, 1), "symbol": (2, 1), "bang": (1, 1),
    "b": (1, 1), "list": (2, 1), "spigot": (2, 1), "del": (2, 1), "delay": (2, 1),
    "until": (2, 1), "metro": (2, 1), "moses": (2, 2), "change": (1, 1), "print": (1, 0),
    "s": (2, 0), "send": (2, 0), "r": (0, 1), "receive": (0, 1), "s~": (1, 0), "r~": (1, 1),
    "throw~": (1, 0), "catch~": (0, 1), "midiout": (2, 0), "midiin": (0, 2), "loadbang": (1, 1),
    "makefilename": (1, 1), "pack": (2, 1), "unpack": (1, 2), "max": (2, 1), "min": (2, 1),
    "mod": (2, 1), "div": (2, 1), "abs": (1, 1), "pdcontrol": (1, 1), "text": (1, 1),
    "value": (2, 1), "v": (2, 1), "timer": (2, 1), "pipe": (2, 1), "swap": (2, 2),
    "clip": (3, 1), "tabread": (2, 1), "tabwrite": (3, 0), "dac~": (2, 0), "adc~": (1, 2),
    "*~": (2, 1), "+~": (2, 1), "sig~": (1, 1), "line~": (2, 1), "line": (3, 1),
    "file": (1, 2), "ufread": (1, 1), "netsend": (1, 2),
    # our externals with a fixed number of iolets (instruments/*/pd/*.cpp)
    "eps~": (28, 15),
}
OPS = "+ - * / == != > < >= <= && || & | << >> %".split()


def iolets(text):
    t = re.sub(r",\s*f \d+$", "", text).split()
    if not t:
        return None
    n, a = t[0], t[1:]
    if n in ("t", "trigger"):
        return (1, max(len(a), 2))
    if n in ("route", "sel", "select"):
        return (2 if len(a) <= 1 else 1, len(a) + 1)
    if n == "list":
        sub = a[0] if a else "append"
        return {"split": (2, 3), "append": (2, 1), "prepend": (2, 1), "length": (1, 1),
                "fromsymbol": (1, 1), "tosymbol": (1, 1), "store": (2, 2), "trim": (1, 1)}.get(sub)
    if n in ("pack", "unpack") and a:
        return (len(a), 1) if n == "pack" else (1, len(a))
    if n in OPS:
        return (2, 1)
    if n in ("dac~",):
        return (max(len(a), 2), 0)
    if n == "adc~":
        return (1, max(len(a), 2))
    if n in ("expr", "expr~"):
        k = max([int(m) for m in re.findall(r"\$[fsiv](\d+)", text)] + [1])
        return (k, 1)
    if n == "file" and a and a[0] == "isfile":
        return (1, 2)
    return FIXED.get(n)
