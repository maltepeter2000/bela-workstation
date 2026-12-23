// eps_airwin: VariMu and ButterComp2 of Airwindows, see eps_airwin.h (MIT, Chris Johnson).
#include "eps_airwin.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace eps {

namespace {

// the plugins' denormal guard: a tiny hiss from a counter (1e-16 at most), taken out again when
// the sample is digital black
// (the plugins' int products overflow: wrapped here as two's complement, as they run there)
inline int sq32(int v) { return int(std::uint32_t(v) * std::uint32_t(v)); }

inline double air(int &src, double x) {
    src = src % 1700021;
    src++;
    int residue = sq32(src);
    residue = sq32(residue % 170003);
    residue = sq32(residue % 17011);
    residue = sq32(residue % 1709);
    residue = sq32(residue % 173);
    residue = residue % 17;
    const double a = double(residue) * 0.00000001 * 0.00000001;
    x += a;
    if (x < 1.2e-38 && -x < 1.2e-38) x -= a;
    return x;
}

// one channel of VariMu: the coefficient of the A or B set (flip) follows the squared sample
inline void muStep(double sq, double threshold, double release, double fastest, double &speed,
                   double &coef) {
    if (std::fabs(sq) > threshold) {
        const double vary = threshold / std::fabs(sq);
        const double attack = std::sqrt(std::fabs(speed));
        coef = coef * (attack - 1.0);
        coef += vary < threshold ? threshold : vary;
        coef /= attack;
    } else {
        coef = coef * ((speed * speed) - 1.0);
        coef += 1.0;
        coef /= speed * speed;
    }
    const double nspeed = speed * (speed - 1) + std::fabs(sq * release) + fastest;
    speed = nspeed / speed;
}

// one channel of ButterComp2: the four bipolar compressors
struct Butter {
    double &Apos, &Aneg, &Bpos, &Bneg, &tpos, &tneg;
    double step(double x, double divisor, double remainder, bool flip) const {
        double inpos = x + 1.0;
        if (inpos < 0.0) inpos = 0.0;
        double outpos = inpos / 2.0;
        if (outpos > 1.0) outpos = 1.0;
        inpos *= inpos;
        tpos = tpos * divisor + inpos * remainder;
        const double calcpos = std::pow(1.0 / tpos, 2);
        double inneg = -x + 1.0;
        if (inneg < 0.0) inneg = 0.0;
        double outneg = inneg / 2.0;
        if (outneg > 1.0) outneg = 1.0;
        inneg *= inneg;
        tneg = tneg * divisor + inneg * remainder;
        const double calcneg = std::pow(1.0 / tneg, 2);
        // each of the four moves only when active and in its flip
        if (x > 0) {
            double &c = flip ? Apos : Bpos;
            c = c * divisor + calcpos * remainder;
        } else {
            double &c = flip ? Aneg : Bneg;
            c = c * divisor + calcneg * remainder;
        }
        return flip ? Apos * outpos + Aneg * outneg : Bpos * outpos + Bneg * outneg;
    }
};

}  // namespace

void AwVariMu::reset() {
    const double a = A, b = B, c = C;
    *this = AwVariMu();
    A = a; B = b; C = c;
}

void AwVariMu::process(float *l, float *r, int n, double sampleRate) {
    const double overallscale = 2.0 / 44100.0 * sampleRate;
    const double threshold = 1.001 - (1.0 - std::pow(1.0 - A, 3));
    double makeup = std::sqrt(1.0 / threshold);
    makeup = (makeup + std::sqrt(makeup)) / 2.0;
    makeup = std::sqrt(makeup);
    const double outGain = std::sqrt(makeup);
    const double release = std::pow(1.15 - B, 5) * 32768.0 / overallscale;
    const double fastest = std::sqrt(release);
    const double output = outGain * std::min(C, 1.0);   // the plugin's stage (C <= 1) ...
    const double boost = std::max(C, 1.0);               // ... then above it, the boost
    for (int i = 0; i < n; ++i) {
        double xl = air(noiseL, double(l[i]));
        double xr = air(noiseR, double(r[i]));
        const double sql = std::fabs(xl) > std::fabs(previousL) ? previousL * previousL : xl * xl;
        previousL = xl;
        xl *= makeup;
        const double sqr = std::fabs(xr) > std::fabs(previousR) ? previousR * previousR : xr * xr;
        previousR = xr;
        xr *= makeup;
        if (flip) {
            muStep(sql, threshold, release, fastest, muSpeedAL, muCoefficientAL);
            muStep(sqr, threshold, release, fastest, muSpeedAR, muCoefficientAR);
            xl *= (muCoefficientAL + muCoefficientAL * muCoefficientAL) / 2.0;
            xr *= (muCoefficientAR + muCoefficientAR * muCoefficientAR) / 2.0;
        } else {
            muStep(sql, threshold, release, fastest, muSpeedBL, muCoefficientBL);
            muStep(sqr, threshold, release, fastest, muSpeedBR, muCoefficientBR);
            xl *= (muCoefficientBL + muCoefficientBL * muCoefficientBL) / 2.0;
            xr *= (muCoefficientBR + muCoefficientBR * muCoefficientBR) / 2.0;
        }
        flip = !flip;
        if (output < 1.0) {                         // (as the original: its stage only cuts)
            xl *= output;
            xr *= output;
        }
        xl *= boost;
        xr *= boost;
        l[i] = float(xl);
        r[i] = float(xr);
    }
}

void AwButterComp2::reset() {
    const double a = A, b = B;
    *this = AwButterComp2();
    A = a; B = b;
}

void AwButterComp2::process(float *l, float *r, int n, double sampleRate) {
    const double overallscale = sampleRate / 44100.0;
    const double inputgain = std::pow(10.0, (A * 14.0) / 20.0);
    const double compfactor = 0.012 * (A / 135.0);
    const double output = B * 2.0;
    const double outputgain = (inputgain - 1.0) / 1.5 + 1.0;
    const Butter bl{controlAposL, controlAnegL, controlBposL, controlBnegL, targetposL, targetnegL};
    const Butter br{controlAposR, controlAnegR, controlBposR, controlBnegR, targetposR, targetnegR};
    for (int i = 0; i < n; ++i) {
        double xl = air(noiseL, double(l[i])) * inputgain;
        double xr = air(noiseR, double(r[i])) * inputgain;
        // the release slows while the output is hot
        double dl = compfactor / (1.0 + std::fabs(lastOutputL)) / overallscale;
        double dr = compfactor / (1.0 + std::fabs(lastOutputR)) / overallscale;
        xl *= bl.step(xl, 1.0 - dl, dl, flip);
        xr *= br.step(xr, 1.0 - dr, dr, flip);
        xl /= outputgain;
        xr /= outputgain;
        if (output != 1.0) {
            xl *= output;
            xr *= output;
        }
        lastOutputL = xl;
        lastOutputR = xr;
        flip = !flip;
        l[i] = float(xl);
        r[i] = float(xr);
    }
}

}  // namespace eps
