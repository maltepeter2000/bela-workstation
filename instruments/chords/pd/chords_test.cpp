// chords_test -- chords and lofi chords at 48 kHz: every preset sounds, stays below full scale,
// has no NaN and dies away after the key; the chord's notes are where they belong (an OCTAVE
// chord in root position: the strongest partials at the key and its octave); a new key while
// the old chord sounds cuts it off without a click.
#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>
#include "chords_core.h"

static int fails = 0;
static void check(bool ok, const char *what, double v) {
    std::printf("  %-40s %10.4f  %s\n", what, v, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
static void run(chords::Synth &s, std::vector<float> &l, std::vector<float> &r, int from, int n) {
    for (int o = from; o < from + n; o += 64) s.process(&l[o], &r[o], 64);
}
static double rms(const std::vector<float> &x, int a, int b) {
    double e = 0;
    for (int i = a; i < b; ++i) e += double(x[i]) * x[i];
    return std::sqrt(e / (b - a));
}
static double magnitude(const std::vector<float> &x, int a, int n, double f, double sr) {
    std::complex<double> c = 0;
    for (int i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / n);
        c += double(x[a + i]) * w * std::polar(1.0, -2 * M_PI * f * i / sr);
    }
    return std::abs(c) / n;
}
int main() {
    const double sr = 48000;
    for (int lofi = 0; lofi < 2; ++lofi)
        for (int p = 0; p < chords::kPresetCount; ++p) {
            chords::Synth s(lofi);
            s.setRate(sr);
            s.preset(p);
            std::printf("%s %s\n", lofi ? "LOFI" : "CHORDS", chords::preset(lofi, p).name);
            const int n = int(sr * 8);
            std::vector<float> l(n), r(n);
            s.noteOn(57, 100);
            run(s, l, r, 0, int(sr * 2));
            s.noteOff(57);
            run(s, l, r, int(sr * 2), n - int(sr * 2));
            double peak = 0;
            int bad = 0;
            for (int i = 0; i < n; ++i) { bad += !std::isfinite(l[i]) + !std::isfinite(r[i]); peak = std::fmax(peak, std::fmax(std::fabs(l[i]), std::fabs(r[i]))); }
            check(bad == 0, "no NaN", bad);
            check(peak > 0.02 && peak < 1.0, "peak below full scale", peak);
            check(rms(l, int(sr * 0.05), int(sr * 0.5)) > 0.003, "sounds", rms(l, int(sr * 0.05), int(sr * 0.5)));
            check(rms(l, n - int(sr * 0.5), n) < 2e-4 + (lofi ? 0 : 0), "silent after the release", rms(l, n - int(sr * 0.5), n));
        }
    for (int lofi = 0; lofi < 2; ++lofi) {
        std::printf("%s: OCTAVE chord, root position, organ\n", lofi ? "LOFI" : "CHORDS");
        chords::Synth s(lofi);
        s.setRate(sr);
        s.preset(1);
        s.set(chords::kChord, chords::zoneValue(0, 11));
        s.set(chords::kInversion, 51);
        s.set(chords::kWave, 0);
        s.set(chords::kColor, 0);
        s.set(chords::kSustain, 127);
        s.set(chords::kDust, 0);
        s.set(chords::kWobble, lofi ? 0 : 64);
        s.set(chords::kDetune, lofi ? 0 : s.get(chords::kDetune));
        const int n = int(sr * 1.5);
        std::vector<float> l(n), r(n);
        s.noteOn(57, 127);                        // A3, 220 Hz
        run(s, l, r, 0, n);
        const int a = int(sr * 0.5), m = 16384;
        const double f0 = magnitude(l, a, m, 220, sr), f1 = magnitude(l, a, m, 440, sr), off = magnitude(l, a, m, 311, sr);
        check(f0 > 4 * off && f1 > 4 * off, "220 and 440 Hz above 311 Hz", (f0 + f1) / (off + 1e-9));
    }
    for (int lofi = 0; lofi < 2; ++lofi) {
        std::printf("%s: a new key cuts the chord\n", lofi ? "LOFI" : "CHORDS");
        chords::Synth s(lofi);
        s.setRate(sr);
        s.preset(0);
        s.set(chords::kDust, 0);
        const int n = int(sr * 1.2);
        std::vector<float> l(n), r(n);
        s.noteOn(60, 110);
        run(s, l, r, 0, int(sr * 0.6));
        s.noteOn(65, 110);
        run(s, l, r, int(sr * 0.6), n - int(sr * 0.6));
        double step = 0, before = 0;
        for (int i = int(sr * 0.5); i < int(sr * 0.6); ++i) before = std::fmax(before, std::fabs(l[i] - l[i - 1]));
        for (int i = int(sr * 0.65); i < int(sr * 0.75); ++i) before = std::fmax(before, std::fabs(l[i] - l[i - 1]));   // or the new chord
        for (int i = int(sr * 0.6); i < int(sr * 0.603); ++i) step = std::fmax(step, std::fabs(l[i] - l[i - 1]));
        check(step < 2.5 * before + 0.01, "no larger steps in the cut than the chords", step);
        check(rms(l, int(sr * 0.7), int(sr * 1.1)) > 0.003, "the new chord sounds", rms(l, int(sr * 0.7), int(sr * 1.1)));
    }
    std::printf("chords_test: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
