// eps_host_lcx — the Launch Control XL 3 surface of the native host (was eps_lcx.inc in eps~):
// cells, macros, mixer, browser, display and LEDs. The surface's state machine is eps_lcxl3.
// Not native yet (shown as NOT YET): the command pages, SAMPLE, the FX track, ENV TYPE / SCALE.
#include "eps_host.h"
#include "eps_scales.h"
#include "eps_wave.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace eps {

namespace {
std::string up(std::string s, size_t n) {
    for (char &c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s.size() > n ? s.substr(0, n) : s;
}
const char *const kDest[5] = {"PITCH", "FILTER", "AMP", "PAN", "LOOP"};
const char *const kLh[5] = {"e_l0h", "e_l1h", "e_l2h", "e_l3h", "e_l4h"};
const char *const kLs[5] = {"e_l0s", "e_l1s", "e_l2s", "e_l3s", "e_l4s"};
// The encoders' speed (Peter, 2026-12-22: too fast to set, envelopes above all): the device sends
// a bigger delta the faster it turns; one detent is one step, turned fast two, very fast three.
// Sample points keep the device's speed (eps_edit: a step there is 1/512 of the sample).
int tame(int d) {
    const int a = std::abs(d);
    const int n = a <= 2 ? 1 : a <= 5 ? 2 : 3;
    return d > 0 ? n : d < 0 ? -n : 0;
}
int amtStep(int d) { return d * (std::abs(d) >= 3 ? 2 : 1); }
const std::string kMixAct = "@mix", kCellAct = "@cell";
std::vector<std::string> words(const std::string &s) {
    std::vector<std::string> w;
    std::string cur;
    for (char c : s) { if (c == ' ') { w.push_back(cur); cur.clear(); } else cur += c; }
    w.push_back(cur);
    return w;
}
}  // namespace

// MIDI for the LCXL3 is collected and written by flush(), never while the lock is held: writing
// a few kB to the device takes milliseconds, and the audio thread would miss its blocks meanwhile.
void Host::send(const Lcx3::Bytes &b) {
    if (b.empty()) return;
    std::lock_guard<std::mutex> g(outMu_);
    outbox_.push_back(b);
}
void Host::send(const std::vector<Lcx3::Bytes> &v) { for (const auto &b : v) send(b); }
void Host::flush() {
    std::vector<Lcx3::Bytes> out;
    {
        std::lock_guard<std::mutex> g(outMu_);
        out.swap(outbox_);
    }
    if (toSurface) for (const auto &b : out) toSurface(b);
}

void Host::show(const std::string &title, const std::string &name, const std::string &value) {
    shownTitle = up(title, 20);
    shownName = up(name, 20);
    shownValue = up(value, 20);
    if (popShown_ || lcx_.mode == Lcx3::Track) send(Lcx3::layout(Lcx3::kOverlay, 0));   // the overlay away
    popShown_ = false;
    gfxShowing_ = false;
    gfxPending_ = false;
    send(Lcx3::layout(Lcx3::kStationary, 2));
    send(Lcx3::text(Lcx3::kStationary, 0, shownTitle));
    send(Lcx3::text(Lcx3::kStationary, 1, shownName));
    send(Lcx3::text(Lcx3::kStationary, 2, shownValue));
    send(Lcx3::layout(Lcx3::kStationary, 31));
}

// The device's own display of each fader and encoder: title, name and value, shown by the
// device while that control moves (it would else show its bare number). Filled for the page
// under the fingers; turning a control sends its new value (pop).
bool Host::ctlPicture(int t) const {
    const int k = t - Lcx3::kEncoderTarget;
    if (k < 0 || k >= 24 || lcx_.mode != Lcx3::Edit || lcx_.cmdOpen) return false;
    const int r = k / 8, e = k % 8;
    if (lcx_.plugRows > 0) {
        const Track &T = tracks_[sel_];
        const PlugDef *d = T.plug ? T.plug->def() : nullptr;
        const int row = T.prow + r;
        if (!d || row >= d->rows) return false;
        return (d->row[row].pics >> e & 1) || plugPicSeen_.count(T.plug->name() + ":" + d->row[row].names[e]) > 0;
    }
    return gfxKind(lcx_.cell(r, e)) != 0;
}

void Host::labelControls() {
    const bool track = lcx_.mode == Lcx3::Track;
    const std::string title = track ? "TRACK " + std::to_string(sel_ + 1)
                                    : std::string(lcx_.cmdOpen ? "CMD " : "") + lcx_.current().title;
    auto label = [&](int t, const std::string &name, const std::string &value) {
        ctlName_[t] = up(name, 16);
        // a control whose turning draws a picture: its display never shown by itself (kControlQuiet),
        // so the picture on the stationary display stays visible while turning (it carries name and value)
        ctlPic_[t] = ctlPicture(t);
        send(Lcx3::layout(t, ctlPic_[t] ? Lcx3::kControlQuiet : Lcx3::kControlShow));
        send(Lcx3::text(t, 0, up(title, 16)));
        send(Lcx3::text(t, 1, ctlName_[t]));
        send(Lcx3::text(t, 2, up(value, 16)));
    };
    if (!track && lcx_.cmdOpen) cmdLabels(label);
    else if (track && tsTrack_ >= 0) tsLabels(label);
    else if (track && lcx_.efx)
        for (int r = 0; r < 3; ++r)
            for (int e = 0; e < 8; ++e) label(Lcx3::kEncoderTarget + r * 8 + e, efxName(r, e), efxText(r, e));
    else if (!track && lcx_.plugRows > 0) plugLabels(label);
    else for (int r = 0; r < 3; ++r)
        for (int e = 0; e < 8; ++e) {
            const int t = Lcx3::kEncoderTarget + r * 8 + e;
            if (track) {
                const LcxCell &c = kLcxMixer[lcx_.mixPage].row[r];
                const int k = lcx_.group() * 8 + e;
                label(t, c.kind ? "T" + std::to_string(k + 1) + " " + c.name : "-", "");
            } else {
                const LcxCell &c = lcx_.cell(r, e);
                const bool tp = c.kind == 'y' && !std::strncmp(c.target, "tp", 2);
                label(t, !c.kind ? "-" : tp ? fxtCellName(c.target) : c.name,
                      c.kind == 'e' || c.kind == 'f' || c.kind == 'r' || tp ? cellText(c) : "");
            }
        }
    for (int k = 0; k < 8; ++k) {
        const int tr = lcx_.group() * 8 + k;
        label(Lcx3::kFaderTarget + k, "T" + std::to_string(tr + 1) + " VOLUME", std::to_string(tracks_[tr].vol));
    }
}

// The overlay: name and value. Turning the same control again sends only the new value (setting
// the arrangement again clears the fields: the name line would blink away while turning).
void Host::pop(const std::string &name, const std::string &value) {
    if (ctlTarget_ >= 0) {                           // a control moved: its own display
        const int t = ctlTarget_;
        popName = up(name, 20);
        popValue = up(value, 20);
        if (t < 64 && ctlPic_[t]) return;            // (its picture shows it)
        tempShownMs_ = nowMs_;                       // the device shows this control's display a while
        const std::string n = up(name, 16);
        if (n != ctlName_[t]) { ctlName_[t] = n; send(Lcx3::text(t, 1, n)); }
        send(Lcx3::text(t, 2, up(value, 16)));
        return;
    }
    const std::string n = up(name, 20), v = up(value, 20);
    const bool same = n == popName && popShown_;
    popName = n;
    popValue = v;
    popShown_ = true;
    tempShownMs_ = nowMs_;
    if (!same) {
        send(Lcx3::layout(Lcx3::kOverlay, 1));
        send(Lcx3::text(Lcx3::kOverlay, 0, popName));
    }
    send(Lcx3::text(Lcx3::kOverlay, 1, popValue));
    send(Lcx3::layout(Lcx3::kOverlay, 31));
}

void Host::showMenu() {
    const Track &T = tracks_[sel_];
    const std::string inst = T.sampler || T.plug ? T.name : "EMPTY";
    plugSurface();
    if (lcx_.mode == Lcx3::Track && lcx_.efx) { efxShow(); return; }   // the effects page stays
    if (lcx_.mode == Lcx3::Track) {
        // the name view (Peter 2026-12-22): TRACK n, the name, the instrument (engine or plugin);
        // a turned control shows its value on its own display, a track pad brings this back
        const std::string kind = T.plug ? up(T.plug->name(), 20) : T.sampler ? Sampler::engineName(T.sampler->engine()) : "";
        show("TRACK " + std::to_string(sel_ + 1), inst, kind);
        labelControls();
        return;
    }
    if (fxSel_ >= 0) {                               // an effect track
        show("FX" + std::to_string(fxSel_ + 1), lcx_.current().title, fxtName(fxSel_));
        labelControls();
        return;
    }
    if (T.plug && !lcx_.cmdOpen) { plugShow(); return; }   // a plugin track: its rows
    std::string ctx = "T" + std::to_string(sel_ + 1);
    if (T.sampler)
        ctx += " L" + std::to_string(editor_.layer + 1) + " WS" + std::to_string(editor_.wsPosition(T.sampler->instrument()));
    std::string title = lcx_.current().title;
    if (!std::strcmp(lcx_.current().id, "ENV")) title = "ENV" + std::to_string(lcx_.env + 1);
    show(ctx, title, inst);
    labelControls();
    gfxMenu();
}

// The names of a row: a picture (title, then 2 columns of 4 names of up to 10 characters), as
// the device's own arrangement of 8 names runs them into each other; its encoder rings pulse.
void Host::showLegend(int row) {
    popShown_ = false;
    gfxKind_ = 6;
    gfxLegendRow_ = row;
    gfxTitle_ = up(std::string(lcx_.current().title) + "  ROW " + std::to_string(row), 21);
    gfxPending_ = true;
    gfxSentMs_ = 0;                                  // at once
}

// a cell of the menu shown: does it do something now (an effect's parameter that is there)
bool Host::cellLive(const LcxCell &c) {
    if (c.kind == 'f') {
        const std::vector<int> cells = fxCells();
        const int i = std::atoi(c.target);
        const int k = i < int(cells.size()) ? cells[size_t(i)] : -1;
        const FxMachine &m = fxM();
        return m.loaded() && k >= 0 && k < int(m.params().size());
    }
    if (c.kind == 'y' && fxSel_ >= 0) {
        const FxTrack &t = fxt_[fxSel_];
        if (!std::strncmp(c.target, "tp", 2)) return fxtCellName(c.target) != "-";
        if (!std::strcmp(c.target, "tpre")) return t.nfx && t.nfx->def().presets;
        if (!std::strcmp(c.target, "tsel") || !std::strcmp(c.target, "tfile") || !std::strcmp(c.target, "cat"))
            return t.type == 0;                      // the EPS effect's choice only
    }
    return true;
}

void Host::leds(bool force) {
    if (lcx_.keys || lcx_.holdKeys) keysColours();   // (the track's scale may have changed)
    unsigned rings = 0;                              // the track settings: the encoders in use
    if (tsTrack_ >= 0) {
        rings = 0x7Fu | 7u << 8;                     // row 1 E1-E7, row 2 ROOT / SCALE / OCTAVE
        const Track &T = tracks_[tsTrack_];
        for (int sl = 0; sl < 2; ++sl)               // row 3: the inserts' parameters
            for (int p = 0; p < 4; ++p)
                if (T.ins[sl] && *insertDef(T.ins[sl]).param[p]) rings |= 1u << (16 + sl * 4 + p);
    }
    lcx_.settingRings = rings;
    lcx_.keysOct = tracks_[sel_].oct;                // the pads' octave: the selected track's
    unsigned er = 0;                                 // the effects page: the encoders in use
    if (lcx_.mode == Lcx3::Track && lcx_.efx)
        for (int r = 0; r < 3; ++r)
            for (int e = 0; e < 8; ++e) if (efxLive(r, e)) er |= 1u << (r * 8 + e);
    lcx_.efxRings = er;
    unsigned live = 0xFFFFFFu;                       // EDIT: the effect cells without a function dark
    if (lcx_.mode == Lcx3::Edit && !lcx_.cmdOpen && lcx_.plugRows == 0)
        for (int r = 0; r < 3; ++r)
            for (int e = 0; e < 8; ++e)
                if (!cellLive(lcx_.cell(r, e))) live &= ~(1u << (r * 8 + e));
    lcx_.liveCells = live;
    const auto v = lcx_.ledBytes(lcx_.status);
    for (size_t i = 0; i < v.size(); ++i)
        if (force || i >= leds_.size() || leds_[i] != v[i]) send(v[i]);
    leds_ = v;
}

void Host::fit() {
    Lcx3::InstType t = Lcx3::Standard;
    if (const Sampler *s = tracks_[sel_].sampler.get())
        for (const auto &w : s->instrument().waveSamples)
            if (w.second.waveModType() == 6) t = Lcx3::Transwave;
    if (t == lcx_.instType) return;
    lcx_.instType = t;
    const char *id = lcx_.current().id;
    if (!std::strcmp(id, "PS") || !std::strcmp(id, "PT")) lcx_.menu = Lcx3::findMenu(t == Lcx3::Transwave ? "PT" : "PS");
}

// ---- parameters ---------------------------------------------------------------------------

int Host::get(const char *name) {
    const int id = Editor::find(name);
    Instrument *in = editInstrument();
    return id < 0 || !in ? 0 : editor_.value(*in, id);
}
void Host::set(const char *name, int v) {
    const int id = Editor::find(name);
    Instrument *in = editInstrument();
    if (id < 0 || !in) return;
    const EditParam &p = kEditParams[id];
    editor_.setValue(*in, id, std::clamp(v, p.lo, p.hi));
}
std::string Host::text(const char *name) {
    const int id = Editor::find(name);
    Instrument *in = editInstrument();
    return id < 0 || !in ? "--" : editor_.text(*in, id);
}

std::string Host::cellText(const LcxCell &c) {
    if (c.kind == 'e') return text(c.target);
    if (c.kind == 'y') {
        if (c.target[0] == 't') return fxtText(c.target);   // FX TRACK
        if (!std::strcmp(c.target, "cat")) return fxCatText();
        if (!std::strcmp(c.target, "sel")) return fxMode_ >= 3 && size_t(fxMode_ - 3) < romFx_.size() ? romFx_[size_t(fxMode_ - 3)].name : fxModeText();
        return fxFiles_.empty() ? "NO FILES" : fxFiles_[size_t(std::clamp(fxFilePick_, 0, int(fxFiles_.size()) - 1))].name;
    }
    if (c.kind == 'f') {
        const std::vector<int> cells = fxCells();
        const int i = std::atoi(c.target);
        const int k = i < int(cells.size()) ? cells[size_t(i)] : -1;
        const FxMachine &m = fxM();
        if (!m.loaded() || k < 0 || k >= int(m.params().size())) return "--";
        const auto &p = m.params()[size_t(k)];
        if (!p.items.empty() && p.value - p.lo >= 0 && p.value - p.lo < int(p.items.size())) return p.items[size_t(p.value - p.lo)];
        return std::to_string(p.value);
    }
    if (c.kind == 'c' && !std::strcmp(c.target, "alf")) return autoLoop_ ? "ON" : "OFF";
    if (c.kind == 'r') return recText(c.target);
    return "NOT YET";
}

namespace {
struct Route { const char *src, *amt, *amt2; };
Route route(int dest, int src) {
    switch (dest) {
        case 0: return src == kSrcLfo ? Route{nullptr, "w_plfo", nullptr}
                     : src == kSrcEnv1 ? Route{nullptr, "w_penv", nullptr} : Route{"w_psrc", "w_pamt", nullptr};
        case 1: return {"w_fsrc1", "w_famt1", "w_famt2"};
        case 2: return {"w_asrc", "w_aamt", nullptr};
        case 3: return {"w_pnsrc", "w_pnamt", nullptr};
        default: return {"w_wmsrc", "w_wmamt", nullptr};
    }
}
}  // namespace

int Host::routeStep(int dest, int src, int d) {
    const Route r = route(dest, src);
    if (r.src) {                                     // the slot: the last control turned wins
        set(r.src, src);
        if (dest == 1) set("w_fsrc2", src);
    }
    if (d) {
        const int v = get(r.amt) + amtStep(d);
        set(r.amt, v);
        if (r.amt2) set(r.amt2, v);
    }
    return get(r.amt);
}

int Host::velStep(int env, int d) {
    const int was = editor_.env;
    editor_.env = env;
    int k = 0;
    for (int i = 0; i < 5; ++i) k = std::max(k, get(kLh[i]) - get(kLs[i]));
    if (d) {
        k = std::clamp(k + amtStep(d), 0, 127);
        for (int i = 0; i < 5; ++i) set(kLs[i], std::max(0, get(kLh[i]) - k));
    }
    editor_.env = was;
    return k;
}

int Host::levelStep(int env, int d) {
    const int was = editor_.env;
    editor_.env = env;
    int peak = 0;
    for (int i = 0; i < 5; ++i) peak = std::max(peak, get(kLh[i]));
    if (d && peak > 0) {
        const int to = std::clamp(peak + amtStep(d), 1, 127);
        for (int i = 0; i < 5; ++i) {
            set(kLh[i], (get(kLh[i]) * to + peak / 2) / peak);
            set(kLs[i], (get(kLs[i]) * to + peak / 2) / peak);
        }
        peak = to;
    }
    editor_.env = was;
    return peak;
}

std::string Host::macro(const std::string &m, int d, std::string &name) {
    Lcx3 &L = lcx_;
    Sampler *s = tracks_[sel_].sampler.get();
    if (!s) return "--";
    if (m == "cut2res") {
        const bool res = get("w_fmode") == 4;
        const char *p = res ? "w_res" : "w_cut2";
        name = res ? "RESONANCE" : "CUT 2";
        set(p, get(p) + amtStep(d));
        return text(p);
    }
    if (m == "mono") { set("l_glmode", get("l_glmode") + (d > 0 ? 1 : -1)); return text("l_glmode"); }
    if (m == "fmsrc") {
        L.fmSrc = std::clamp(L.fmSrc + (d > 0 ? 1 : -1), 0, kSrcCount - 1);
        if (L.fmSrc != kSrcEnv2) { set("w_fsrc1", L.fmSrc); set("w_fsrc2", L.fmSrc); }
        return modSourceName(L.fmSrc);
    }
    if (m == "fmamt") {
        name = std::string("FILT ") + modSourceName(L.fmSrc);
        if (L.fmSrc == kSrcEnv2) {
            const int v = get("w_env1") + amtStep(d);
            set("w_env1", v);
            set("w_env2", v);
            return text("w_env1");
        }
        routeStep(1, L.fmSrc, d);
        return text("w_famt1");
    }
    if (m == "fkey") {
        const int v = get("w_key1") + amtStep(d);
        set("w_key1", v);
        set("w_key2", v);
        return text("w_key1");
    }
    if (m == "lfodest" || m == "envmoddest") {
        // NONE (-1, Peter 2026-12-23: no destination at all): the source modulates nothing, its
        // amounts at every destination 0
        int &dst = m == "lfodest" ? L.lfoDest : L.envDest;
        dst = std::clamp(dst + (d > 0 ? 1 : -1), -1, 4);
        if (dst >= 0) return kDest[dst];
        const int src = m == "lfodest" ? kSrcLfo : kSrcEnv1;
        for (int k = 0; k < 5; ++k) {
            const Route r = route(k, src);
            if (r.src && get(r.src) != src) continue;   // that slot belongs to another source
            set(r.amt, 0);
            if (r.amt2) set(r.amt2, 0);
        }
        return "NONE";
    }
    if (m == "lfodepth" || m == "envmodamt") {
        const bool lfo = m == "lfodepth";
        const int dst = lfo ? L.lfoDest : L.envDest;
        const int src = lfo ? kSrcLfo : kSrcEnv1;
        if (dst < 0) { name = lfo ? "LFO>NONE" : "ENV1>NONE"; return "-"; }   // no destination
        name = std::string(lfo ? "LFO>" : "ENV1>") + kDest[dst];
        if (lfo && get("w_ldepth") == 0) set("w_ldepth", 127);   // an LFO that moves
        routeStep(dst, src, d);
        return text(route(dst, src).amt);
    }
    if (m == "keylevel" || m == "envvel") return std::to_string(velStep(m == "keylevel" ? 2 : L.env, d));
    if (m == "envlevel") return std::to_string(levelStep(L.env, d));
    if (m == "envview") {
        L.envView = std::clamp(L.envView + (d > 0 ? 1 : -1), 0, 2);
        static const char *const kV[3] = {"HARD", "SOFT", "BOTH"};
        return kV[L.envView];
    }
    if (m.size() == 5 && m.compare(0, 4, "envl") == 0) {
        const int i = std::clamp(m[4] - '0', 0, 4);
        const int was = editor_.env;
        editor_.env = L.env;
        if (L.envView != 1) set(kLh[i], get(kLh[i]) + amtStep(d));
        if (L.envView != 0) set(kLs[i], get(kLs[i]) + amtStep(d));
        const int shown = get(L.envView == 1 ? kLs[i] : kLh[i]);
        editor_.env = was;
        name = "L" + std::to_string(i) + (L.envView == 1 ? " SOFT" : L.envView == 2 ? " BOTH" : " HARD");
        return std::to_string(shown);
    }
    static const char *const kP[4] = {"00", "0*", "*0", "**"};
    if (m == "patchview") {
        L.patchView = std::clamp(L.patchView + (d > 0 ? 1 : -1), 0, 3);
        return kP[L.patchView];
    }
    if (m == "inpatch") {
        static const char *const kIn[4] = {"l_in00", "l_in0x", "l_inx0", "l_inxx"};
        const char *p = kIn[std::clamp(L.patchView, 0, 3)];
        set(p, d > 0 ? 1 : 0);
        name = std::string("IN ") + kP[L.patchView];
        return get(p) ? "ON" : "OFF";
    }
    if (m == "insttype") {
        if (d > 0) set("w_wmtype", 7);
        else {
            const int was = editor_.ws;
            for (const auto &w : s->editInstrument().waveSamples) {
                editor_.ws = w.first;
                if (get("w_wmtype") == 7) set("w_wmtype", 0);
            }
            editor_.ws = was;
        }
        fit();
        return L.instType == Lcx3::Transwave ? "TRANSWAVE" : "STANDARD";
    }
    if (m == "engine") {
        const int e = Sampler::engineStep(s->engine(), d);
        s->setEngine(e);
        changed();
        return Sampler::engineName(e);
    }
    // ENV TYPE / SCALE: env1type .. env3scale, envtype / envscale (the ENV menu: the envelope shown)
    if (m.size() >= 7 && m.compare(0, 3, "env") == 0 && (m.find("type") != std::string::npos || m.find("scale") != std::string::npos)) {
        const int env = std::isdigit(static_cast<unsigned char>(m[3])) ? std::clamp(m[3] - '1', 0, 2) : L.env;
        return m.find("type") != std::string::npos ? envType(env, d, name) : envScaleStep(env, d, name);
    }
    if (m == "fxmode") { name = "FX MODE"; fxAfter_ = true; return fxMacro(d); }
    return "NOT YET";
}

// FX EDIT cell i of the effect edited (fxM: the main effect or FX track fxSel_): one step;
// name: its name. False: no parameter there.
bool Host::fxParamStep(int i, int d, std::string &name) {
    const std::vector<int> cells = fxCells();
    const int k = i >= 0 && i < int(cells.size()) ? cells[size_t(i)] : -1;
    FxMachine &m = fxM();
    if (!m.loaded() || k < 0 || k >= int(m.params().size())) return false;
    if (fxSel_ < 0 && fxMode_ >= 3) {                // a ROM effect edited becomes the bank effect
        fxBank_ = fx_.m.block();
        fxBankName_ = romFx_[size_t(fxMode_ - 3)].name;
        fxBankFile_.clear();
        fxMode_ = 2;
        fxLoaded_ = fxBank_;
    }
    const auto &p = m.params()[size_t(k)];
    const int span = p.hi - p.lo;
    m.setParam(k, std::clamp(p.value + d * std::max(1, span / 128), p.lo, p.hi));
    if (fxSel_ < 0) { fxEdited_ = true; if (fxMode_ == 2) fxBankDirty_ = true; }
    else fxt_[fxSel_].edited = true;                 // (kept as its work copy: eps_host_session)
    changed();
    name = p.name;
    return true;
}

void Host::cell(int row, int enc, int d, bool fine) {
    const LcxCell &c = lcx_.cell(row, enc);
    if (fine && c.kind == 'e') {                     // Shift: a point's FINE (one sample a step)
        const int id = Editor::find(c.target);
        const int fid = id >= 0 && kEditParams[id].scope == 'p' ? Editor::find((std::string(c.target) + "f").c_str()) : -1;
        Instrument *in = editInstrument();
        if (fid >= 0 && in) {
            editor_.step(*in, fid, d, std::abs(d) >= 3);
            const std::string nm = std::string(c.name) + " FINE", val = editor_.text(*in, fid);
            pop(nm, val);
            gfxCell(c, nm, val);
            return;
        }
    }
    {   // tamed, but not the sample points
        const int pid = c.kind == 'e' ? Editor::find(c.target) : -1;
        const char sc = pid >= 0 ? kEditParams[pid].scope : 0;
        if (sc != 'p' && sc != 'f') d = tame(d);
    }
    if (c.kind == 'f' || c.kind == 'y' || (c.kind == 'm' && !std::strcmp(c.target, "fxmode"))) fxSync();   // the effect: its worker idle
    Instrument *in = editInstrument();
    std::string name = c.name, val;
    if (c.kind == '-') val = "NOT YET";
    else if (c.kind == 'm') val = macro(c.target, d, name);
    else if (c.kind == 'e') {
        const int id = Editor::find(c.target);
        if (in && id >= 0) {
            editor_.step(*in, id, d, std::abs(d) >= 3 && kEditParams[id].hi - kEditParams[id].lo > 255);
            const std::string pn = c.target;
            if (autoLoop_ && (pn == "w_lend" || pn == "w_lendf" || pn == "w_lst" || pn == "w_lstf"))
                autoLoopSnap(*in, editor_.ws, pn == "w_lend" || pn == "w_lendf");
        }
        val = cellText(c);
    } else if (c.kind == 'f') {
        fxParamStep(std::atoi(c.target), d, name);
        val = cellText(c);
    } else if (c.kind == 'y') {
        val = fxSelect(c.target, d);
        if (!std::strncmp(c.target, "tp", 2) && c.target[2] != 'r') name = fxtCellName(c.target);
        else if (!std::strcmp(c.target, "cat") || !std::strcmp(c.target, "tret") || !std::strcmp(c.target, "tbyp")
            || !std::strcmp(c.target, "ttype") || !std::strcmp(c.target, "tpre"))
            name = c.name;
        else if (c.target[0] == 't') {
            std::string buses;
            const int cat = fxCats_.category(val, &buses);
            name = "FX" + std::to_string(fxSel_ + 1) + " " + fxCategoryName(cat) + (buses.empty() ? "" : " " + buses);
        }
        else {
            // the category and what the buses do (FX1 / FX2), from eps_fxcat.h
            std::string buses;
            const int cat = fxCats_.category(val, &buses);
            name = std::string(fxCategoryName(cat)) + (buses.empty() ? "" : " " + buses);
            fxAfter_ = true;
        }
    } else if (c.kind == 'r') {
        recStep(c.target, d);
        val = recText(c.target);
        const int st = rec_.state.load();
        if (st == kRecLevel || st == kRecOff) {      // at the level: the settings alone on the display
            rec_.settings = st == kRecLevel;
            show("SAMPLE SETTINGS", name, val);
            return;
        }
    } else if (c.kind == 'c' && !std::strcmp(c.target, "alf")) {
        autoLoop_ = d > 0;
        val = cellText(c);
    } else val = "NOT YET";
    pop(name, val);
    gfxCell(c, name, val);
}

void Host::mix(int row, int k, int d, bool shift) {
    d = tame(d);
    const LcxCell &c = kLcxMixer[lcx_.mixPage].row[row];
    if (!c.kind) return;
    if (c.kind == '-') { pop(c.name, "NOT YET"); return; }
    Track &T = tracks_[k];
    const std::string n = c.target;
    std::string val;
    if (n.compare(0, 4, "send") == 0) {
        int &v = T.send[n[4] - '1'];
        v = std::clamp(v + amtStep(d), 0, 127);
        val = std::to_string(v);
    } else if (n == "pan") {
        T.pan = std::clamp(T.pan + amtStep(d), -64, 63);
        val = std::to_string(T.pan);
    } else if (n == "ch") {
        T.channel = std::clamp(T.channel + (d > 0 ? 1 : -1), 0, 16);
        val = T.channel ? std::to_string(T.channel) : "SELECTED";
    } else if (n == "mout") {
        T.mout = std::clamp(T.mout + (d > 0 ? 1 : -1), 0, 16);
        val = T.mout ? std::to_string(T.mout) : "OFF";
    } else if (n == "out") {
        T.out = std::clamp(T.out + (d > 0 ? 1 : -1), 0, 3);
        static const char *const kO[4] = {"WS BUS", "FX1", "DRY", "AUX"};
        val = kO[T.out];
    } else if (n == "fx") {
        T.fx = d > 0;
        val = T.fx ? "ON" : "OFF";
    } else if ((n == "ins1" || n == "ins2") && shift) {   // Shift: the insert's share (MIX)
        const int sl = n[3] - '1';
        T.insmix[sl] = std::clamp(T.insmix[sl] + amtStep(d), 0, 127);
        pop("T" + std::to_string(k + 1) + " " + c.name + " MIX", std::to_string(T.insmix[sl]));
        changed();
        return;
    } else if (n == "ins1" || n == "ins2") {         // INSERT 1 / 2: the type, with its preset
        const int sl = n[3] - '1';
        insSet(T, sl, insertStep(T.ins[sl], d));
        val = insertDef(T.ins[sl]).name;
    } else if (n == "drive") {
        T.drive = std::clamp(T.drive + amtStep(d), 0, 127);
        val = T.drive ? std::to_string(T.drive) : "OFF";
    }
    pop("T" + std::to_string(k + 1) + " " + c.name, val);
    changed();
}

// ---- the surface's messages ---------------------------------------------------------------

void Host::lcxStart() {
    {
        std::lock_guard<std::mutex> g(mu_);
        send(lcx_.start());
        fit();
        leds(true);
        showMenu();
    }
    flush();
}

void Host::lcxIn(int status, int d1, int d2, double nowMs) {
    nowMs_ = nowMs;
    Lcx3::Out o;
    {
        std::lock_guard<std::mutex> g(mu_);
        o = lcx_.input(status, d1, d2, nowMs);
    }
    lcxDo(o);
}

void Host::lcxDo(const Lcx3::Out &o) {
    send(o.midi);
    for (const std::string &act : o.acts) {
        const auto w = words(act);
        const bool shiftTurn = w[0] == "@mixs";      // Shift + a TRACK MODE encoder (INSERT: its MIX)
        const bool shiftCell = w[0] == "@cells";     // Shift + an EDIT encoder (points: FINE)
        const std::string &a = shiftTurn ? kMixAct : shiftCell ? kCellAct : w[0];
        const int n1 = w.size() > 1 ? std::atoi(w[1].c_str()) : 0;
        const int n2 = w.size() > 2 ? std::atoi(w[2].c_str()) : 0;
        const int n3 = w.size() > 3 ? std::atoi(w[3].c_str()) : 0;
        // a question waiting (askKey_): Play answers yes, Shift + Play no, anything else drops it
        if (!askKey_.empty()) {
            const bool cmdRun = a == "@cmd" && w.size() > 1 && w[1] == "run";
            const bool no = a == "@up" || (a == "@cmd" && w.size() > 1 && w[1] == "cancel");
            if ((a == "@open" || a == "@save" || cmdRun) && (askKey_ == "save" || askKey_ == ":save")) {
                std::lock_guard<std::mutex> g(mu_);  // yes: SAVE / a new performance
                saveAsk(nowMs_, cmdRun);
                continue;
            }
            if (a == "@open" && askKey_ == "twlib") {  // yes: the transwave library written
                std::lock_guard<std::mutex> g(mu_);
                askKey_.clear();
                twWrite();
                continue;
            }
            if (no) {
                askKey_.clear();
                std::lock_guard<std::mutex> g(mu_);
                if (lcx_.cmdOpen) cmdShow(); else showMenu();
                pop("ANSWER", "NO");
                continue;
            }
            const bool held = a == "@cell" || a == "@mix" || a == "@vol" || a == "@fader" || a == "@plug";
            if (a != "@open" && !held) askKey_.clear();   // (turning a knob keeps it; another key drops it)
        }
        // what changes the selection or loads takes the lock itself
        if ((a == "@track" || a == "@trackstep") && cmdOld_) { std::lock_guard<std::mutex> g(mu_); cmdEnd(false); }
        if (a == "@track") {
            { std::lock_guard<std::mutex> g(mu_); fxtSelect(-1); }
            select(n1);
            std::lock_guard<std::mutex> g(mu_);
            showMenu();
            continue;
        }
        if (a == "@trackstep") {                     // tracks 1-16 (FX 1 / 2: the effects page, Peter 2026-12-23)
            { std::lock_guard<std::mutex> g(mu_); fxtSelect(-1); }
            select(std::clamp(sel_ + n1, 0, kTracks - 1));
            std::lock_guard<std::mutex> g(mu_);
            lcx_.track = sel_;
            showMenu();
            continue;
        }
        if (a == "@mode" && lcx_.mode == Lcx3::Track && fxSel_ >= 0) { std::lock_guard<std::mutex> g(mu_); fxtSelect(-1); }
        // Shift + pad: the settings of that track, which becomes the selected one (the pads play its
        // ROOT / SCALE; Peter 2026-12-23: ROOT of another track changed nothing)
        if (a == "@tracksettings" && n1 >= 0 && n1 < kTracks && n1 != sel_ && lcx_.mode == Lcx3::Track) {
            { std::lock_guard<std::mutex> g(mu_); fxtSelect(-1); }
            select(n1);
        }
        // the effects page (Shift + DAW MIXER): opened, another page, closed; its encoders
        if (a == "@efx") {
            std::lock_guard<std::mutex> g(mu_);
            tsTrack_ = -1;
            tcOpen_ = false;
            if (lcx_.efx) efxShow(); else showMenu();
            leds(false);
            continue;
        }
        if (a == "@mix" && lcx_.mode == Lcx3::Track && lcx_.efx) {
            std::lock_guard<std::mutex> g(mu_);
            ctlTarget_ = Lcx3::kEncoderTarget + n1 * 8 + n2 % 8;
            efxTurn(n1, n2 % 8, n3);
            ctlTarget_ = -1;
            continue;
        }
        if (a == "@tracksettings") lcx_.efx = 0;       // (the settings take the encoders)
        // TRACK MODE: settings open / a track command waiting
        if (lcx_.mode == Lcx3::Track && (tsTrack_ >= 0 || tcOpen_)) {
            std::lock_guard<std::mutex> g(mu_);
            bool used = true;
            if (a == "@mix" && tsTrack_ >= 0 && (n1 == 0 || n1 == 2 || (n1 == 1 && n2 % 8 < 3))) {
                ctlTarget_ = Lcx3::kEncoderTarget + n1 * 8 + n2 % 8;
                tsStep(n1 * 8 + n2 % 8, n3);
                ctlTarget_ = -1;
            }
            else if (a == "@mix" && tcOpen_ && tcNaming() &&
                     (n1 == 0 || (n1 == 1 && n2 % 8 < 4))) tcChar(n1 * 8 + n2 % 8, n3);
            else if (a == "@mix" && tcOpen_ && n1 == 0 && n2 % 8 == 0) tcTarget(n3);
            else if (a == "@mix") {}
            else if (a == "@open" && tcOpen_) tcRun();
            else if (a == "@trkcmd") tcNext();
            else if (a == "@tracksettings") { tcOpen_ = false; tsOpen(n1); }
            else used = false;
            if (used) continue;
            tsTrack_ = -1;                           // anything else closes them
            tcOpen_ = false;
        }
        if (a == "@hold") {                          // the mode's button held: pads = notes (loads without the lock)
            if (n1) { { std::lock_guard<std::mutex> g(mu_); keysColours(); } previewPrepare(); }
            else { std::lock_guard<std::mutex> g(mu_); holdEnd(); showMenu(); }
            continue;
        }
        if (a == "@open" || a == "@up") {
            const std::string was = tracks_[sel_].file + tracks_[sel_].name;
            browseSaid_ = false;
            if (a == "@open") browseOpen(); else browseUp();
            std::lock_guard<std::mutex> g(mu_);
            const bool loaded = tracks_[sel_].file + tracks_[sel_].name != was;
            if (browseSaid_) {}
            else if (!loaded && pick_ >= 0 && pick_ < int(items_.size()))   // a folder opened: what is chosen in it
                show("TRACK " + std::to_string(sel_ + 1), "BROWSE", items_[size_t(pick_)].name);
            else showMenu();
            continue;
        }
        if (a == "@cmd" && w.size() > 1 && w[1] == "run") { cmdRun(); continue; }
        // Turning a parameter changes a number the audio thread reads at its next block (single
        // values, no structure): that goes without the lock, so render() never finds it held
        // while a knob turns. Loads, commands, macros that rebuild something keep the lock.
        const char ck = a == "@cell" ? lcx_.cell(n1, n2 % 8).kind : 0;
        const bool free = (a == "@cell" && (ck == 'e' || ck == 'f' || ck == 'r' || ck == 'c')) ||
                          a == "@mix" || a == "@vol" || a == "@fader" || a == "@legend" || a == "@browse";
        std::unique_lock<std::mutex> g(mu_, std::defer_lock);
        if (!free) g.lock();
        ctlTarget_ = a == "@cell" || a == "@mix" || a == "@plug" ? Lcx3::kEncoderTarget + n1 * 8 + n2 % 8
                   : a == "@vol" || a == "@fader" ? Lcx3::kFaderTarget + n1 % 8 : -1;
        if (a == "@cell") cell(n1, n2, n3, shiftCell);
        else if (a == "@mix") mix(n1, n2, n3, shiftTurn);
        else if (a == "@vol") {
            tracks_[size_t(n1)].vol = std::clamp(n2, 0, 127);
            changed();
            pop("T" + std::to_string(n1 + 1) + " VOLUME", std::to_string(n2));
        } else if (a == "@fader") {
            const LcxCell &c = lcx_.cell(0, n1);
            Instrument *in = editInstrument();
            const int id = c.kind == 'e' ? Editor::find(c.target) : -1;
            if (in && id >= 0) { editor_.set127(*in, id, n2); pop(c.name, text(c.target)); }
        } else if (a == "@ws" || a == "@layer") {
            if (const Sampler *s = tracks_[sel_].sampler.get()) {
                const Instrument &in = s->instrument();
                if (a == "@ws") editor_.stepWs(in, n1);
                else if (!in.layers.empty()) {
                    const int nl = int(in.layers.size());
                    editor_.layer = ((editor_.layer + n1) % nl + nl) % nl;
                }
                editor_.fit(in);
            }
            showMenu();
        } else if (a == "@env") editor_.env = std::clamp(n1, 0, 2);
        else if (a == "@patchsel") {
            static const char *const kP[4] = {"00", "0*", "*0", "**"};
            if (Sampler *s = tracks_[sel_].sampler.get()) {
                s->setPatch(std::clamp(s->patch() + n1, 0, 3));
                pop("PATCH SELECT", kP[s->patch()]);
            }
        } else if (a == "@browse") {
            browseStep(n1);
            if (pick_ >= 0 && pick_ < int(items_.size()))
                show("TRACK " + std::to_string(sel_ + 1), "BROWSE", items_[size_t(pick_)].name);
            else show("TRACK " + std::to_string(sel_ + 1), "BROWSE", "NOTHING IN " + up(dir_.substr(dir_.find_last_of('/') + 1), 12));
        } else if (a == "@keys") {                   // KEYS on / off (EDIT, pad 16)
            if (!n1 && keysOn_) { if (Sampler *sp = tracks_[sel_].sampler.get()) sp->allNotesOff(); }
            keysOn_ = n1 != 0;
            keysColours();
            pop("KEYS", keysOn_ ? "ON  " + noteOct(60 + tracks_[sel_].root + 12 * tracks_[sel_].oct) + " " +
                                      scales()[std::clamp(tracks_[sel_].scale, 0, kScaleCount - 1)].name
                                : "OFF");
        } else if (a == "@hnote") {                  // a pad while the mode's button is held
            holdNote(n1, n2 != 0);
        } else if (a == "@key") {                    // a key of KEYS: its note in the track's scale
            keysNote(n1, n2 != 0);
        } else if (a == "@keysoct") {
            tracks_[sel_].oct = std::clamp(n1, -3, 3);   // (Page: the track's OCTAVE)
            changed();
            keysColours();
            pop("KEYS OCTAVE", noteOct(60 + tracks_[sel_].root + 12 * n1) + " ON PAD 1");
        } else if (a == "@trigger") {
            if (n1 && recRootKey(60)) {}             // PLAY ROOT KEY: C3
            else trigger(n1 != 0);
        } else if (a == "@menu" || a == "@mode" || a == "@mixpage") {
            fit();
            showMenu();
            if (a == "@mixpage" && lcx_.mode == Lcx3::Track) {
                static const char *const kPage[4] = {"SENDS", "INSERTS", "PAN MIDI", "OUTPUT FX"};
                pop("MIXER PAGE", kPage[std::clamp(lcx_.mixPage, 0, 3)]);
            }
            const char *id = lcx_.current().id;          // sampling ends with another menu
            if (lcx_.mode != Lcx3::Edit || (std::strcmp(id, "SAMPLE") && std::strcmp(id, "SAMPLEOPT"))) recOff();
        }
        else if (a == "@legend") showLegend(n1);
        else if (a == "@plugrow") plugRowSel(n1);
        else if (a == "@plug") plugTurn(n1, n2, n3);
        else if (a == "@sample" || a == "@recopt") {
            lcx_.menu = Lcx3::findMenu(a == "@sample" ? "SAMPLE" : "SAMPLEOPT");
            lcx_.legend = 0;
            showMenu();
            if (a == "@sample") recPress();
            else if (rec_.state.load() == kRecOff) { rec_.state.store(kRecLevel); recShow(true); }
        } else if (a == "@cmd") cmd(w); else if (a == "@dawlost") show("", "DAW MODE?", "MIXER OR CONTROL");
        else if (a == "@save") saveAsk(nowMs_);
        else if (a == "@trkcmd") tcNext();
        else if (a == "@tracksettings") tsOpen(n1);
        ctlTarget_ = -1;
    }
    if (fxAfter_) {                                  // a new effect mode / ROM effect / file: into the ESP
        fxAfter_ = false;
        fxFollow();
    }
    leds(false);                                     // the surface only: no lock
    flush();
}

}  // namespace eps
