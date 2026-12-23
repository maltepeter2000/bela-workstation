// eps_opto: an opto leveller in the manner of the LA-2A (Peter 2026-12-23; written here, no
// code of any plugin: there was no open one to start from), per sample like the Airwindows
// compressors beside it (eps_airwin), light enough for every insert.
//   feedback   the detector listens behind the gain cell (the output), as in the original: it
//              levels rather than clamps, the ratio rises with the level
//   knee       the panel lights little below a soft knee (d^2 / (d + 0.5) of the detector)
//   T4 cell    an electroluminescent panel lighting a photoresistor: the panel follows the
//              detector quickly (about 1 ms up, 5 ms down); the photoresistor's conductance has
//              a fast part (about 10 ms attack, 60 ms release: the first half of the release)
//              and a memory (charges in about 0.4 s, lets go in 0.5 to 5 s: the longer and the
//              harder it was lit in the last seconds, the slower) – the two-stage release
//   gain cell  1 / (1 + c)^2 (COMP: in the loop about 3:1), 1 / (1 + c)^6 (LIMIT: about 7:1)
//   EMPHASIS   the detector hears the highs louder (above about 1.5 kHz up to +12 dB; the
//              original's trimmer inside)
//   tube       after GAIN: a little second harmonic (asymmetric), its DC taken out, and a soft
//              rounding of the peaks
// Stereo linked: one gain for both sides, from the louder detector.
#pragma once

namespace eps {

class OptoLeveler {
public:
    double peak = 0.5;       // PEAK REDUCTION 0..1: the detector's gain, -10 .. +40 dB
    double gainDb = 0.0;     // GAIN after the cell
    bool limit = false;      // COMP / LIMIT
    double emphasis = 0.0;   // 0..1
    void reset();
    void process(float *l, float *r, int n, double sampleRate);
    double gainNow() const { return g_; }   // the cell's gain (meters, tests)
private:
    double g_ = 1.0;                         // the cell's gain, last sample (the feedback)
    double lpL_ = 0, lpR_ = 0;               // the detector's split for EMPHASIS
    double panel_ = 0, fast_ = 0, mem_ = 0, hist_ = 0;
    double dcL_ = 0, dcR_ = 0;
    double sr_ = 0;
    // per-sample coefficients for sr_
    double aSplit_ = 0, aPanUp_ = 0, aPanDn_ = 0, aFastUp_ = 0, aFastDn_ = 0, aMemUp_ = 0, aHist_ = 0, aDc_ = 0;
    void coefficients(double sr);
};

}  // namespace eps
