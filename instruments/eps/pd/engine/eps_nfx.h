// eps_nfx — the effects of an FX track besides the EPS one (native EPSP, Peter 2026-12-22):
// D50 REV (d50rev~), SVERB (sverb~) through the Pd shim, VRS HALL and VRS ECHO (the minimal
// VRS 23, eps_vrsmini). Their controls, presets and pages are the FX3 table of the Pd version
// (epsp_plugins.h, kFx3Defs): each control an encoder place 0-127, spread over what the effect
// takes. A send effect: the input is the track's send, the output the effect alone.
//
// Threads: made, set and freed on the control thread while the effect worker is idle;
// process on the worker (or the audio thread without one).
#pragma once
#include <memory>
#include <string>

#include "eps_pdshim.h"
#include "eps_vrsmini.h"
#include "epsp_plugins.h"

namespace eps {

class NativeFx {
  public:
    // 0 the EPS effect (not this class), 1 D50 REV, 2 SVERB, 3 VRS HALL, 4 VRS ECHO
    static constexpr int kTypes = 5;
    static const char *typeName(int t);
    static std::unique_ptr<NativeFx> make(int type, float sampleRate, int block, std::string &err);
    ~NativeFx();

    int type() const { return type_; }
    const Fx3Def &def() const { return *def_; }
    int place(int i) const { return place_[i]; }
    void setPlace(int i, int place);                 // control i to an encoder place 0-127
    std::string valueText(int i) const;              // as the effect counts it (D50 REV TYPE: its name)
    int preset() const { return preset_; }
    void setPreset(int p);                           // the preset's messages, places back to their defaults
    void process(const float *inL, const float *inR, float *outL, float *outR, int n);

  private:
    NativeFx() = default;
    void send(const std::string &m);
    int raw(int i, int place) const;
    int type_ = 0;
    const Fx3Def *def_ = nullptr;
    int place_[24] = {};
    int preset_ = 0;
    std::unique_ptr<PdObject> pd_;
    std::unique_ptr<VrsMini> vrs_;
};

}  // namespace eps
