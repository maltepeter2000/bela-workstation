// eps_insert: the insert effects of a track, see eps_insert.h.
#include "eps_insert.h"
#include "eps_airwin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

// the engines' headers: in the Bela project their copies under plug/ (dist_native.py), in the
// repository beside the instruments (the juno macros as eps_plug_juno_fx.cpp: one class layout)
#define JUNO_HOST_BUILD 1
#ifndef JUNO_OVERSAMPLE
#define JUNO_OVERSAMPLE 2
#endif
#pragma GCC diagnostic push                         // (the libraries' own warnings are not ours)
#pragma GCC diagnostic ignored "-Wunused-parameter"
#if __has_include("plug/instruments/d50/pd/engine/d5_engine/d5_effects.h")
#include "plug/instruments/d50/pd/engine/d5_engine/d5_effects.h"
#include "plug/instruments/juno/pd/engine/juno/juno_fx.h"
#include "plug/effects/sverb/third_party/signalsmith/signalsmith-basics/dynamics.h"
#else
#include "../../../d50/pd/engine/d5_engine/d5_effects.h"
#include "../../../juno/pd/engine/juno/juno_fx.h"
#include "../../../../effects/sverb/third_party/signalsmith/signalsmith-basics/dynamics.h"
#endif
#pragma GCC diagnostic pop

namespace eps {

namespace {

// presets in 0..127. D-50: rate, depth and balance at the panel's 50. Juno: the board as it is
// (mix 127 = the line 1.205 times the direct signal), no hiss, the Juno-60. Poly-800: the delay
// presets of poly800~ (flanger 0 11 8 31 15, chorus1 20 0 24 21 12, chorus2 24 0 14 26 12, in
// Poly-800 II steps: time, feedback, mod rate, mod depth, level) on the 0..127 knobs.
// COMP: threshold -20 dB, 2:1, attack 20 ms, release 150 ms (Basics' defaults), auto gain on.
// VARIMU: speed and output as the plugin (0.5, 1), intensity halfway (the plugin starts at 0,
// doing nothing). BUTTERCOMP2: compress halfway, output unity (the plugin's 0.5).
const InsertDef kDefs[kInsCount] = {
    {"OFF", {"", "", "", ""}, {0, 0, 0, 0}},
    {"D50 CHORUS 1", {"RATE", "DEPTH", "BALANCE", ""}, {64, 64, 64, 0}},
    {"D50 CHORUS 2", {"RATE", "DEPTH", "BALANCE", ""}, {64, 64, 64, 0}},
    {"D50 FLANGER 1", {"RATE", "DEPTH", "BALANCE", ""}, {40, 80, 64, 0}},
    {"D50 FLANGER 2", {"RATE", "DEPTH", "BALANCE", ""}, {40, 80, 64, 0}},
    {"D50 FB CHORUS", {"RATE", "DEPTH", "BALANCE", ""}, {64, 64, 64, 0}},
    {"D50 TREMOLO", {"RATE", "DEPTH", "BALANCE", ""}, {64, 64, 127, 0}},
    {"D50 CHO TREM", {"RATE", "DEPTH", "BALANCE", ""}, {64, 64, 64, 0}},
    {"D50 DIMENSION", {"RATE", "DEPTH", "BALANCE", ""}, {64, 64, 64, 0}},
    {"JUNO I", {"MIX", "HISS", "MODEL", ""}, {127, 0, 0, 0}},
    {"JUNO II", {"MIX", "HISS", "MODEL", ""}, {127, 0, 0, 0}},
    {"JUNO I+II", {"MIX", "HISS", "MODEL", ""}, {127, 0, 0, 0}},
    {"P800 CHORUS 1", {"RATE", "DEPTH", "RESONANCE", "LEVEL"}, {98, 86, 0, 102}},
    {"P800 CHORUS 2", {"RATE", "DEPTH", "RESONANCE", "LEVEL"}, {57, 107, 0, 102}},
    {"P800 FLANGER", {"RATE", "DEPTH", "RESONANCE", "LEVEL"}, {33, 127, 69, 127}},
    {"P800 PHASER", {"RATE", "DEPTH", "RESONANCE", "LEVEL"}, {41, 100, 64, 127}},
    {"COMP", {"THRESHOLD", "RATIO", "ATTACK", "RELEASE"}, {64, 42, 97, 101}},
    {"VARIMU", {"INTENSITY", "SPEED", "OUTPUT", ""}, {64, 64, 127, 0}},
    {"BUTTERCOMP2", {"COMPRESS", "OUTPUT", "", ""}, {64, 64, 0, 0}},
};

float u(int v) { return float(std::clamp(v, 0, 127)) / 127.f; }

// Poly-800 II units from the knobs
float p8Rate(int v) { return u(v) * 31.f; }         // MOD FREQ 0..31
float p8Depth(int v) { return u(v) * 31.f; }        // MOD INTENSITY 0..31
float p8Level(int v) { return u(v) * 15.f; }        // EFFECT LEVEL 0..15 (15 = as loud as dry)
float p8Fb(int v) { return u(v) * 0.95f; }          // RESONANCE: loop gain (the original: 0.70 at 15)
// the DDL's curves (poly800_core.c, measured on a Poly-800 II)
constexpr float kDdlT0 = 4.24f, kDdlMf0 = 0.05f, kDdlLp = 7000.f;
float p8Hz(float mf) { return kDdlMf0 * std::exp2(6.644f * mf / 31.f); }
float p8Swing(float mi) {                           // the time swings 1:5 at 31
    return mi <= 0.f ? 0.f : (std::exp2((mi - 31.f) * 0.33219f) - 0.000794f) * (1.f / 0.999206f);
}
constexpr int kP8Time[3] = {20, 24, 0};             // CHORUS 1, CHORUS 2, FLANGER (time step 0..99)

float compDb(int v) { return -40.f + 40.f * u(v); }
float compRatio(int v) { const float x = u(v); return 1.f + 9.f * x * x; }   // 1:1 .. 10:1
float compAttack(int v) { return std::pow(50.f, u(v)); }                     // 1 .. 50 ms
float compRelease(int v) { return 20.f * std::pow(12.5f, u(v)); }           // 20 .. 250 ms
double butterOut(int v) { return double(std::clamp(v, 0, 127)) / 128.0; }   // 64 = the plugin's 0.5

}  // namespace

const InsertDef &insertDef(int type) { return kDefs[std::clamp(type, 0, kInsCount - 1)]; }

std::string insertText(int type, int param, int value) {
    char b[24];
    type = std::clamp(type, 0, kInsCount - 1);
    if (type >= kInsD50 && type < kInsJuno) {
        if (param == 0) std::snprintf(b, sizeof b, "%.1f HZ", d5::Chorus<>::rate_hz(u(value)));
        else std::snprintf(b, sizeof b, "%d", int(std::lround(u(value) * 100.f)));   // panel 0..100
    } else if (type >= kInsJuno && type < kInsP800) {
        if (param == 2) return value < 64 ? "JUNO-60" : "JUNO-106";
        std::snprintf(b, sizeof b, "%d", value);
    } else if (type >= kInsP800 && type < kInsComp) {
        if (param == 0) std::snprintf(b, sizeof b, "%.2f HZ", p8Hz(p8Rate(value)));
        else if (param == 1) std::snprintf(b, sizeof b, "%d", int(std::lround(p8Depth(value))));
        else if (param == 2) std::snprintf(b, sizeof b, "%d %%", int(std::lround(p8Fb(value) * 100.f)));
        else std::snprintf(b, sizeof b, "%d", int(std::lround(p8Level(value))));
    } else if (type == kInsComp) {
        if (param == 0) std::snprintf(b, sizeof b, "%.0f DB", compDb(value));
        else if (param == 1) std::snprintf(b, sizeof b, "%.1f:1", compRatio(value));
        else if (param == 2) std::snprintf(b, sizeof b, "%.0f MS", compAttack(value));
        else std::snprintf(b, sizeof b, "%.0f MS", compRelease(value));
    } else if (type == kInsVariMu && param < 2) {
        std::snprintf(b, sizeof b, "%d %%", int(std::lround(u(value) * 100.f)));
    } else if (type == kInsVariMu || type == kInsButter) {
        const double g = type == kInsVariMu ? double(u(value)) : 2.0 * butterOut(value);
        if (type == kInsButter && param == 0) std::snprintf(b, sizeof b, "%d %%", int(std::lround(u(value) * 100.f)));
        else if (g <= 0.0) return "-INF DB";
        else std::snprintf(b, sizeof b, "%+.1f DB", 20.0 * std::log10(g));
    } else return "-";
    return b;
}

// ---- the Poly-800 II delay line (poly800_core.c, BSD-3-Clause, same author) and the phaser ----

namespace {

struct P800 {
    static constexpr unsigned kLen = 1u << 13;      // > 80 ms at 96 kHz
    float buf[kLen] = {};
    unsigned w = 0;
    float ph = 0.f, lp[2] = {0.f, 0.f}, lpg = 0.f, fs = 44100.f, wet = 0.f;
    // phaser: six first-order allpasses per side, the right a quarter turn behind
    float ap[2][6] = {}, fb[2] = {0.f, 0.f}, coef[2] = {0.f, 0.f};
    int cnt = 0;
    void init(float sr) {
        fs = sr;
        const float g = std::tan(3.14159265f * kDdlLp / fs);
        lpg = g / (1.f + g);
        clear();
    }
    void clear() {
        std::memset(buf, 0, sizeof buf);
        std::memset(ap, 0, sizeof ap);
        w = 0; ph = 0.f; lp[0] = lp[1] = 0.f; wet = 0.f; fb[0] = fb[1] = 0.f; cnt = 0;
    }
    float tri(float p) const { return 4.f * std::fabs(p - 0.5f) - 1.f; }   // -1..1
    void ddl(int which, const int p[4], float *l, float *r, int n) {
        const float ms0 = kDdlT0 * std::exp2(8.f * float(kP8Time[which]) / 99.f);
        const float inc = p8Hz(p8Rate(p[0])) / fs, g = p8Swing(p8Depth(p[1]));
        const float k = p8Fb(p[2]), lev = p8Level(p[3]) / 15.f;
        for (int i = 0; i < n; ++i) {
            ph += inc;
            if (ph >= 1.f) ph -= 1.f;
            float d = ms0 * std::exp2(1.161f * g * tri(ph)) * 0.001f * fs;
            d = std::clamp(d, 1.f, float(kLen - 4));
            const float rp = float(w) - d;
            const int i0 = int(std::floor(rp));
            const float fr = rp - float(i0);
            const float ym1 = buf[unsigned(i0 - 1) & (kLen - 1)], y0 = buf[unsigned(i0) & (kLen - 1)];
            const float y1 = buf[unsigned(i0 + 1) & (kLen - 1)], y2 = buf[unsigned(i0 + 2) & (kLen - 1)];
            const float c1 = 0.5f * (y1 - ym1), c2 = ym1 - 2.5f * y0 + 2.f * y1 - 0.5f * y2;
            const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
            wet = ((c3 * fr + c2) * fr + c1) * fr + y0;
            float in = 0.5f * (l[i] + r[i]) + wet * k;
            for (int q = 0; q < 2; ++q) {           // the band limit of the DDL, two poles
                const float v = (in - lp[q]) * lpg, y = v + lp[q];
                lp[q] = y + v;
                in = y;
            }
            buf[w & (kLen - 1)] = in;
            w = (w + 1) & (kLen - 1);
            l[i] += wet * lev;                      // measured: L = dry + echo, R = dry - echo
            r[i] -= wet * lev;
        }
    }
    void phaser(const int p[4], float *l, float *r, int n) {
        const float inc = p8Hz(p8Rate(p[0])) / fs, depth = u(p[1]);
        const float k = u(p[2]) * 0.9f, lev = p8Level(p[3]) / 15.f;
        for (int i = 0; i < n; ++i) {
            ph += inc;
            if (ph >= 1.f) ph -= 1.f;
            if ((cnt++ & 15) == 0)                  // the sweep: 160 Hz up to 5.5 octaves (depth)
                for (int s = 0; s < 2; ++s) {
                    float q = ph + 0.25f * float(s);
                    if (q >= 1.f) q -= 1.f;
                    const float f = 160.f * std::exp2(5.5f * depth * 0.5f * (tri(q) + 1.f));
                    const float t = std::tan(3.14159265f * std::min(f, 0.45f * fs) / fs);
                    coef[s] = (t - 1.f) / (t + 1.f);
                }
            const float x = 0.5f * (l[i] + r[i]);
            for (int s = 0; s < 2; ++s) {
                float y = x + fb[s] * k;
                for (int a = 0; a < 6; ++a) {       // y = c x + x[-1] - c y[-1], state z = x - c y
                    const float o = coef[s] * y + ap[s][a];
                    ap[s][a] = y - coef[s] * o;
                    y = o;
                }
                fb[s] = y;
                (s ? r : l)[i] += y * lev;
            }
        }
    }
};

}  // namespace

struct InsertFx::Impl {
    float sr;
    int maxBlock;
    int type = kInsOff;
    int p[4] = {-1, -1, -1, -1};
    float mix = 1.f, mixWas = 1.f;
    d5::Chorus<2048> d50;
    JunoChorus juno;
    P800 p8;
    signalsmith::basics::DynamicsFloat comp;
    AwVariMu varimu;
    AwButterComp2 butter;
    std::vector<float> a, b;                        // the juno's copy of the pair
    std::vector<float> da, db;                      // the dry pair (MIX below 127)
    Impl(float s, int mb) : sr(s), maxBlock(mb), a(size_t(mb)), b(size_t(mb)), da(size_t(mb)), db(size_t(mb)) {
        d50.configure(d5::ChorusSpec{}, sr);
        juno.init(sr);
        p8.init(sr);
        comp.configure(double(sr), size_t(mb), 2);
        comp.expander.ratio = 1;
        comp.gate.limitDb = -200;
        comp.compressor.autoGain = 1;
        comp.mix = 1;
    }
    void start() {
        if (type >= kInsD50 && type < kInsJuno) {
            d50.configure(d5::ChorusSpec{type - kInsD50, u(p[0]), u(p[1]), u(p[2])}, sr);
        } else if (type >= kInsJuno && type < kInsP800) {
            juno.reset();
            juno.setMode(type - kInsJuno + 1);      // JUNO_CH_I .. JUNO_CH_III
        } else if (type >= kInsP800 && type < kInsComp) p8.clear();
        else if (type == kInsComp) comp.reset();
        else if (type == kInsVariMu) varimu.reset();
        else if (type == kInsButter) butter.reset();
    }
    void params() {
        if (type >= kInsD50 && type < kInsJuno) {
            d50.set_type(type - kInsD50);
            d50.set_rate(u(p[0]));
            d50.set_depth(u(p[1]));
            d50.set_balance(u(p[2]));
        } else if (type >= kInsJuno && type < kInsP800) {
            juno.setNoise(u(p[1]));
            juno.setModel106(p[2] >= 64);
        } else if (type == kInsComp) {
            comp.compressor.limitDb = compDb(p[0]);
            comp.compressor.invRatio = 1.f / compRatio(p[1]);
            comp.timing.attackMs = compAttack(p[2]);
            comp.timing.releaseMs = compRelease(p[3]);
        } else if (type == kInsVariMu) {
            varimu.A = u(p[0]);
            varimu.B = u(p[1]);
            varimu.C = u(p[2]);
        } else if (type == kInsButter) {
            butter.A = u(p[0]);
            butter.B = butterOut(p[1]);
        }
    }
};

InsertFx::InsertFx(float sampleRate, int maxBlock) : m_(new Impl(sampleRate, maxBlock)) {}
InsertFx::~InsertFx() = default;

void InsertFx::set(int type, const int p[4], int mix) {
    Impl &m = *m_;
    m.mix = float(std::clamp(mix, 0, 127)) / 127.f;
    type = std::clamp(type, 0, kInsCount - 1);
    const bool fresh = type != m.type;
    const bool moved = fresh || !std::equal(p, p + 4, m.p);
    if (!moved) return;
    m.type = type;
    std::copy(p, p + 4, m.p);
    if (fresh) m.start();
    m.params();
}

void InsertFx::reset() {
    m_->start();
}

void InsertFx::process(float *l, float *r, int n) {
    Impl &m = *m_;
    if (m.type == kInsOff || n <= 0) return;
    if (m.mix >= 1.f && m.mixWas >= 1.f) { run(l, r, n); return; }
    for (int c0 = 0; c0 < n; c0 += m.maxBlock) {    // the dry kept, the share gliding to MIX
        const int k = std::min(n - c0, m.maxBlock);
        std::copy(l + c0, l + c0 + k, m.da.begin());
        std::copy(r + c0, r + c0 + k, m.db.begin());
        run(l + c0, r + c0, k);
        const float g0 = m.mixWas, dg = (m.mix - m.mixWas) / float(k);
        for (int i = 0; i < k; ++i) {
            const float g = g0 + dg * float(i + 1);
            l[c0 + i] = m.da[size_t(i)] + (l[c0 + i] - m.da[size_t(i)]) * g;
            r[c0 + i] = m.db[size_t(i)] + (r[c0 + i] - m.db[size_t(i)]) * g;
        }
        m.mixWas = m.mix;
    }
}

void InsertFx::run(float *l, float *r, int n) {
    Impl &m = *m_;
    const int t = m.type;
    if (t >= kInsD50 && t < kInsJuno) {
        // mono in (the sum of the pair), stereo out: the D-50's own mix of dry and wet; the
        // pair's stereo dry stays: what the chorus adds to its mono dry is added to it
        const float bal = 1.f - u(m.p[2]);
        for (int i = 0; i < n; ++i) {
            const float x = 0.5f * (l[i] + r[i]);
            float cl, cr;
            m.d50.process(x, cl, cr);
            l[i] = l[i] * bal + (cl - x * bal);
            r[i] = r[i] * bal + (cr - x * bal);
        }
    } else if (t >= kInsJuno && t < kInsP800) {
        for (int c0 = 0; c0 < n; c0 += m.maxBlock) {
            const int k = std::min(n - c0, m.maxBlock);
            for (int i = 0; i < k; ++i) m.a[size_t(i)] = m.b[size_t(i)] = 0.5f * (l[c0 + i] + r[c0 + i]);
            m.juno.process(m.a.data(), m.b.data(), k);
            const float mix = u(m.p[0]);
            for (int i = 0; i < k; ++i) {           // the board: direct + line; the line's share by MIX
                const float x = 0.5f * (l[c0 + i] + r[c0 + i]);
                l[c0 + i] += (m.a[size_t(i)] - x) * mix;
                r[c0 + i] += (m.b[size_t(i)] - x) * mix;
            }
        }
    } else if (t >= kInsP800 && t < kInsP800 + 3) m.p8.ddl(t - kInsP800, m.p, l, r, n);
    else if (t == kInsP800 + 3) m.p8.phaser(m.p, l, r, n);
    else if (t == kInsComp) {
        for (int c0 = 0; c0 < n; c0 += m.maxBlock) {
            const int k = std::min(n - c0, m.maxBlock);
            for (int i = 0; i < k; ++i) { m.a[size_t(i)] = l[c0 + i]; m.b[size_t(i)] = r[c0 + i]; }
            const float *in[2] = {m.a.data(), m.b.data()};
            float *out[2] = {l + c0, r + c0};
            m.comp.process(in, out, size_t(k));
        }
    } else if (t == kInsVariMu) m.varimu.process(l, r, n, double(m.sr));
    else if (t == kInsButter) m.butter.process(l, r, n, double(m.sr));
}

}  // namespace eps
