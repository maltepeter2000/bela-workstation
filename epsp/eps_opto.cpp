// eps_opto: an opto leveller in the manner of the LA-2A, see eps_opto.h.
#include "eps_opto.h"

#include <algorithm>
#include <cmath>

namespace eps {

namespace {
double onePole(double seconds, double sr) { return 1.0 - std::exp(-1.0 / (seconds * sr)); }
constexpr double kPi = 3.14159265358979323846;
}  // namespace

void OptoLeveler::coefficients(double sr) {
    sr_ = sr;
    aSplit_ = 1.0 - std::exp(-2.0 * kPi * 1500.0 / sr);
    aPanUp_ = onePole(0.001, sr);
    aPanDn_ = onePole(0.005, sr);
    aFastUp_ = onePole(0.010, sr);
    aFastDn_ = onePole(0.060, sr);
    aMemUp_ = onePole(0.4, sr);
    aHist_ = onePole(3.0, sr);
    aDc_ = 1.0 - std::exp(-2.0 * kPi * 8.0 / sr);
}

void OptoLeveler::reset() {
    const double p = peak, gd = gainDb, e = emphasis;
    const bool li = limit;
    *this = OptoLeveler();
    peak = p; gainDb = gd; limit = li; emphasis = e;
}

void OptoLeveler::process(float *l, float *r, int n, double sampleRate) {
    if (sampleRate != sr_) coefficients(sampleRate);
    const double drive = std::pow(10.0, (std::clamp(peak, 0.0, 1.0) * 50.0 - 10.0) / 20.0);
    const double makeup = std::pow(10.0, gainDb / 20.0);
    const double hiGain = 3.0 * std::clamp(emphasis, 0.0, 1.0);   // the highs up to +12 dB
    for (int i = 0; i < n; ++i) {
        // the cell (last sample's gain), the detector behind it
        const double yl = double(l[i]) * g_, yr = double(r[i]) * g_;
        lpL_ += (yl - lpL_) * aSplit_;
        lpR_ += (yr - lpR_) * aSplit_;
        const double dl = yl + hiGain * (yl - lpL_), dr = yr + hiGain * (yr - lpR_);
        const double d0 = std::max(std::fabs(dl), std::fabs(dr)) * drive;
        const double det = d0 * d0 / (d0 + 0.5);    // the panel lights from a soft knee on
        // the panel, the photoresistor: fast part and memory
        panel_ += (det - panel_) * (det > panel_ ? aPanUp_ : aPanDn_);
        fast_ += (panel_ - fast_) * (panel_ > fast_ ? aFastUp_ : aFastDn_);
        hist_ += (std::min(panel_, 1.0) - hist_) * aHist_;              // how hard it was lit lately
        if (panel_ > mem_) mem_ += (panel_ - mem_) * aMemUp_;
        else mem_ -= mem_ / ((0.5 + 4.5 * hist_) * sr_);               // 0.5 .. 5 s
        const double c = 0.65 * fast_ + 0.35 * mem_;
        const double q = (1.0 + c) * (1.0 + c);     // in the loop: 1/(1+c)^2 levels about 3:1,
        g_ = 1.0 / (limit ? q * q * q : q);          // 1/(1+c)^6 (LIMIT) about 7:1
        // GAIN, the tube: second harmonic, DC out, the peaks rounded
        double ol = yl * makeup, orr = yr * makeup;
        ol += 0.06 * ol * ol;
        orr += 0.06 * orr * orr;
        dcL_ += (ol - dcL_) * aDc_;
        dcR_ += (orr - dcR_) * aDc_;
        ol -= dcL_;
        orr -= dcR_;
        l[i] = float(ol / (1.0 + 0.1 * std::fabs(ol)));
        r[i] = float(orr / (1.0 + 0.1 * std::fabs(orr)));
    }
}

}  // namespace eps
