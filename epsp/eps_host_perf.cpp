// eps_host_perf — performances: the whole state (16 tracks with their instruments or plugins,
// the mixer, the effect, FX 1 / FX 2) as one file, <library>/PERFS/<NAME>.PRF, in the
// session's format (eps_host_session.cpp). An instrument edited but not saved goes along as a
// copy beside it (<NAME>.T<n>.efe, with its .epsx), so the performance sounds as it was.
//
// The browser shows PERFS/ at the top of the library (the real folder itself is hidden):
// INIT first (everything as at the start: tracks empty, mixer, effect and FX tracks reset),
// then the performances. OPEN asks first (it replaces everything), a second OPEN within 3 s
// loads. Record twice inside PERFS saves the state as a new PERFnn (Peter 2026-12-22: the
// INIT performance in PERFS rather than a track command).
#include "eps_host.h"
#include "eps_bank.h"

#include <algorithm>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <map>
#include <sys/stat.h>

namespace eps {

namespace {
std::string upperStr(std::string s) {
    for (char &c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
bool copyFile(const std::string &from, const std::string &to) {
    std::ifstream i(from, std::ios::binary);
    if (!i) return false;
    std::ofstream o(to, std::ios::binary);
    o << i.rdbuf();
    return bool(o);
}
}  // namespace

void Host::perfBrowse(std::vector<Item> &out) const {
    out.push_back({"INIT", "", 'P', -1});
    std::vector<Item> v;
    if (DIR *d = opendir(perfDir().c_str())) {
        while (dirent *e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.size() < 5 || upperStr(n.substr(n.size() - 4)) != ".PRF") continue;
            v.push_back({upperStr(n.substr(0, n.size() - 4)), perfDir() + "/" + n, 'P', -1});
        }
        closedir(d);
    }
    std::sort(v.begin(), v.end(), [](const Item &a, const Item &b) { return a.name < b.name; });
    out.insert(out.end(), v.begin(), v.end());
}

// (lock held) track k empty, its settings as at the start
void Host::trackReset(int k) {
    Track &T = tracks_[k];
    if (T.sampler) trash_.push_back(std::move(T.sampler));
    plugDrop(k);
    T.name.clear(); T.file.clear(); T.index = 0;
    T.channel = k + 1; T.vol = 127; T.pan = 0; T.send[0] = T.send[1] = T.send[2] = 0; T.drive = 0;
    insSet(T, 0, 0); insSet(T, 1, 0); T.insmix[0] = T.insmix[1] = 127;
    T.out = kOutWs; T.fx = true; T.mout = 0; T.trigger = 1; T.root = 0; T.scale = 0; T.oct = 0;
    T.msend = true; T.local = true; T.mport = 0;
    T.pidx = -1; T.prkind = -1; T.prseed = 0; T.pset.clear(); T.prow = 0;
    T.check = true;                                  // (its work copy goes)
}

void Host::perfReset() {
    std::lock_guard<std::mutex> g(mu_);
    for (int k = 0; k < kTracks; ++k) trackReset(k);
    for (int k = 0; k < kFxTracks; ++k) {
        fxtSetType(k, 0);
        fxtLoad(k, {});
        FxTrack &t = fxt_[k];
        t.rom = -1; t.file = -1; t.fileName.clear(); t.filePath.clear();
        t.ret = 100; t.bypass = false; t.edited = false;
    }
    fxtSelect(-1);
    fxMode_ = 1;                                     // INST, as at the start
    fxBankFile_.clear();
    fxBank_.clear();
    fxBankName_.clear();
    fxBankDirty_ = false;
    bank_.reset();
    bankName_.clear();
    sel_ = 0;
    changed();
}

bool Host::perfLoad(const std::string &path, std::string &err) {
    if (!path.empty()) {
        std::ifstream f(path);
        if (!f) { err = "CANNOT READ"; return false; }
    }
    perfReset();
    if (!path.empty()) loadState(path, true);
    else select(0);
    {
        std::lock_guard<std::mutex> g(mu_);
        lcx_.track = sel_;
    }
    fxFollow();
    workUpdate();
    sessionDirty_ = true;
    dirtyMs_ = -1;
    return true;
}

bool Host::perfSave(std::string &name, std::string &err) {
    mkdir(perfDir().c_str(), 0755);
    name.clear();
    for (int i = 1; i < 1000 && name.empty(); ++i) {
        char b[16];
        std::snprintf(b, sizeof b, "PERF%02d", i);
        struct stat st;
        if (stat((perfDir() + "/" + b + ".PRF").c_str(), &st) != 0) name = b;
    }
    if (name.empty()) { err = "NO FREE NAME"; return false; }
    workUpdate();                                    // the edited instruments: copies of its own
    std::map<int, std::string> work;
    for (int k = 0; k < kTracks; ++k) {
        const Track &T = tracks_[k];
        if (!T.sampler || T.work.empty()) continue;
        const std::string to = perfDir() + "/" + name + ".T" + std::to_string(k + 1) + ".efe";
        if (!copyFile(T.work, to)) { err = "CANNOT WRITE COPY"; return false; }
        std::ifstream x(T.work + ".epsx");
        if (x) copyFile(T.work + ".epsx", to + ".epsx");
        work[k] = to;
    }
    const std::string text = sessionText(&work, perfDir() + "/" + name + ".");
    const std::string path = perfDir() + "/" + name + ".PRF";
    std::ofstream f(path);
    if (!f) { err = "CANNOT WRITE"; return false; }
    f << text;
    return bool(f);
}

}  // namespace eps
