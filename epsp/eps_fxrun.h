// eps_fxrun — the EPS effect at the host's rate, without Pd: the FxMachine (68000 + ESP)
// fed with the six chip channels it takes, its frames at the effect's own rate resampled
// to and from the host rate (linear), and its sleep when nothing can come out any more.
// The same as fx_esp in eps~.cpp; the native host (eps_host) uses this.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "eps_fx.h"
#include "eps_loader.h"

namespace eps {

// The effect block of an instrument (its bytes as on disk), false if it has none.
bool instrumentEffect(const Instrument &in, std::vector<uint8_t> &out);

class FxRunner {
public:
    FxMachine m;
    bool idleOn = true;             // sleep when the input has been silent long enough

    void reset();                   // after a new effect: no old samples
    // in: the six inputs (chip channels 0 1 4 5 6 7), n samples at sr; out: the wet signal
    void process(double sr, const float *const *in, int n, float *outL, float *outR);
    bool asleep() const { return asleep_; }

private:
    double clock_ = 0, next_ = 0, t0_ = 0, t1_ = 0;
    float prev_[6] = {}, o0_[2] = {}, o1_[2] = {};
    bool asleep_ = false;
    double quietIn_ = 0, quietOut_ = 0;
    int16_t lastL_ = 0, lastR_ = 0;
};

}  // namespace eps
