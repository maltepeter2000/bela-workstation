#!/usr/bin/env python3
"""Writes pd/chords_tables.h: the wave tables of the ESP programs CHORDS and LOFI CHORDS and the
hiss DUST of LOFI CHORDS, from Peter's repository ES5510-and-ES5505-code (do not edit the header).

usage: python3 tools/gen_tables.py <ES5510-and-ES5505-code folder>

- kTab:     esp/klangerzeugung/chords.tab (werkstatt/chords/waves.py: the eight registrations of
            the divide-down organ and eight waves of the wavetable of Plaits, Emilie Gillet,
            Mutable Instruments, MIT licence; sixteen waves of 1024 words, six sizes each)
- kTabLofi: esp/klangerzeugung/lofi-chords.tab (werkstatt/lofi/waves.py: sixteen own waves,
            coarsely sampled)
- kDust:    the wavesample DUST of the instrument LOFI CHORDS, made as werkstatt/lofi/build.py
            makes it (dust(): seed 16, 15625 Hz, 2.2 s, a loop without a seam)
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "pd", "chords_tables.h")


def tab(path):
    v = [int(x) for x in open(path).read().split()]
    assert len(v) == 16383, (path, len(v))
    return v + [0]


def dust(sr=15625, secs=2.2):
    """as werkstatt/lofi/build.py: hiss, a little hum of the surface and crackles, made in a circle"""
    r = np.random.default_rng(16)
    n = int(sr * secs) // 2 * 2
    F = np.fft.rfftfreq(n, 1 / sr)
    circ = lambda x, g: np.fft.irfft(np.fft.rfft(x) * g, n)  # noqa: E731
    hiss = circ(r.standard_normal(n), F / (F + 400) / (1 + (F / 5000) ** 4))
    hiss /= hiss.std()
    low = circ(r.standard_normal(n), (F > 20) / (1 + (F / 110) ** 4))
    low /= low.std()
    c = np.zeros(n)
    for _ in range(46):
        c[r.integers(n)] += r.choice((-1, 1)) * r.exponential(1) ** 1.5
    c = circ(c, F / (F + 900) / (1 + (F / 4200) ** 4))
    c /= abs(c).max()
    x = .05 * hiss + .035 * low + .75 * c
    x *= 30000 / abs(x).max()
    return [int(v) for v in x.astype('<i2')], sr


def arr(name, v, per=16):
    rows = [", ".join(str(x) for x in v[i:i + per]) for i in range(0, len(v), per)]
    return f"inline const int16_t {name}[{len(v)}] = {{\n    " + ",\n    ".join(rows) + "};\n"


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    k = os.path.join(sys.argv[1], "esp", "klangerzeugung")
    d, sr = dust()
    s = ("// chords_tables.h -- written by tools/gen_tables.py (do not edit): the waves of the ESP programs\n"
         "// CHORDS (after Plaits by Emilie Gillet, Mutable Instruments, MIT licence: third_party/plaits)\n"
         "// and LOFI CHORDS, and the hiss DUST of LOFI CHORDS. Each table: sixteen waves of 1024 words;\n"
         "// in a wave, size N = 15 * 2^m at the words 2^m * 16 ... (m = 0 .. 5), one word more as a guard.\n"
         "#pragma once\n#include <cstdint>\n\nnamespace chords {\n\n")
    s += arr("kTab", tab(os.path.join(k, "chords.tab"))) + "\n"
    s += arr("kTabLofi", tab(os.path.join(k, "lofi-chords.tab"))) + "\n"
    s += f"constexpr int kDustWaveLen = {len(d)};\nconstexpr double kDustWaveRate = {sr}.0;\n" + arr("kDustWave", d)
    s += "\n}  // namespace chords\n"
    open(OUT, "w").write(s)
    print("wrote", os.path.normpath(OUT), len(d), "dust samples")


if __name__ == "__main__":
    main()
