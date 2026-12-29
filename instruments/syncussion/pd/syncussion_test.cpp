// syncussion_test -- every preset rendered at 48 kHz: it sounds, it dies away, nothing is NaN or clips;
// a tuned channel follows the keys (an octave up = twice the zero crossings).
#include <cmath>
#include <cstdio>
#include <vector>
#include "syncussion_core.h"

static int fails = 0;
static void check(bool ok, const char *what, double v) {
    std::printf("  %-34s %10.4f  %s\n", what, v, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
static std::vector<float> render(syncussion::Synth &s, int key, int n) {
    std::vector<float> l(n), r(n);
    s.noteOn(key, 110);
    for (int o = 0; o < n; o += 64) s.process(&l[o], &r[o], 64);
    return l;
}
static double rms(const std::vector<float> &x, int a, int b) {
    double e = 0;
    for (int i = a; i < b; ++i) e += double(x[i]) * x[i];
    return std::sqrt(e / (b - a));
}
static int crossings(const std::vector<float> &x, int a, int b) {
    int z = 0;
    for (int i = a + 1; i < b; ++i) z += (x[i - 1] < 0) != (x[i] < 0);
    return z;
}
int main() {
    for (int p = 0; p < syncussion::kPresetCount; ++p) {
        syncussion::Synth s;
        s.setRate(48000);
        s.init();
        s.preset(p);
        std::printf("%s\n", syncussion::kPresets[p].name);
        auto x = render(s, 48, 48000 * 4);
        double peak = 0;
        int bad = 0;
        for (float v : x) { bad += !std::isfinite(v); peak = std::fmax(peak, std::fabs(v)); }
        check(bad == 0, "no NaN", bad);
        check(peak > 0.05 && peak < 1.0, "peak", peak);
        check(rms(x, 0, 4800) > 0.03, "rms first 100 ms", rms(x, 0, 4800));
        check(rms(x, 48000 * 3, 48000 * 4) < 0.01, "rms 3-4 s (dies away)", rms(x, 48000 * 3, 48000 * 4));
    }
    // a plain tone: channel 1 mode A (triangle), no sweep, no LFO, long decay
    std::printf("keys\n");
    int z[2];
    for (int k = 0; k < 2; ++k) {
        syncussion::Synth s;
        s.setRate(48000);
        s.init();
        s.set(syncussion::kKeys, syncussion::zoneValue(0, 3));   // SPLIT: channel 1 below 60
        s.set(syncussion::kMode1, syncussion::zoneValue(0, 6));
        s.set(syncussion::kSweep1, 64);
        s.set(syncussion::kLfoDepth1, 0);
        s.set(syncussion::kDecay1, 120);
        s.set(syncussion::kWidth1, 127);
        auto x = render(s, 36 + 12 * k, 48000);
        z[k] = crossings(x, 4800, 14400);
    }
    const double ratio = double(z[1]) / (z[0] ? z[0] : 1);
    check(ratio > 1.8 && ratio < 2.2, "octave up = 2 x crossings", ratio);
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails != 0;
}
