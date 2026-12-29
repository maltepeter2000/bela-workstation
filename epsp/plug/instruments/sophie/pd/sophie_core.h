// sophie_core.h -- the sound of sophie~: metallic percussion after digisophie (soejrd, MIT; a
// fixed-point port of Sophie for Schwung by Matt Estela), the synthesis unchanged
// (third_party/digisophie/sophie.c), with what the Digitakt gave it around it: an envelope, the
// velocity, the pitch, the fold. The same controls as the ESP program SOPHIE by
// Peter for the EPS 16+ / ASR-10 effect chip; here up to 6 voices (VOICES 1: a new key
// cuts the old sound, as the ESP program).
//
// One voice: two operators, an inharmonic modulator with feedback bends a pitched sine.
// MODEL: FUSE plain, BOOM keeps a clean body, PIPE ring modulation, SHARD stepped carrier and noise.
// The synthesis runs at half the rate (as on the Digitakt: 24 of 48 kHz) and is interpolated.
//
// The parameters are 0-127 (`n <name> <0-127>`). No Pd here.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

extern "C" {
#include "../third_party/digisophie/sophie.h"
}

namespace sophie {

enum Param {
    kModel, kMetal, kColor, kFbk, kFold, kSweep, kTranspose, kLevel,
    kDecay, kSustain, kRelease, kVelLevel, kVoices, kParamCount
};
struct ParamDef { const char *name, *label; int def; };
static const ParamDef kParams[kParamCount] = {
    {"model", "MODEL", 0},     {"metal", "METAL", 84},     {"color", "COLOR", 58},       {"fbk", "FEEDBACK", 52},
    {"fold", "FOLD", 24},      {"sweep", "SWEEP", 78},     {"transpose", "TRANSPOSE", 64}, {"level", "LEVEL", 100},
    {"decay", "DECAY", 100},    {"sustain", "SUSTAIN", 0},    {"release", "RELEASE", 66},
    {"vellevel", "VEL>LEVEL", 80}, {"voices", "VOICES", 127},
};
inline int zone(int v, int n) { int z = v * n / 128; return z < 0 ? 0 : z >= n ? n - 1 : z; }
inline int zoneValue(int z, int n) { return z * 128 / n + 64 / n; }
static const char *const kModelNames[4] = {"FUSE", "BOOM", "PIPE", "SHARD"};
constexpr int kMaxVoices = 6;

// the presets: the variations of the ESP program (SWEEP -64..63, TRANSPOSE -48..48)
struct Preset { const char *name; int model, fold, sweep, metal, fbk, color, decay, sustain, release, vel, transpose; };
static const Preset kPresets[] = {
    {"FUSE", 0, 24, 14, 84, 52, 58, 100, 0, 66, 80, 0},
    {"BOOM", 1, 40, 34, 66, 40, 36, 106, 0, 74, 60, -12},
    {"PIPE", 2, 0, -22, 86, 44, 74, 104, 0, 78, 80, 0},
    {"SHARD", 3, 52, 20, 80, 70, 96, 94, 0, 60, 80, 0},
};
static const int kPresetCount = int(sizeof kPresets / sizeof kPresets[0]);

inline void presetValues(int i, int *v) {
    const Preset &p = kPresets[i < 0 ? 0 : i >= kPresetCount ? kPresetCount - 1 : i];
    v[kModel] = zoneValue(p.model, 4);
    v[kFold] = p.fold; v[kSweep] = p.sweep + 64; v[kMetal] = p.metal; v[kFbk] = p.fbk; v[kColor] = p.color;
    v[kDecay] = p.decay; v[kSustain] = p.sustain; v[kRelease] = p.release; v[kVelLevel] = p.vel;
    v[kTranspose] = p.transpose + 64; v[kLevel] = 100;
}

// the envelope's times, as the ESP program: time constants 1.1 ms .. 8 s, what goes away per sample
// at 29762 Hz (2^21 = all)
static const unsigned short kTimes[128] = {
    63090, 58884, 54955, 51285, 47857, 44656, 41666, 38875, 36269, 33837, 31566, 29446, 27468, 25622, 23900, 22292,
    20792, 19393, 18087, 16869, 15733, 14673, 13684, 12761, 11901, 11098, 10349, 9651, 9000, 8393, 7826, 7298,
    6805, 6346, 5917, 5518, 5145, 4798, 4473, 4171, 3889, 3627, 3382, 3153, 2940, 2741, 2556, 2383,
    2222, 2072, 1932, 1801, 1680, 1566, 1460, 1362, 1270, 1184, 1104, 1029, 960, 895, 834, 778,
    725, 676, 630, 588, 548, 511, 476, 444, 414, 386, 360, 336, 313, 292, 272, 254,
    237, 221, 206, 192, 179, 167, 155, 145, 135, 126, 117, 110, 102, 95, 89, 83,
    77, 72, 67, 63, 58, 54, 51, 47, 44, 41, 38, 36, 33, 31, 29, 27,
    25, 23, 22, 20, 19, 18, 17, 15, 14, 13, 13, 12, 11, 10, 9, 9};
inline double seconds(int v) { return 2097152.0 / (kTimes[v & 127] * 29762.0); }
inline double keep(int v, double sr) { return std::exp(-1.0 / (seconds(v) * sr)); }

inline std::string text(int p, int v) {
    char b[24];
    switch (p) {
        case kModel: return kModelNames[zone(v, 4)];
        case kSweep: std::snprintf(b, sizeof b, "%+d", v - 64); return b;
        case kTranspose: { int t = v - 64; t = t < -48 ? -48 : t > 48 ? 48 : t; std::snprintf(b, sizeof b, "%+d", t); return b; }
        case kVoices: std::snprintf(b, sizeof b, "%d", zone(v, kMaxVoices) + 1); return b;
        case kDecay: case kRelease: {
            const double s = seconds(v);
            if (s < 1.0) std::snprintf(b, sizeof b, "%.0f MS", s * 1000.0);
            else std::snprintf(b, sizeof b, "%.1f S", s);
            return b;
        }
        default: std::snprintf(b, sizeof b, "%d", v); return b;
    }
}

class Synth {
  public:
    Synth() { for (Voice &v : vo_) ds_voice_init(&v.ds); }
    void setRate(double sr) { sr_ = sr > 0 ? sr : 44100.0; }
    void set(int p, int v) { if (p >= 0 && p < kParamCount) v_[p] = v < 0 ? 0 : v > 127 ? 127 : v; }
    int get(int p) const { return v_[p]; }
    void init() { for (int p = 0; p < kParamCount; ++p) v_[p] = kParams[p].def; }
    void preset(int i) { presetValues(i, v_); }
    void bend(float semis) { bend_ = semis; }
    void wheel(float w) { wheel_ = w; }               // 0..1: FEEDBACK up (the ESP program's FBK MOD)
    void reset() { for (Voice &v : vo_) { ds_voice_init(&v.ds); v.stage = 0; v.env = 0; } }

    void noteOn(int key, int vel) {
        if (vel <= 0) { noteOff(key); return; }
        const int n = zone(v_[kVoices], kMaxVoices) + 1;
        int k = 0;
        if (n > 1) {                                  // a free voice, else the oldest
            unsigned oldest = ~0u;
            k = -1;
            for (int i = 0; i < n; ++i) if (!vo_[i].stage) { k = i; break; }
            if (k < 0) for (int i = 0; i < n; ++i) if (vo_[i].age < oldest) { oldest = vo_[i].age; k = i; }
        }
        Voice &v = vo_[k];
        v.key = key;
        v.vel = vel;
        v.trigger = true;
        v.stage = 2;                                  // no attack: from the top, as the ESP program
        v.age = ++age_;
        v.env = 1.0;
    }
    void noteOff(int key) {
        for (Voice &v : vo_) if (v.stage && v.stage < 3 && v.key == key) v.stage = 3;
    }

    void process(float *l, float *r, int n) {
        const int nv = zone(v_[kVoices], kMaxVoices) + 1;
        for (int i = nv; i < kMaxVoices; ++i) if (vo_[i].stage) vo_[i].stage = 0;   // VOICES turned down
        const double sustain = v_[kSustain] / 127.0;
        const double kD = keep(v_[kDecay], sr_), kR = keep(v_[kRelease], sr_);
        const double gain = v_[kLevel] / 127.0 * 1.8;      // about the level of the other plugins
        int32_t buf[64];
        for (int c = 0; c < nv; ++c) {
            Voice &v = vo_[c];
            if (!v.stage) continue;
            ds_params p;
            int t = v_[kTranspose] - 64;
            t = t < -48 ? -48 : t > 48 ? 48 : t;
            const double hz = 440.0 * std::pow(2.0, (v.key + t + bend_ - 69) / 12.0);
            double inc = hz * 32768.0 / (sr_ * 0.5);      // 50 Hz = 68 units at 24 kHz, as digisophie
            p.phase_inc = uint16_t(inc < 8 ? 8 : inc > 24576 ? 24576 : inc);
            p.model = uint8_t(zone(v_[kModel], 4));
            p.color = uint8_t(v_[kColor]);
            p.metal = uint8_t(v_[kMetal]);
            p.sweep = int8_t(v_[kSweep] - 64);
            int fb = v_[kFbk] + int(wheel_ * 60.0f);
            p.feedback = uint8_t(fb > 127 ? 127 : fb);
            p.velocity = 127;                         // the velocity sets the level (VEL LEVEL), as the ESP
            const double vamp = (127 - v_[kVelLevel] * (127 - v.vel) / 128) / 127.0;
            p.fold = uint8_t(v_[kFold]);
            for (int o = 0; o < n; o += 64) {
                const int k = n - o < 64 ? n - o : 64;
                ds_voice_gate(&v.ds, int32_t(v.env * 8388608.0), v.stage < 3 ? 1 : 0);
                ds_voice_render(&v.ds, &p, v.trigger ? 1 : 0, buf, uint32_t(k));
                v.trigger = false;
                ds_fold_block(buf, uint32_t(k), p.fold);
                for (int i = 0; i < k; ++i) {
                    // the envelope: attack, decay to SUSTAIN, release
                    if (v.stage == 2) v.env = sustain + (v.env - sustain) * kD;
                    else if (v.stage == 3) v.env *= kR;
                    const float s = float(buf[i] / 2147483648.0 * v.env * gain * vamp);
                    l[o + i] += s;
                    r[o + i] += s;
                }
                if ((v.stage == 3 || sustain == 0.0) && v.env < 1e-4) { v.stage = 0; v.env = 0; break; }
            }
        }
    }

  private:
    struct Voice {
        ds_voice ds;
        int key = 60, vel = 100, stage = 0;           // stage 0 free, 2 decay / sustain, 3 release
        double env = 0;
        bool trigger = false;
        unsigned age = 0;
    };
    Voice vo_[kMaxVoices];
    int v_[kParamCount] = {};
    double sr_ = 44100.0;
    float bend_ = 0, wheel_ = 0;
    unsigned age_ = 0;
};

}  // namespace sophie
