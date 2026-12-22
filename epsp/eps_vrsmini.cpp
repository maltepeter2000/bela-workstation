// eps_vrsmini — the minimal VRS 23 in C++ (see eps_vrsmini.h): vrsm-delay~ / vrsm-rev~ and their
// parts vm-tap, vm-wr, vm-sat, rebuilt object by object.
#include "eps_vrsmini.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace eps {

namespace {
constexpr float kLineMs = 1500.f;                    // delwrite~ ... 1500
}

void VrsMini::Ramp::to(float t, float ms, float sr) {
    target = t;
    left = std::max(1, int(ms * sr / 1000.f));
    step = (target - v) / float(left);
}

VrsMini::VrsMini(Mode m, float sampleRate) : mode_(m), sr_(sampleRate) {
    const size_t n = size_t(kLineMs * sr_ / 1000.f) + 8;
    for (Line *L : {&l1_, &l2_}) {
        L->a.assign(n, 0.f);
        L->f.assign(n, 1.f);
    }
    // vm-tap: d' = (f/fd - 1) * -1000/sr + target * eps, then rpole~ 1-eps (a slow pull, 0.5 s)
    dms_ = -1000.0 / sr_;
    eps_ = 1.0 / (0.5 * sr_);
    pull_ = 1.0 - eps_;
    if (m == Echo) {
        l1_.ticks = 7680;
        message("ctl 0 80"); message("ctl 1 50"); message("ctl 2 90"); message("ctl 3 100");
    } else {
        l1_.ticks = 768;                             // upper line, 1 chip
        l2_.ticks = 3840;                            // lower line, 5 chips
        message("ctl 0 90"); message("ctl 1 60"); message("ctl 2 90"); message("ctl 3 100");
    }
    for (Ramp *r : {&clk1_, &clk2_, &regen_, &ret_}) { r->v = r->target; r->left = 0; }
    l1_.d = l1_.ticks * 1000.0 / std::max(1.f, clk1_.v);
    l2_.d = l2_.ticks * 1000.0 / std::max(1.f, clk2_.v);
    std::fill(l1_.f.begin(), l1_.f.end(), clk1_.v);
    std::fill(l2_.f.begin(), l2_.f.end(), clk2_.v);
}

float VrsMini::k(float hz) const { return std::clamp(hz * 2.f * float(M_PI) / sr_, 0.f, 1.f); }   // lop~

// vm-sat: x + 0.1 clipped to +-1.2, x - 0.2315 x^3, minus the offset
float VrsMini::sat(float x) {
    const float c = std::clamp(x + 0.1f, -1.2f, 1.2f);
    return c - 0.2315f * c * c * c - 0.0998f;
}

void VrsMini::message(const std::string &msg) {
    std::istringstream is(msg);
    std::string w;
    is >> w;
    float v = 0;
    if (w == "dry") { if (is >> v) dry_ = std::clamp(v, 0.f, 127.f) / 127.f; return; }
    if (w != "ctl") return;
    int c = -1;
    if (!(is >> c >> v)) return;
    const float x = std::clamp(v, 0.f, 127.f) / 127.f;
    if (mode_ == Echo) {
        switch (c) {
            case 0: clk1_.to(7680000.f / (20.f * std::pow(20.f, x)), 60.f, sr_); break;
            case 1: regen_.to(0.95f * (1.f - (1.f - x) * (1.f - x)), 30.f, sr_); break;
            case 2: tone_ = 400.f * std::pow(20.f, x); break;
            case 3: ret_.to(x, 30.f, sr_); break;
            default: break;
        }
    } else {
        switch (c) {
            case 0:
                clk1_.to(19000.f * std::pow(4.f, 1.f - x), 60.f, sr_);
                clk2_.to(30750.f * std::pow(4.f, 1.f - x), 60.f, sr_);
                break;
            case 1: regen_.to(0.82f * 0.66f * (1.f - (1.f - x) * (1.f - x)), 30.f, sr_); break;
            case 2: tone_ = 400.f * std::pow(20.f, x); break;
            case 3: ret_.to(x, 30.f, sr_); break;
            default: break;
        }
    }
}

// vm-tap: the delay follows the clock as in a bucket brigade (what went in at clock fd comes
// out ticks periods later at the clock f now), pulled slowly towards ticks / f
float VrsMini::tap(Line &L, float clock) {
    const int n = int(L.a.size());
    auto at = [&](const std::vector<float> &b, double ms) {   // delread4~: 4-point interpolation
        const double s = std::clamp(ms, 0.0, double(kLineMs)) * sr_ / 1000.0 + 1.0;   // (one sample: Pd's delread)
        const int i = int(s);
        const float t = float(s - i);
        auto g = [&](int j) { return b[size_t(((L.w - j) % n + n) % n)]; };
        const float a = g(i - 1), b0 = g(i), c = g(i + 1), d = g(i + 2);
        const float cminusb = c - b0;
        return b0 + t * (cminusb - 0.1666667f * (1.f - t) * ((d - a - 3.f * cminusb) * t + (d + 2.f * a - 3.f * b0)));
    };
    const float f = std::max(clock, 1.f);
    const float fd = std::max(at(L.f, L.d), 1.f);
    const double in = (f / fd - 1.0) * dms_ + (L.ticks * 1000.0 / f) * eps_;
    L.d = std::clamp(in + pull_ * L.d, 0.0, 1400.0);
    return at(L.a, L.d);
}

void VrsMini::write(Line &L, float x, float clock) {
    L.w = (L.w + 1) % int(L.a.size());
    L.a[size_t(L.w)] = x;
    L.f[size_t(L.w)] = clock;
}

void VrsMini::process(const float *inL, const float *inR, float *outL, float *outR, int n) {
    const float kRec = k(7000.f), kAa = k(6500.f), kTone = k(tone_);
    for (int i = 0; i < n; ++i) {
        const float in = 0.5f * (inL[i] + inR[i]);
        const float c1 = clk1_.next(), g = regen_.next(), r = ret_.next();
        if (mode_ == Echo) {
            const float A = lop(rec1_, tap(l1_, c1), kRec);
            write(l1_, lop(aa1_, sat(in - g * A), kAa), c1);
            const float o = lop(tn1_, A * r, kTone);
            outL[i] = o + dry_ * inL[i];
            outR[i] = o + dry_ * inR[i];
        } else {
            const float c2 = clk2_.next();
            const float A1 = lop(rec1_, tap(l1_, c1), kRec);
            const float A2 = lop(rec2_, tap(l2_, c2), kRec);
            write(l1_, lop(aa1_, sat(in - g * A1 + g * A2), kAa), c1);
            write(l2_, lop(aa2_, sat(-A1 - g * A2), kAa), c2);
            outL[i] = lop(tn2_, A2 * r, kTone) + dry_ * inL[i];
            outR[i] = lop(tn1_, A1 * r, kTone) + dry_ * inR[i];
        }
    }
}

}  // namespace eps
