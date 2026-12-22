// eps_nfx — the FX track's own effects (see eps_nfx.h).
#include "eps_nfx.h"

#include <algorithm>
#include <cstring>
#include <sstream>
#include <vector>

namespace eps {

namespace {
const char *const kNames[NativeFx::kTypes] = {"EPS", "D50 REV", "SVERB", "VRS HALL", "VRS ECHO"};
const char *const kDefs[NativeFx::kTypes] = {"", "d50rev", "sverb", "vrshall", "vrsecho"};
}  // namespace

const char *NativeFx::typeName(int t) { return t >= 0 && t < kTypes ? kNames[t] : "?"; }

std::unique_ptr<NativeFx> NativeFx::make(int type, float sampleRate, int block, std::string &err) {
    if (type < 1 || type >= kTypes) { err = "no effect type " + std::to_string(type); return nullptr; }
    std::unique_ptr<NativeFx> f(new NativeFx());
    f->type_ = type;
    for (int i = 0; i < kFx3DefCount; ++i)
        if (!std::strcmp(kFx3Defs[i].name, kDefs[type])) f->def_ = &kFx3Defs[i];
    if (!f->def_) { err = std::string("no table for ") + kNames[type]; return nullptr; }
    if (type == 1) f->pd_ = PdObject::create("d50rev~", {"send"}, ".", sampleRate, block, err);
    else if (type == 2) f->pd_ = PdObject::create("sverb~", {"send"}, ".", sampleRate, block, err);
    else f->vrs_.reset(new VrsMini(type == 3 ? VrsMini::Hall : VrsMini::Echo, sampleRate));
    if (type <= 2 && !f->pd_) return nullptr;
    f->setPreset(0);
    return f;
}

NativeFx::~NativeFx() = default;

void NativeFx::send(const std::string &m) {
    if (pd_) { pd_->send(m); pd_->take(); }          // (its display / value answers: not needed)
    else if (vrs_) vrs_->message(m);
}

int NativeFx::raw(int i, int place) const {          // as eps~'s fx3_raw
    const Fx3Def &d = *def_;
    return d.hi[i] > d.lo[i] ? d.lo[i] + (std::clamp(place, 0, 127) * (d.hi[i] - d.lo[i]) + 63) / 127 : d.lo[i];
}

void NativeFx::setPlace(int i, int place) {
    if (i < 0 || i >= def_->n) return;
    place_[i] = std::clamp(place, 0, 127);
    send(std::string(def_->ctl[i]) + " " + std::to_string(raw(i, place_[i])));
}

std::string NativeFx::valueText(int i) const {
    if (i < 0 || i >= def_->n) return "";
    const int v = raw(i, place_[i]);
    if (type_ == 1 && !std::strcmp(def_->ctl[i], "type") && v >= 1 && v <= def_->presets)
        return std::string(def_->preset[v - 1]).substr(3);   // "05 BOX" -> BOX
    return std::to_string(v);
}

void NativeFx::setPreset(int p) {
    preset_ = std::clamp(p, 0, std::max(0, def_->presets - 1));
    for (int i = 0; i < def_->n; ++i) place_[i] = def_->def[i];
    // the preset's messages (',' between two); a control it sets gets that place
    const std::string all = def_->presets ? def_->presetMsg[preset_] : "";
    size_t a = 0;
    while (a <= all.size()) {
        const size_t b = all.find(',', a);
        const std::string m = all.substr(a, b == std::string::npos ? std::string::npos : b - a);
        if (!m.empty()) {
            send(m);
            for (int i = 0; i < def_->n; ++i) {
                const std::string c = def_->ctl[i];
                if (m.size() > c.size() + 1 && m.compare(0, c.size() + 1, c + " ") == 0) {
                    const int v = std::atoi(m.c_str() + c.size() + 1);
                    const Fx3Def &d = *def_;
                    place_[i] = d.hi[i] > d.lo[i] ? std::clamp(((v - d.lo[i]) * 127 + (d.hi[i] - d.lo[i]) / 2) / (d.hi[i] - d.lo[i]), 0, 127) : 0;
                }
            }
        }
        if (b == std::string::npos) break;
        a = b + 1;
    }
    // a Pd effect may set more than the message names (sverb~ "preset ambient"): its dump
    if (pd_) {
        pd_->send("dump");
        for (const std::string &m : pd_->take()) {
            std::istringstream is(m);
            std::string w, nm;
            if (!(is >> w >> nm) || w != "dump") continue;
            std::vector<float> v;
            float f;
            while (is >> f) v.push_back(f);
            const Fx3Def &d = *def_;
            for (int i = 0; i < d.n; ++i)
                if (d.dump[i] >= 0 && d.dump[i] < int(v.size()) && d.hi[i] > d.lo[i])
                    place_[i] = std::clamp(int((int(v[size_t(d.dump[i])] + 0.5f) - d.lo[i]) * 127 + (d.hi[i] - d.lo[i]) / 2) / (d.hi[i] - d.lo[i]), 0, 127);
        }
    }
    // the dry part off: the FX track returns the effect alone
    for (int i = 0; i < def_->n; ++i)
        if (!std::strcmp(def_->ctl[i], "dry")) setPlace(i, 0);
        else if (!std::strcmp(def_->ctl[i], "balance")) setPlace(i, 127);
}

void NativeFx::process(const float *inL, const float *inR, float *outL, float *outR, int n) {
    if (pd_) pd_->processIO(inL, inR, outL, outR, n);
    else if (vrs_) vrs_->process(inL, inR, outL, outR, n);
}

}  // namespace eps
