// test_insert: every insert type (eps_insert.h) on a sawtooth: finite, bounded, audible (the
// modulation effects change the signal, OFF leaves it alone), the dynamics (VARIMU, BUTTERCOMP2,
// OPTO LEVELER) lower a loud signal more than a quiet one, VARIMU's OUTPUT boosts above 64; the retired type
// (COMP) is OFF and stepped over; parameter texts.
#include <cmath>
#include <cstdio>
#include <vector>

#include "eps_insert.h"

using namespace eps;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

static double run(int type, float amp, double *diff) {
    const float sr = 44100.f;
    InsertFx f(sr, 256);
    const int *p = insertDef(type).preset;
    f.set(type, p);
    double e = 0, d = 0, ph = 0;
    std::vector<float> l(64), r(64);
    for (int b = 0; b < int(2 * sr / 64); ++b) {
        for (int i = 0; i < 64; ++i) {
            ph += 220.0 / sr;
            if (ph >= 1) ph -= 1;
            l[size_t(i)] = r[size_t(i)] = amp * float(2 * ph - 1);
        }
        std::vector<float> l0 = l, r0 = r;
        f.process(l.data(), r.data(), 64);
        for (int i = 0; i < 64; ++i) {
            const float a = l[size_t(i)], c = r[size_t(i)];
            CHECK(std::isfinite(a) && std::isfinite(c) && std::fabs(a) < 4 && std::fabs(c) < 4,
                  "%s: out of range %f %f", insertDef(type).name, a, c);
            if (b > 100) { e += a * a + c * c; d += (a - l0[size_t(i)]) * (a - l0[size_t(i)]) + (c - r0[size_t(i)]) * (c - r0[size_t(i)]); }
        }
        if (fails > 5) return 0;
    }
    if (diff) *diff = d;
    return e;
}

int main() {
    for (int t = 0; t < kInsCount; ++t) {
        if (t == kInsRetired) continue;
        double d = 0;
        const double e = run(t, 0.5f, &d);
        CHECK(e > 1.0, "%s: silent", insertDef(t).name);
        if (t == kInsOff) CHECK(d == 0, "OFF changes the signal");
        else if (!insertDynamics(t)) CHECK(d > 0.01 * e, "%s: no audible change (%g of %g)", insertDef(t).name, d, e);
        for (int p = 0; p < 4; ++p)
            if (*insertDef(t).param[p]) CHECK(!insertText(t, p, insertDef(t).preset[p]).empty(), "%s: no text", insertDef(t).name);
    }
    for (int t = kInsVariMu; t < kInsCount; ++t) {
        const double loud = run(t, 1.f, nullptr), quiet = run(t, 0.01f, nullptr);
        const double gl = loud / run(kInsOff, 1.f, nullptr), gq = quiet / run(kInsOff, 0.01f, nullptr);
        std::printf("  %s: power gain loud %.3f, quiet %.3f\n", insertDef(t).name, gl, gq);
        // (BUTTERCOMP2 settles over seconds, as the plugin: in these 2 s it has just begun)
        CHECK(gl < (t == kInsButter ? 0.8 : 0.5) * gq, "%s: loud %g, quiet %g (power gains)", insertDef(t).name, gl, gq);
    }
    CHECK(insertStep(kInsP800 + 3, 1) == kInsVariMu && insertStep(kInsVariMu, -1) == kInsP800 + 3, "step over the retired");
    CHECK(insertText(kInsOpto, 1, 42) == "+0.0 DB" && insertText(kInsOpto, 2, 64) == "LIMIT", "opto texts");
    CHECK(insertValid(kInsRetired) == kInsOff && insertValid(99) == kInsOff, "retired = OFF");
    {   // VARIMU OUTPUT: 127 louder than 64 (the boost), 64 as the plugin at 1
        InsertFx a(44100.f, 256), b(44100.f, 256);
        int p[4] = {64, 64, 64, 0};
        a.set(kInsVariMu, p);
        p[2] = 127;
        b.set(kInsVariMu, p);
        std::vector<float> l(64), r(64), l2(64), r2(64);
        double ea = 0, eb = 0;
        for (int k = 0; k < 400; ++k) {
            for (int i = 0; i < 64; ++i) l[size_t(i)] = r[size_t(i)] = l2[size_t(i)] = r2[size_t(i)] = 0.3f * std::sin(0.05f * float(k * 64 + i));
            a.process(l.data(), r.data(), 64);
            b.process(l2.data(), r2.data(), 64);
            if (k > 100) for (int i = 0; i < 64; ++i) { ea += double(l[size_t(i)]) * double(l[size_t(i)]); eb += double(l2[size_t(i)]) * double(l2[size_t(i)]); }
        }
        CHECK(eb > 3.5 * ea, "varimu boost %g %g", eb, ea);
    }
    CHECK(insertText(kInsButter, 1, 64) == "+0.0 DB", "butter unity %s", insertText(kInsButter, 1, 64).c_str());
    CHECK(insertText(kInsVariMu, 2, 0) == "-INF DB", "varimu off %s", insertText(kInsVariMu, 2, 0).c_str());
    {   // MIX 0: after its glide, the dry signal
        InsertFx f(44100.f, 256);
        f.set(kInsP800 + 2, insertDef(kInsP800 + 2).preset, 0);
        std::vector<float> l(64), r(64);
        double d = 0;
        for (int b = 0; b < 50; ++b) {
            for (int i = 0; i < 64; ++i) l[size_t(i)] = r[size_t(i)] = std::sin(0.05f * float(b * 64 + i));
            std::vector<float> l0 = l;
            f.process(l.data(), r.data(), 64);
            if (b > 2) for (int i = 0; i < 64; ++i) d += std::fabs(l[size_t(i)] - l0[size_t(i)]);
        }
        CHECK(d < 1e-3, "MIX 0 not dry (%g)", d);
    }
    std::printf(fails ? "test_insert: %d failed\n" : "test_insert: ok\n", fails);
    return fails ? 1 : 0;
}
