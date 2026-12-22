// eps_host_fxtrk — the effect tracks FX 1 / FX 2: SEND 1 / SEND 2 of every track go into bus 1
// (FX1 L/R) of an EPS effect of their own, a ROM effect or an effect file (as the main effect's
// choice: the CATEGORY filters both), its output back to the main out at RETURN, BYPASS mutes
// it. They run on the effect's worker after the main effect (one block later, like it).
// In EDIT, Track > after track 16 selects FX 1, then FX 2: pad 11 = FX TRACK (the effect,
// RETURN, BYPASS), pad 12 = FX EDIT of that effect, the other pads are off.
#include "eps_host.h"

#include <algorithm>
#include <cstring>

namespace eps {

namespace {
int amtStep(int d) { return d * (d >= 3 || d <= -3 ? 4 : 1); }
}  // namespace

std::string Host::fxtName(int k) const {
    const FxTrack &t = fxt_[k];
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
    if (block.empty() || !t.run.m.hasSystem()) return;
    std::string err;
    if (!t.run.m.load(block.data(), block.size(), err)) say("FX " + std::to_string(k + 1) + ": " + err);
}

std::string Host::fxtText(const char *which) const {
    if (fxSel_ < 0) return "--";
    const FxTrack &t = fxt_[fxSel_];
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
