// syncussion_core.h -- the sound of syncussion~: a drum synthesizer after the Pearl Syncussion SY-1
// (1979), the same signal path as the ESP program SYNCUSSION for the
// EPS 16+ / ASR-10 effect chip (Peter; built from descriptions of the SY-1, not from its circuit),
// here in floating point for Pd and the native EPSP (Peter 2026-12-29).
//
// Two channels, each: two triangle oscillators (the second also as a sawtooth), noise, in six fixed
// connections (MODE A-F), a pitch sweep, a low-pass that follows the pitch and opens with the hit
// (WIDTH), and a decay. One LFO (triangle, square, sample and hold) for both.
//   A  one oscillator                     D  the second follows how hard the key is hit
//   B  the first bends the second (FM)    E  thin metal: B with a sawtooth and noise
//   C  both, two octaves apart            F  noise
// KEYS: SPLIT AT C4 (channel 1 below C4, channel 2 from C4), BOTH (every key hits both), TWO
// VOICES (the channels take turns, with the knobs of channel 1).
//
// The parameters are 0-127 (as the controller layer sends them: `n <name> <0-127>`); the numbers
// of the ESP program (its tables of times, octaves and modes) are kept. No Pd here.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace syncussion {

enum Param {
    kKeys, kMode1, kMode2, kTune1, kTune2, kDecay1, kDecay2, kWidth1, kWidth2, kSweep1, kSweep2,
    kSpeed1, kSpeed2, kLfo, kLfoRate, kLfoDepth1, kLfoDepth2, kSpread, kLevel1, kLevel2, kVolume, kParamCount
};

// name (the message), label (at most 10 characters), default; the values 0-127
struct ParamDef { const char *name, *label; int def; };
static const ParamDef kParams[kParamCount] = {
    {"keys", "KEYS", 0},          {"mode1", "MODE 1", 0},      {"mode2", "MODE 2", 3 * 128 / 6 + 10},
    {"tune1", "TUNE 1", 64},      {"tune2", "TUNE 2", 64},     {"decay1", "DECAY 1", 76},
    {"decay2", "DECAY 2", 74},    {"width1", "WIDTH 1", 50},   {"width2", "WIDTH 2", 60},
    {"sweep1", "SWEEP 1", 82},    {"sweep2", "SWEEP 2", 74},   {"speed1", "SPEED 1", 70},
    {"speed2", "SPEED 2", 60},    {"lfo", "LFO WAVE", 0},      {"lforate", "LFO RATE", 14},
    {"lfodepth1", "LFO DEPTH1", 0}, {"lfodepth2", "LFO DEPTH2", 0}, {"spread", "SPREAD", 60},
    {"level1", "LEVEL 1", 80},    {"level2", "LEVEL 2", 70},   {"volume", "VOLUME", 100},
};

// the choices of the switches, each a zone of 0-127 (value = zone * 128 / count + the middle)
inline int zone(int v, int n) { int z = v * n / 128; return z < 0 ? 0 : z >= n ? n - 1 : z; }
inline int zoneValue(int z, int n) { return z * 128 / n + 64 / n; }
static const char *const kKeyNames[3] = {"SPLIT AT C4", "BOTH", "TWO VOICES"};
static const char *const kModeNames[6] = {"A", "B", "C", "D", "E", "F"};
static const char *const kLfoNames[3] = {"TRI", "SQUARE", "S+H"};

// the presets: the variations of the ESP program, in its units (TUNE -48..48, SWEEP -64..63, the
// switches by their index), then into 0-127 by presetValues()
struct Preset {
    const char *name;
    int keys, mode1, mode2, tune1, tune2, decay1, decay2, width1, width2, sweep1, sweep2, speed1, speed2;
    int lfo, lforate, depth1, depth2, spread, level1, level2;
};
static const Preset kPresets[] = {
    {"DISCO TOMS", 0, 0, 3, 0, 12, 76, 74, 50, 60, 18, 10, 70, 60, 0, 14, 0, 0, 60, 80, 70},
    {"KICK AND NOISE", 0, 0, 5, -6, 12, 68, 54, 30, 127, 26, 0, 92, 64, 0, 14, 0, 0, 30, 90, 70},
    {"THIN METAL", 1, 1, 4, 0, 0, 66, 60, 90, 110, 0, -14, 60, 70, 1, 60, 40, 0, 70, 80, 70},
    {"LASER", 2, 0, 0, 12, 0, 78, 78, 70, 70, 44, 44, 58, 58, 2, 40, 60, 60, 90, 80, 80},
};
static const int kPresetCount = int(sizeof kPresets / sizeof kPresets[0]);

inline void presetValues(int i, int *v) {
    const Preset &p = kPresets[i < 0 ? 0 : i >= kPresetCount ? kPresetCount - 1 : i];
    v[kKeys] = zoneValue(p.keys, 3);
    v[kMode1] = zoneValue(p.mode1, 6);
    v[kMode2] = zoneValue(p.mode2, 6);
    v[kTune1] = p.tune1 + 64; v[kTune2] = p.tune2 + 64;
    v[kDecay1] = p.decay1; v[kDecay2] = p.decay2;
    v[kWidth1] = p.width1; v[kWidth2] = p.width2;
    v[kSweep1] = p.sweep1 + 64; v[kSweep2] = p.sweep2 + 64;
    v[kSpeed1] = p.speed1; v[kSpeed2] = p.speed2;
    v[kLfo] = zoneValue(p.lfo, 3);
    v[kLfoRate] = p.lforate;
    v[kLfoDepth1] = p.depth1; v[kLfoDepth2] = p.depth2;
    v[kSpread] = p.spread;
    v[kLevel1] = p.level1; v[kLevel2] = p.level2;
    v[kVolume] = 100;
}

// a parameter's value as text
inline std::string text(int p, int v) {
    char b[24];
    switch (p) {
        case kKeys: return kKeyNames[zone(v, 3)];
        case kMode1: case kMode2: return kModeNames[zone(v, 6)];
        case kLfo: return kLfoNames[zone(v, 3)];
        case kTune1: case kTune2: std::snprintf(b, sizeof b, "%+d", v - 64 < -48 ? -48 : v - 64 > 48 ? 48 : v - 64); return b;
        case kSweep1: case kSweep2: std::snprintf(b, sizeof b, "%+d", v - 64); return b;
        default: std::snprintf(b, sizeof b, "%d", v); return b;
    }
}

namespace detail {
// the ESP program's tables. Time constants 1.1 ms ... 8 s: what goes away per sample at its rate
// (29762 Hz), 2^21 = all
static const uint16_t kTimes[128] = {
    63090, 58884, 54955, 51285, 47857, 44656, 41666, 38875, 36269, 33837, 31566, 29446, 27468, 25622, 23900, 22292,
    20792, 19393, 18087, 16869, 15733, 14673, 13684, 12761, 11901, 11098, 10349, 9651, 9000, 8393, 7826, 7298,
    6805, 6346, 5917, 5518, 5145, 4798, 4473, 4171, 3889, 3627, 3382, 3153, 2940, 2741, 2556, 2383,
    2222, 2072, 1932, 1801, 1680, 1566, 1460, 1362, 1270, 1184, 1104, 1029, 960, 895, 834, 778,
    725, 676, 630, 588, 548, 511, 476, 444, 414, 386, 360, 336, 313, 292, 272, 254,
    237, 221, 206, 192, 179, 167, 155, 145, 135, 126, 117, 110, 102, 95, 89, 83,
    77, 72, 67, 63, 58, 54, 51, 47, 44, 41, 38, 36, 33, 31, 29, 27,
    25, 23, 22, 20, 19, 18, 17, 15, 14, 13, 13, 12, 11, 10, 9, 9};
// per mode: oscillator 1, 2, 2 as a sawtooth, noise; FM centre and depth; pitch of the second / 4,
// its fixed part (Q15)
static const int16_t kModes[6][8] = {
    {32767, 0, 0, 0, 16384, 0, 8192, 0},       {0, 32767, 0, 0, 20480, 12288, 11551, 0},
    {21000, 15000, 0, 0, 16384, 0, 32522, 0},  {13000, 21000, 0, 0, 16384, 0, 0, 6144},
    {0, 0, 13000, 9000, 20480, 14300, 13271, 0}, {0, 0, 0, 20000, 16384, 0, 8192, 0}};
constexpr double kEspRate = 29762.0;
inline double q15(int v) { return v / 32768.0; }
// the multiplier per sample of a time constant (index 0-127) at rate sr
inline double keep(int idx, double sr) {
    idx = idx < 0 ? 0 : idx > 127 ? 127 : idx;
    const double tau = 2097152.0 / (double(kTimes[idx]) * kEspRate);   // seconds
    return std::exp(-1.0 / (tau * sr));
}
}  // namespace detail

class Synth {
  public:
    void setRate(double sr) { sr_ = sr > 0 ? sr : 44100.0; }
    void set(int p, int v) {
        if (p < 0 || p >= kParamCount) return;
        v_[p] = v < 0 ? 0 : v > 127 ? 127 : v;
    }
    int get(int p) const { return v_[p]; }
    void reset() {
        for (Channel &c : ch_) c = Channel();
        lfoPh_ = 0;
    }
    void init() { for (int p = 0; p < kParamCount; ++p) v_[p] = kParams[p].def; }
    void preset(int i) { presetValues(i, v_); }
    void bend(float semis) { bend_ = semis; }
    void wheel(float w) { wheel_ = w; }                 // 0..1: opens both channels' WIDTH (+)

    void noteOn(int key, int vel) {
        if (vel <= 0) return;
        const int keys = zone(v_[kKeys], 3);
        if (keys == 0) hit(key < 60 ? 0 : 1, key < 60 ? 0 : 1, key, vel);
        else if (keys == 1) { hit(0, 0, key, vel); hit(1, 1, key, vel); }
        else { turn_ ^= 1; hit(turn_, 0, key, vel); }
    }

    // out: added into l / r
    void process(float *l, float *r, int n) {
        const int keys = zone(v_[kKeys], 3);
        const int lfoWave = zone(v_[kLfo], 3);
        const double lfoHz = 0.05 * std::pow(400.0, (v_[kLfoRate] - 1) / 126.0);   // 0.05 .. 20 Hz
        const double lfoInc = 2.0 * lfoHz / sr_;
        // levels: SPREAD moves channel 1 to the left, 2 to the right (as the ESP: l = own side, m = other)
        const double vol = (v_[kVolume] / 127.0) * (v_[kVolume] / 127.0) * 1.6;
        double lv[2], mv[2];
        for (int c = 0; c < 2; ++c) {
            const int lev = v_[c == 0 || keys == 2 ? kLevel1 : kLevel2];
            lv[c] = lev * 150.0 / 32768.0 * vol;
            mv[c] = lev * (127 - v_[kSpread]) * 19.0 / 16.0 / 32768.0 * vol;
        }
        for (int c = 0; c < 2; ++c) model(c, keys == 2 ? 0 : c);
        for (int i = 0; i < n; ++i) {
            lfoPh_ += lfoInc;
            if (lfoPh_ >= 1.0) lfoPh_ -= 2.0;
            const double tri = std::fabs(lfoPh_) - 0.5;   // -0.5 .. 0.5
            const double lfo = lfoWave == 0 ? tri * 2.0 : lfoWave == 1 ? (tri >= 0 ? 1.0 : -1.0) : 0.0;
            nz_ = nz_ * 1664525u + 1013904223u;
            const double noise = int32_t(nz_) / 2147483648.0;
            double o[2];
            for (int c = 0; c < 2; ++c) o[c] = tick(ch_[c], lfo, noise);
            l[i] += float(o[0] * lv[0] + o[1] * mv[1]);
            r[i] += float(o[0] * mv[0] + o[1] * lv[1]);
        }
    }

  private:
    struct Channel {
        // set at the hit
        double P = 0, keepE = 0.999, keepP = 0.999, ya = 1, yb = 0, D = 0, sh = 0;
        // set by model()
        double ga = 1, gb = 0, gs = 0, gn = 0, fc = 0.5, fd = 0, R = 0.25, C = 0, W = 0, ld = 0;
        // running
        double e = 0, ep = 0, pa = 0, pb = 0, lo = 0, b = 0;
        bool on = false;
    };
    Channel ch_[2];
    int v_[kParamCount] = {};
    double sr_ = 44100.0, lfoPh_ = 0;
    uint32_t nz_ = 0x2A3B4D, shRng_ = 4711;
    float bend_ = 0, wheel_ = 0;
    int turn_ = 1;

    // channel c hit with the knobs of channel k
    void hit(int c, int k, int key, int vel) {
        Channel &h = ch_[c];
        // the decay gets shorter with the pitch
        int d = v_[k == 0 ? kDecay1 : kDecay2] - (key - 48) / 4;
        h.keepE = detail::keep(d, sr_);
        h.keepP = detail::keep((127 - v_[k == 0 ? kSpeed1 : kSpeed2]) * 197 / 256, sr_);   // SPEED: 127 = 1 ms, 0 = 1 s
        int t = v_[k == 0 ? kTune1 : kTune2] - 64;
        t = t < -48 ? -48 : t > 48 ? 48 : t;
        double note = key + t + bend_;
        note = note < 0 ? 0 : note > 119 ? 119 : note;
        const double f0 = 2.0 * 440.0 * std::pow(2.0, (note - 69) / 12.0) / sr_;   // the phase per sample, -1..1 = a cycle
        h.P = 2.0 * f0;                                   // f = P * y^16, y^16 = 1/2 at rest
        if (h.P > 0.98) h.P = 0.98;
        const int mode = zone(v_[k == 0 ? kMode1 : kMode2], 6);
        h.D = mode == 3 ? 0.5625 * h.P : 0.0;             // mode D: the second follows the hit
        // sweep: y = ya + yb * envelope (y^16): + starts up to 4.5 octaves higher, - lower (2.1)
        const int s = v_[k == 0 ? kSweep1 : kSweep2] - 64;
        const double h0 = std::pow(2.0, -1.0 / 16.0);
        if (s > 0) {
            const double oct = s * 4.5 / 64.0;
            h.P *= std::pow(2.0, oct);
            if (h.P > 0.98) h.P = 0.98;
            const double octReal = std::log2(h.P / (4.0 * f0)) + 1.0;   // what fits below the top
            const double fit = 1.0 - std::pow(2.0, -(octReal > 0 ? octReal : 0) / 16.0);
            h.yb = h0 * fit;
            h.ya = h0 - h.yb;
        } else {
            const double oct = -s * 2.14 / 64.0;
            h.yb = -h0 * (1.0 - std::pow(2.0, -oct / 16.0));
            h.ya = h0;
        }
        h.sh = 0;
        if (zone(v_[kLfo], 3) == 2) {                     // S+H: a new pitch with each hit
            shRng_ = (shRng_ * 25173u + 13849u) & 0xFFFF;
            const double r = int16_t(shRng_) / 65536.0;    // -0.5 .. 0.5
            h.sh = r * depth(k);
        }
        h.ep = 1.0;
        h.e = (vel * 167 + 11469) / 32768.0;
        h.on = true;
    }
    // LFO DEPTH of the knobs k in units of y: an octave each way at 127
    double depth(int k) const {
        const int d = v_[k == 0 ? kLfoDepth1 : kLfoDepth2];
        return d * d * 11.0 / 64.0 / 32768.0;
    }
    // MODE, WIDTH and LFO DEPTH of channel c with the knobs of k
    void model(int c, int k) {
        Channel &h = ch_[c];
        const int16_t *m = detail::kModes[zone(v_[k == 0 ? kMode1 : kMode2], 6)];
        h.ga = detail::q15(m[0]); h.gb = detail::q15(m[1]); h.gs = detail::q15(m[2]); h.gn = detail::q15(m[3]);
        h.fc = detail::q15(m[4]); h.fd = detail::q15(m[5]); h.R = detail::q15(m[6]); h.C = detail::q15(m[7]);
        int w = v_[k == 0 ? kWidth1 : kWidth2] + int(wheel_ * 127.0f);
        w = w < 0 ? 0 : w > 127 ? 127 : w;
        h.W = w * w * 7.0 / 4.0 / 32768.0;
        h.ld = zone(v_[kLfo], 3) == 2 ? 0.0 : depth(k);
    }
    double tick(Channel &h, double lfo, double noise) {
        if (!h.on) return 0.0;
        h.ep *= h.keepP;
        double y = h.ep * h.yb + h.ya + h.sh + lfo * h.ld;
        y *= y; y *= y; y *= y; y *= y;                   // y^16
        double f = y * h.P;
        if (f > 0.98) f = 0.98;
        // oscillator 1 and its square
        h.pa += f;
        if (h.pa >= 1.0) h.pa -= 2.0;
        const double ta = std::fabs(h.pa) - 0.5;
        const double sq = ta >= 0 ? 1.0 : -1.0;
        // oscillator 2: its own ratio, bent by the square of the first
        const double hh = f * h.R + h.e * h.D + h.P * h.C;
        double inc = 8.0 * (hh * h.fc + hh * sq * h.fd);
        if (inc > 0.98) inc = 0.98;
        if (inc < -0.98) inc = -0.98;
        h.pb += inc;
        if (h.pb >= 1.0) h.pb -= 2.0;
        if (h.pb < -1.0) h.pb += 2.0;
        const double tb = std::fabs(h.pb) - 0.5;
        double x = ta * h.ga + tb * h.gb + h.pb * h.gs + noise * h.gn;
        // the low-pass goes with the pitch and with the decay (WIDTH), 1.5 octaves above it closed
        const double w = h.e * h.W + 4784.0 / 32768.0;
        double c = f * w * 64.0 * 0.95;
        if (c > 0.95) c = 0.95;
        h.lo += h.b * c;
        x = x - h.lo - h.b * 0.9;
        h.b += x * c;
        h.e *= h.keepE;
        if (h.e < 1e-5 && h.ep < 1e-3) { h.on = false; h.lo = h.b = 0; }
        return 2.0 * h.lo * h.e;
    }
};

}  // namespace syncussion
