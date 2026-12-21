// eps_host_fx — the EPS effect in the native host: the modes OFF / INST / BANK / ROM 1-n (as
// eps~), effect files (EFE type 24 in the library) loaded into the BANK effect, FX EDIT in the
// pages of eps_fxpages.h (MIX first, MOD last), editing a ROM effect makes it the bank effect
// (as on the EPS), edits of the INST effect go back into the instrument (saved with it).
#include "eps_host.h"
#include "eps_fs.h"
#include "eps_fxpages.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

namespace eps {

namespace {
std::string blockName(const std::vector<uint8_t> &b) {
    if (b.size() < 0x48) return "";
    std::string n(reinterpret_cast<const char *>(b.data()) + 0x3c, 12);
    while (!n.empty() && (n.back() == ' ' || n.back() == 0)) n.pop_back();
    while (!n.empty() && n.front() == ' ') n.erase(0, 1);
    return n;
}
// an EFE's file type (header byte $32), -1 if none
int efeType(const std::string &path) {
    uint8_t h[0x40] = {};
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return -1;
    const size_t n = std::fread(h, 1, sizeof h, f);
    std::fclose(f);
    return n == sizeof h && h[0] == 0x0d ? h[0x32] : -1;
}
void scan(const std::string &dir, int depth, std::vector<Host::FxFile> &out);
}  // namespace

namespace {
void scan(const std::string &dir, int depth, std::vector<Host::FxFile> &out) {
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    while (dirent *e = readdir(d)) {
        const std::string n = e->d_name;
        if (n.empty() || n[0] == '.' || n == "esp-cache") continue;
        const std::string p = dir + "/" + n;
        struct stat st;
        if (stat(p.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 4) scan(p, depth + 1, out); continue; }
        if (n.size() > 4 && (n.compare(n.size() - 4, 4, ".efe") == 0 || n.compare(n.size() - 4, 4, ".EFE") == 0) &&
            efeType(p) == kPlusFx) {
            std::string t = n.substr(0, n.size() - 4);
            const size_t b = t.find(".[");
            if (b != std::string::npos) t.resize(b);
            out.push_back({t, p});
        }
    }
    closedir(d);
}
}  // namespace

void Host::fxScanFiles() {
    fxFiles_.clear();
    if (!cfg_.library.empty()) scan(cfg_.library, 0, fxFiles_);
    std::sort(fxFiles_.begin(), fxFiles_.end(), [](const FxFile &a, const FxFile &b) { return a.name < b.name; });
}

// Edits of the INST effect into the instrument before it is left (called with the lock).
void Host::fxPark() {
    fxSync();
    if (!fxEdited_ || !fx_.m.loaded()) return;
    if (fxMode_ == 1) {
        if (Sampler *s = tracks_[sel_].sampler.get()) {
            Instrument &in = s->editInstrument();
            in.effect = fx_.m.block();
            in.effectSet = true;
        }
    } else if (fxMode_ == 2) fxBank_ = fx_.m.block();
    fxEdited_ = false;
}

std::string Host::fxModeText() const {
    if (fxMode_ <= 0) return "OFF";
    if (fxMode_ == 1) return "INST";
    if (fxMode_ == 2) return "BANK";
    return "ROM " + std::to_string(fxMode_ - 2);
}

// FX MODE (m:fxmode): OFF INST BANK ROM 1..n
std::string Host::fxMacro(int d) {
    fxPark();
    fxMode_ = std::clamp(fxMode_ + (d > 0 ? 1 : -1), 0, 2 + int(romFx_.size()));
    changed();
    return fxModeText();
}

// FX SELECT (a ROM effect, ROM mode) / FX FILE (an effect file into the BANK effect).
std::string Host::fxSelect(const char *which, int d) {
    const int s = d > 0 ? 1 : -1;
    if (!std::strcmp(which, "sel")) {
        if (romFx_.empty()) return "NO ROM";
        fxPark();
        const int k = fxMode_ >= 3 ? fxMode_ - 3 : (s > 0 ? -1 : int(romFx_.size()));
        fxMode_ = 3 + std::clamp(k + s, 0, int(romFx_.size()) - 1);
        changed();
        return romFx_[size_t(fxMode_ - 3)].name;
    }
    if (fxFiles_.empty()) return "NO FILES";
    fxFilePick_ = std::clamp(fxFilePick_ + s, 0, int(fxFiles_.size()) - 1);
    std::string err;
    if (!fxLoadFile(fxFilePick_, err)) return err;
    return fxFiles_[size_t(fxFilePick_)].name;
}

// LOAD EFFECT: the file into the BANK effect, mode BANK.
bool Host::fxLoadFile(int k, std::string &err) {
    if (k < 0 || k >= int(fxFiles_.size())) { err = "NO FILE"; return false; }
    std::vector<uint8_t> d;
    FILE *f = std::fopen(fxFiles_[size_t(k)].path.c_str(), "rb");
    if (!f) { err = "CANNOT READ"; return false; }
    uint8_t buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) d.insert(d.end(), buf, buf + n);
    std::fclose(f);
    if (d.size() < 512 + 0x100) { err = "TOO SHORT"; return false; }
    d.erase(d.begin(), d.begin() + 512);
    const uint32_t len = (uint32_t(d[2] << 8 | d[3]) >> 4) << 12 | (uint32_t(d[0] << 8 | d[1]) >> 4);
    if (len >= 0x100 && len <= d.size()) d.resize((len + 1) & ~1u);
    fxPark();
    fxBank_ = d;
    fxBankName_ = fxFiles_[size_t(k)].name;
    fxBankFile_ = fxFiles_[size_t(k)].path;
    fxMode_ = 2;
    changed();
    return true;
}

// SAVE BANK EFFECT: <library>/EFFECTS/<name>.efe
bool Host::fxSaveBank(std::string &err, std::string &path) {
    fxPark();
    if (fxBank_.empty()) { err = "NO BANK EFFECT"; return false; }
    std::string n = blockName(fxBank_);
    if (n.empty()) n = "BANK EFFECT";
    std::string fn = n;
    for (char &c : fn) if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '+')) c = '_';
    const std::string dir = cfg_.library + "/EFFECTS";
    mkdir(dir.c_str(), 0755);
    path = dir + "/" + fn + ".efe";
    if (!writeEfe(path, n, kPlusFx, fxBank_, err)) return false;
    fxScanFiles();
    return true;
}

// FX EDIT: the parameters in pages (eps_fxpages.h): cell k of FX EDIT = index into params, -1 none.
std::vector<int> Host::fxCells() const {
    std::vector<std::string> names;
    std::vector<bool> var;
    for (const auto &p : fx_.m.params()) { names.push_back(p.name); var.push_back(p.variation); }
    std::vector<int> v;
    for (const FxPage &p : fxPages(names, var))
        for (int c : p.cell) v.push_back(c);
    return v;
}

}  // namespace eps
