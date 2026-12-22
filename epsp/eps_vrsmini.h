// eps_vrsmini — the minimal VRS 23 (effects/vrs23: vrsm-delay~ / vrsm-rev~, Peter's Pd patches
// from the beladrumrack) in C++ for the native EPSP: bucket-brigade lines whose delay follows
// their clock, as the Pd patches build them from native objects.
//
//   ECHO   one line of 10 chips (7680 ticks), one tap: E = in - g*A, saturated, low-passed in.
//          ctl 0 time 20-400 ms (the clock: turning it pitches what is in the line), 1 regen,
//          2 tone, 3 return. Mono: L = R.
//   HALL   two lines on two clocks (19 / 30.75 kHz x size), cross-coupled:
//          E1 = in - a*A1 + a*A2, E2 = -A1 - a*A2; ctl 0 size (taps 10-40 / 31-125 ms),
//          1 regen, 2 tone, 3 return. L = the lower line, R = the upper one.
// Input (L+R)/2, output the effect alone plus dry * input (dry 0..127, the FX track: 0).
// Messages as the Pd patches: "ctl <0-3> <0-127>", "dry <0-127>". Not thread safe: messages
// while the audio is not processed (the effect worker idle).
#pragma once
#include <string>
#include <vector>

namespace eps {

class VrsMini {
  public:
    enum Mode { Echo, Hall };
    VrsMini(Mode m, float sampleRate);
    void message(const std::string &msg);
    void process(const float *inL, const float *inR, float *outL, float *outR, int n);

  private:
    struct Line {                                    // one BBD line: audio and its clock, 1.5 s
        std::vector<float> a, f;
        int w = 0;
        double d = 0;                                // the tap's delay, ms (follows the clock)
        int ticks = 768;
    };
    struct Ramp {                                    // line~
        float v = 0, target = 0, step = 0;
        int left = 0;
        void to(float t, float ms, float sr);
        float next() { if (left > 0) { v += step; if (--left == 0) v = target; } return v; }
    };
    float tap(Line &L, float clock);
    void write(Line &L, float x, float clock);
    static float lop(float &y, float x, float k) { y += k * (x - y); return y; }
    float k(float hz) const;
    static float sat(float x);

    Mode mode_;
    float sr_;
    Line l1_, l2_;
    Ramp clk1_, clk2_, regen_, ret_;
    float tone_ = 5000.f, dry_ = 0.f;
    float rec1_ = 0, rec2_ = 0, aa1_ = 0, aa2_ = 0, tn1_ = 0, tn2_ = 0;   // the low-passes
    double eps_, pull_, dms_;                       // constants of the tap (vm-tap)
};

}  // namespace eps
