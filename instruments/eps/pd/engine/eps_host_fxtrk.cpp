// eps_host_fxtrk — the effect tracks FX 1 / FX 2: SEND 1 / SEND 2 of every track go into bus 1
// (FX1 L/R) of an EPS effect of their own, a ROM effect or an effect file (as the main effect's
// choice: the CATEGORY filters both), its output back to the main out at RETURN, BYPASS mutes
// it. They run on the effect's worker after the main effect (one block later, like it).
// On the surface: the effects page of TRACK MODE (eps_host_efx.cpp; Peter 2026-12-23: no longer
// tracks 17 / 18 in EDIT). The FX TRACK menu below stays for the host (fxSel_ set for a call).
// TYPE (Peter 2026-12-22): EPS (the ESP as above) or an effect of the host's own (NativeFx:
// D50 REV, SVERB, VRS HALL, VRS ECHO), its PRESET and its controls on rows 2 and 3 (its pages).
#include "eps_host.h"

#include <algorithm>
#include <cstring>

namespace eps {

namespace {
int amtStep(int d) { return d * (d >= 3 || d <= -3 ? 4 : 1); }
}  // namespace

std::string Host::fxtName(int k) const {
    const FxTrack &t = fxt_[k];
    if (t.nfx) return NativeFx::typeName(t.type);
    if (t.rom >= 0 && size_t(t.rom) < romFx_.size()) return romFx_[size_t(t.rom)].name;
    if (!t.fileName.empty()) return t.fileName;
    return "NO EFFECT";
}

void Host::fxtSelect(int k) {
    if (k == fxSel_) return;
    fxPark();
    fxSel_ = k;
    lcx_.fxTrack = k;
    if (k >= 0) {
        lcx_.menu = Lcx3::findMenu("FXTRK");
        lcx_.legend = 0;
    } else if (!std::strcmp(lcx_.current().id, "FXTRK")) lcx_.menu = Lcx3::findMenu("FX");
}

// A block into FX track k's ESP (the lock held): the worker's block of the old one dropped.
void Host::fxtLoad(int k, const std::vector<uint8_t> &block) {
    FxTrack &t = fxt_[k];
    if (block == t.loaded) return;
    fxSync();
    if (fxw_) fxw_->state.store(0, std::memory_order_release);
    t.run.m.unload();
    t.run.reset();
    t.loaded = block;
    t.espTold = false;
    t.edited = false;                                // (a new effect: nothing edited yet)
    if (block.empty() || !t.run.m.hasSystem()) return;
    std::string err;
    if (!t.run.m.load(block.data(), block.size(), err)) say("FX " + std::to_string(k + 1) + ": " + err);
}

namespace {
// tp<page><slot>: the control of the native effect there, -1 none
int nfxControl(const NativeFx *f, const char *which) {
    if (!f || std::strncmp(which, "tp", 2) || !which[2] || !which[3]) return -1;
    const int pg = which[2] - '0', e = which[3] - '0';
    const Fx3Def &d = f->def();
    if (pg < 0 || pg >= d.pages || pg > 3 || e < 0 || e > 7) return -1;
    const int i = d.page[pg][e];
    return i >= 0 && i < d.n ? i : -1;
}
}  // namespace

void Host::fxtProcess(int k, const float *const *in, int n, float *l, float *r) {
    FxTrack &t = fxt_[k];
    if (t.nfx) t.nfx->process(in[0], in[1], l, r, n);
    else t.run.process(cfg_.sampleRate, in, n, l, r);
}

// TYPE of FX track k (the lock held): the worker idle first, the old effect freed.
void Host::fxtSetType(int k, int type) {
    FxTrack &t = fxt_[k];
    type = std::clamp(type, 0, NativeFx::kTypes - 1);
    if (type == t.type && (type == 0 || t.nfx)) return;
    fxSync();
    if (fxw_) fxw_->state.store(0, std::memory_order_release);
    t.nfx.reset();
    t.type = 0;
    if (type == 0) return;
    std::string err;
    t.nfx = NativeFx::make(type, cfg_.sampleRate, 16, err);
    if (!t.nfx) { say("FX " + std::to_string(k + 1) + ": " + err); return; }
    t.type = type;
}

std::string Host::fxtCellName(const char *which) const {
    if (fxSel_ < 0) return "-";
    const NativeFx *f = fxt_[fxSel_].nfx.get();
    const int i = nfxControl(f, which);
    return i < 0 ? "-" : f->def().label[i];
}

std::string Host::fxtText(const char *which) const {
    if (fxSel_ < 0) return "--";
    const FxTrack &t = fxt_[fxSel_];
    if (!std::strcmp(which, "ttype")) return NativeFx::typeName(t.type);
    if (!std::strcmp(which, "tpre")) {
        if (!t.nfx) return fxtName(fxSel_);          // TYPE EPS: the effect (ROM effect or file)
        if (!t.nfx->def().presets) return "--";
        return t.nfx->def().preset[t.nfx->preset()];
    }
    if (!std::strncmp(which, "tp", 2)) {
        const int i = nfxControl(t.nfx.get(), which);
        return i < 0 ? "--" : t.nfx->valueText(i);
    }
    if (t.nfx && (!std::strcmp(which, "tsel") || !std::strcmp(which, "tfile"))) return "--";
    if (!std::strcmp(which, "tsel")) return t.rom >= 0 ? fxtName(fxSel_) : "NONE";
    if (!std::strcmp(which, "tfile")) return t.rom < 0 && !t.fileName.empty() ? t.fileName : "NONE";
    if (!std::strcmp(which, "tret")) return std::to_string(t.ret);
    if (!std::strcmp(which, "tbyp")) return t.bypass ? "ON" : "OFF";
    return "--";
}

// The FX TRACK menu: ROM EFFECT (none first), EFFECT FILE, RETURN, BYPASS (the lock held).
std::string Host::fxtStep(const char *which, int d) {
    if (fxSel_ < 0) return "--";
    FxTrack &t = fxt_[fxSel_];
    const int s = d > 0 ? 1 : -1;
    if (!std::strcmp(which, "ttype")) {
        fxtSetType(fxSel_, t.type + s);
        changed();
        return fxtText(which);
    }
    if (!std::strcmp(which, "tpre") && !t.nfx) {     // TYPE EPS: the ROM effects, then the effect files
        const int nr = int(romFx_.size()), nf = int(fxFiles_.size()), tot = nr + nf;
        if (!tot) return "NO EFFECTS";
        const int pos = t.rom >= 0 ? t.rom : t.file >= 0 ? nr + t.file : (s > 0 ? -1 : tot);
        const int np = std::clamp(pos + s, 0, tot - 1);
        std::vector<uint8_t> block;
        if (np < nr) {
            const RomEffect &r = romFx_[size_t(np)];
            if (r.offset + r.size <= rom_.size()) block.assign(rom_.begin() + long(r.offset), rom_.begin() + long(r.offset + r.size));
            t.rom = np;
            t.file = -1;
            t.fileName.clear();
            t.filePath.clear();
        } else {
            const int k = np - nr;
            std::string err;
            if (!fxReadFile(k, block, err)) return err;
            t.file = k;
            t.fileName = fxFiles_[size_t(k)].name;
            t.filePath = fxFiles_[size_t(k)].path + (fxFiles_[size_t(k)].entry >= 0 ? "#" + std::to_string(fxFiles_[size_t(k)].entry) : "");
            t.rom = -1;
        }
        fxtLoad(fxSel_, block);
        changed();
        return fxtName(fxSel_);
    }
    if (!std::strcmp(which, "tpre")) {
        if (!t.nfx) return "--";
        const int n = t.nfx->def().presets;
        if (n <= 0) return "--";
        fxSync();
        t.nfx->setPreset(std::clamp(t.nfx->preset() + s, 0, n - 1));
        changed();
        return fxtText(which);
    }
    if (!std::strncmp(which, "tp", 2)) {
        const int i = nfxControl(t.nfx.get(), which);
        if (i < 0) return "--";
        const Fx3Def &df = t.nfx->def();
        const int span = df.hi[i] - df.lo[i];
        int p = t.nfx->place(i);
        if (span > 0 && span < 127) {                // a coarse control (D50 TYPE 1-32): one step each
            const int raw = df.lo[i] + (p * span + 63) / 127;
            const int want = std::clamp(raw + s, df.lo[i], df.hi[i]);
            p = ((want - df.lo[i]) * 127 + span / 2) / span;
        } else p += d;
        fxSync();
        t.nfx->setPlace(i, p);
        changed();
        return fxtText(which);
    }
    if (t.nfx && (!std::strcmp(which, "tsel") || !std::strcmp(which, "tfile"))) fxtSetType(fxSel_, 0);
    if (!std::strcmp(which, "tret")) {
        t.ret = std::clamp(t.ret + amtStep(d), 0, 127);
        changed();
        return fxtText(which);
    }
    if (!std::strcmp(which, "tbyp")) {
        t.bypass = d > 0;
        changed();
        return fxtText(which);
    }
    if (!std::strcmp(which, "tsel")) {               // -1 = NONE, then the ROM effects of the category
        const int n = int(romFx_.size());
        int k = t.rom;
        for (int i = k + s; i >= -1 && i < n; i += s)
            if (i < 0 || fxInCat(romFx_[size_t(i)].name)) { k = i; break; }
        if (k == t.rom && k >= 0 && !fxInCat(romFx_[size_t(k)].name)) return "NONE IN " + fxCatText();
        t.rom = k;
        std::vector<uint8_t> block;
        if (k >= 0) {
            const RomEffect &r = romFx_[size_t(k)];
            if (r.offset + r.size <= rom_.size()) block.assign(rom_.begin() + long(r.offset), rom_.begin() + long(r.offset + r.size));
            t.file = -1;
            t.fileName.clear();
            t.filePath.clear();
        }
        if (k >= 0 || t.fileName.empty()) fxtLoad(fxSel_, block);
        changed();
        return k >= 0 ? romFx_[size_t(k)].name : "NONE";
    }
    if (!std::strcmp(which, "tfile")) {
        if (fxFiles_.empty()) return "NO FILES";
        const int n = int(fxFiles_.size());
        int k = t.file;
        int found = -1;
        for (int i = k + s; i >= 0 && i < n; i += s)
            if (fxCat_ < 0 || fxFiles_[size_t(i)].cat == fxCat_) { found = i; break; }
        if (found < 0) return k >= 0 && k < n ? fxFiles_[size_t(k)].name : "NONE IN " + fxCatText();
        std::vector<uint8_t> block;
        std::string err;
        if (!fxReadFile(found, block, err)) return err;
        t.file = found;
        t.fileName = fxFiles_[size_t(found)].name;
        t.filePath = fxFiles_[size_t(found)].path + (fxFiles_[size_t(found)].entry >= 0 ? "#" + std::to_string(fxFiles_[size_t(found)].entry) : "");
        t.rom = -1;
        fxtLoad(fxSel_, block);
        changed();
        return t.fileName;
    }
    return "--";
}

}  // namespace eps
