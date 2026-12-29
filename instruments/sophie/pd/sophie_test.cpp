// sophie_test -- every preset rendered at 48 kHz: it sounds, it dies away, nothing is NaN or clips;
// with the modulator off the pitch follows the keys (C4 = 261.6 Hz); a held note with SUSTAIN stays
// until note off; several voices play at once.
#include <cmath>
#include <cstdio>
#include <vector>
#include "sophie_core.h"

static int fails = 0;
static void check(bool ok, const char *what, double v) {
    std::printf("  %-34s %10.4f  %s\n", what, v, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
static void run(sophie::Synth &s, std::vector<float> &l, int a, int b) {
    std::vector<float> r(l.size());
    for (int o = a; o < b; o += 64) s.process(&l[o], &r[o], 64);
}
static double rms(const std::vector<float> &x, int a, int b) {
    double e = 0;
    for (int i = a; i < b; ++i) e += double(x[i]) * x[i];
    return std::sqrt(e / (b - a));
}
static sophie::Synth make(int preset) {
    sophie::Synth s;
    s.setRate(48000);
    s.init();
    s.preset(preset);
    return s;
}
int main() {
    const int sr = 48000;
    for (int p = 0; p < sophie::kPresetCount; ++p) {
        sophie::Synth s = make(p);
        std::printf("%s\n", sophie::kPresets[p].name);
        std::vector<float> x(sr * 6);
        s.noteOn(60, 110);
        run(s, x, 0, sr * 6);
        double peak = 0;
        int bad = 0;
        for (float v : x) { bad += !std::isfinite(v); peak = std::fmax(peak, std::fabs(v)); }
        check(bad == 0, "no NaN", bad);
        check(peak > 0.05 && peak < 1.0, "peak", peak);
        check(rms(x, 0, 4800) > 0.03, "rms first 100 ms", rms(x, 0, 4800));
        // DECAY 94-106 are long rings (time constants 0.6-1.9 s, as the ESP program)
        check(rms(x, sr * 5, sr * 6) < rms(x, 0, sr) / 10, "rms 5-6 s / 0-1 s (dies away)", rms(x, sr * 5, sr * 6) / rms(x, 0, sr));
    }
    std::printf("pitch\n");
    {
        sophie::Synth s = make(0);
        s.set(sophie::kMetal, 0); s.set(sophie::kFbk, 0); s.set(sophie::kColor, 0);
        s.set(sophie::kFold, 0); s.set(sophie::kSweep, 64); s.set(sophie::kDecay, 127);
        std::vector<float> x(sr);
        s.noteOn(60, 127);
        run(s, x, 0, sr);
        int z = 0;
        for (int i = sr / 4 + 1; i < sr * 3 / 4; ++i) z += (x[i - 1] < 0) != (x[i] < 0);
        check(std::fabs(z - 261.6) < 8, "C4 crossings / 0.5 s (261.6)", z);
    }
    std::printf("sustain, release\n");
    {
        sophie::Synth s = make(1);
        s.set(sophie::kSustain, 100);
        std::vector<float> x(sr * 4);
        s.noteOn(48, 110);
        run(s, x, 0, sr * 2);
        s.noteOff(48);
        run(s, x, sr * 2, sr * 4);
        check(rms(x, sr * 3 / 2, sr * 2) > 0.01, "held at 1.5-2 s", rms(x, sr * 3 / 2, sr * 2));
        check(rms(x, sr * 3 + sr / 2, sr * 4) < 0.003, "released at 3.5-4 s", rms(x, sr * 3 + sr / 2, sr * 4));
    }
    std::printf("voices\n");
    {
        sophie::Synth one = make(0), six = make(0);
        one.set(sophie::kVoices, 0);
        std::vector<float> a(sr / 2), b(sr / 2);
        for (int k : {48, 55, 60}) { one.noteOn(k, 110); six.noteOn(k, 110); }
        run(one, a, 0, sr / 2);
        run(six, b, 0, sr / 2);
        check(rms(b, 0, sr / 2) > rms(a, 0, sr / 2) * 1.3, "3 voices louder than 1", rms(b, 0, sr / 2) / rms(a, 0, sr / 2));
    }
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails != 0;
}
