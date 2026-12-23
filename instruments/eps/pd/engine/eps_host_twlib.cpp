// eps_host_twlib — the transwave library of the native host (Peter 2026-12-23):
//
//   TW LIBRARY (track command 9, Play)  goes through every EFE and image of the library (not
//       TRANSWAVES/, PERFS/, PLUGINS/, epsp-work, esp-cache) in the background and counts the
//       layers whose wavesamples play as TRANSWAVE; a layer whose samples were found before
//       (eps_layerlib layerDataHash: the same wave, whatever its root key, loop position,
//       modulation or detune: the layers of one transwave instrument) counts once, the first
//       found is kept. Then "n TW, d TWICE / x MB  YES?": Play writes each as an instrument of
//       its own, <library>/TRANSWAVES/<NAME>.efe (with its .epsx), named after the layer, an
//       unnamed one after its wavesample, else instrument name + layer number (the same name
//       again: -2, -3 ...). Files written before with the same name are replaced.
//   LOAD LAYER (LAYER commands)  FILE: one of TRANSWAVES/, MODE: ADD (a new layer, at most 8)
//       or REPLACE (in place of the layer edited, asked first): its wavesamples with their data,
//       its pitch table; done at once (eps_layerlib importLayer).
#include "eps_host.h"
#include "eps_fs.h"
#include "eps_layerlib.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <sys/stat.h>

namespace eps {

namespace {

std::string lower(std::string e) {
    for (char &c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e;
}
std::string extOf(const std::string &p) {
    const size_t d = p.rfind('.');
    return d == std::string::npos ? "" : lower(p.substr(d + 1));
}
bool instFile(const std::string &n) {
    const std::string e = extOf(n);
    return e == "efe" || e == "img" || e == "ede" || e == "eda" || e == "hfe" || e == "gkh" || e == "iso";
}
std::string trim(std::string n) {
    while (!n.empty() && (n.back() == ' ' || n.back() == 0)) n.pop_back();
    while (!n.empty() && n.front() == ' ') n.erase(0, 1);
    return n;
}
std::string safeName(std::string n) {
    for (char &c : n)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '+' || c == '.')) c = '_';
    return n.empty() ? "LAYER" : n;
}
const char *const kTwDir = "TRANSWAVES";

void walk(const std::string &dir, int depth, std::vector<std::string> &out) {
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    std::vector<std::string> names;
    while (dirent *e = readdir(d)) names.push_back(e->d_name);
    closedir(d);
    std::sort(names.begin(), names.end());
    for (const std::string &n : names) {
        if (n.empty() || n[0] == '.') continue;
        if (depth == 0 && (n == kTwDir || n == "PERFS" || n == "PLUGINS")) continue;
        if (n == "esp-cache" || n == "epsp-work") continue;
        const std::string p = dir + "/" + n;
        struct stat st;
        if (stat(p.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 6) walk(p, depth + 1, out); }
        else if (instFile(n)) out.push_back(p);
    }
}

// an instrument of a file, with what its .epsx holds
bool loadInst(const Disk &disk, const std::string &path, int index, Instrument &in, std::string &err) {
    const auto list = disk.instruments();
    if (index < 0 || index >= int(list.size())) { err = "NO INSTRUMENT"; return false; }
    if (!disk.loadInstrument(*list[size_t(index)], in, err)) return false;
    std::ifstream x(disk.format() == ImageFormat::Efe ? path + ".epsx" : imgExtPath(path, list[size_t(index)]->path));
    if (x) {
        std::stringstream b;
        b << x.rdbuf();
        applyExtensionText(in, b.str());
    }
    return true;
}

}  // namespace

struct Host::TwLib {
    struct Hit {
        std::string path;
        int index = 0, layer = 0;
        std::string name;        // as the file is named (without .efe)
    };
    std::string lib;
    std::thread th;
    std::atomic<int> phase{0};   // 0 nothing, 1 counting, 2 counted (asks), 3 writing, 4 written
    std::atomic<bool> quit{false};
    std::atomic<int> filesDone{0}, filesAll{0}, found{0}, twice{0}, written{0}, failed{0};
    std::vector<Hit> hits;       // the thread's until phase 2
    long words = 0;
    double shownMs = -1e9;
    bool asked = false;          // the question was shown
    ~TwLib() {
        quit = true;
        if (th.joinable()) th.join();
    }

    void count() {
        std::vector<std::string> files;
        walk(lib, 0, files);
        filesAll = int(files.size());
        std::set<uint64_t> seen;
        std::map<std::string, int> names;            // (upper case) how often a name came
        for (const std::string &p : files) {
            if (quit) return;
            Disk disk;
            std::string err;
            if (disk.open(p, err)) {
                const int n = int(disk.instruments().size());
                for (int i = 0; i < n && !quit; ++i) {
                    Instrument in;
                    if (!disk.loadInstrument(*disk.instruments()[size_t(i)], in, err)) continue;
                    for (int l = 0; l < int(in.layers.size()); ++l) {
                        if (!layerIsTranswave(in, l)) continue;
                        if (!seen.insert(layerDataHash(in, l)).second) { ++twice; continue; }
                        std::string nm = trim(in.layers[size_t(l)].name);
                        if (nm.empty() || nm == "UNNAMEDLAYER") {   // its wavesample's name, else the instrument's
                            nm.clear();
                            for (uint8_t k : in.layers[size_t(l)].keyMap) {
                                if (!k || !in.waveSamples.count(k)) continue;
                                nm = trim(in.waveSamples.at(k).name);
                                break;
                            }
                            if (nm.empty() || nm == "UNNAMED WS") nm = trim(in.name) + " " + std::to_string(l + 1);
                        }
                        nm = safeName(nm);
                        std::string key = nm;
                        for (char &c : key) c = char(std::toupper(static_cast<unsigned char>(c)));
                        const int k = ++names[key];
                        if (k > 1) nm += "-" + std::to_string(k);
                        hits.push_back({p, i, l, nm});
                        words += layerWords(in, l);
                        ++found;
                    }
                }
            }
            ++filesDone;
        }
        phase = 2;
    }

    void write() {
        const std::string dir = lib + "/" + kTwDir;
        mkdir(dir.c_str(), 0755);
        std::string curPath;
        int curIndex = -1;
        Disk disk;
        Instrument src;
        bool have = false;
        for (const Hit &h : hits) {
            if (quit) return;
            std::string err;
            if (h.path != curPath) {
                curPath = h.path;
                curIndex = -1;
                have = disk.open(h.path, err);
            }
            if (have && h.index != curIndex) {
                curIndex = h.index;
                src = Instrument();
                if (!loadInst(disk, h.path, h.index, src, err)) curIndex = -2;
            }
            Instrument one, back;
            std::vector<uint8_t> file, data;
            const bool ok = have && curIndex == h.index &&
                            layerAlone(src, h.layer, ensoniqName(h.name), one, err) &&
                            buildInstrument(one, file, err) &&
                            parseInstrument(file.data(), file.size(), one.name, back, err) &&
                            encodeInstrument(back, data, err) &&
                            writeEfe(dir + "/" + h.name + ".efe", back.name, kInstrument, data, err);
            if (!ok) { ++failed; continue; }
            const std::string ext = extensionText(back);
            const std::string x = dir + "/" + h.name + ".efe.epsx";
            if (ext.empty()) std::remove(x.c_str());
            else std::ofstream(x) << ext;
            ++written;
        }
        phase = 4;
    }
};

void Host::twStart() {
    if (cfg_.library.empty()) { pop("TW LIBRARY", "NO LIBRARY"); return; }
    if (tw_ && (tw_->phase == 1 || tw_->phase == 3)) { pop("TW LIBRARY", "BUSY"); return; }
    tw_ = std::make_shared<TwLib>();                 // (the one before: its thread joined)
    tw_->lib = cfg_.library;
    tw_->phase = 1;
    TwLib *t = tw_.get();
    tw_->th = std::thread([t] { t->count(); });
    show("TW LIBRARY", "COUNTING", "");
}

void Host::twWrite() {
    if (!tw_ || tw_->phase != 2) return;
    if (tw_->th.joinable()) tw_->th.join();
    tw_->phase = 3;
    TwLib *t = tw_.get();
    tw_->th = std::thread([t] { t->write(); });
    show("TW LIBRARY", "WRITING", "");
}

void Host::twTick(double nowMs) {
    if (!tw_) return;
    TwLib &t = *tw_;
    const int ph = t.phase.load();
    char b[32];
    if (ph == 1 || ph == 3) {                        // progress, twice a second
        if (nowMs - t.shownMs < 500) return;
        t.shownMs = nowMs;
        if (ph == 1) std::snprintf(b, sizeof b, "%d/%d FILES %d", t.filesDone.load(), t.filesAll.load(), t.found.load());
        else std::snprintf(b, sizeof b, "%d/%d WRITTEN", t.written.load() + t.failed.load(), t.found.load());
        pop("TW LIBRARY", b);
    } else if (ph == 2 && askKey_ != "twlib") {
        if (!t.asked) {                              // counted: the question, once
            t.asked = true;
            if (t.found == 0) { show("TW LIBRARY", "NO TRANSWAVES", ""); t.phase = 0; return; }
            askKey_ = "twlib";
            std::snprintf(b, sizeof b, "%d TW, %d TWICE", t.found.load(), t.twice.load());
            char m[32];
            std::snprintf(m, sizeof m, "%.1f MB  YES?", double(t.words) * 2.0 / 1048576.0);
            show("TW LIBRARY", b, m);
            say(std::string("transwave library: ") + b + ", " + m);
        } else t.phase = 0;                          // the question dropped: nothing written
    } else if (ph == 4) {
        t.phase = 0;
        std::snprintf(b, sizeof b, "%d WRITTEN", t.written.load());
        show("TW LIBRARY", b, t.failed ? std::to_string(t.failed.load()) + " FAILED" : std::string(kTwDir) + "/");
        say("transwave library: " + std::to_string(t.written.load()) + " written, " + std::to_string(t.failed.load()) + " failed");
    }
}

void Host::twScanFiles() {
    twFiles_.clear();
    if (cfg_.library.empty()) return;
    const std::string dir = cfg_.library + "/" + kTwDir;
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    while (dirent *e = readdir(d)) {
        const std::string n = e->d_name;
        if (n.size() <= 4 || extOf(n) != "efe" || n[0] == '.') continue;
        std::string shown = n.substr(0, n.size() - 4);   // (the file name's _ were spaces)
        std::replace(shown.begin(), shown.end(), '_', ' ');
        twFiles_.push_back({shown, dir + "/" + n});
    }
    closedir(d);
    std::sort(twFiles_.begin(), twFiles_.end());
    twFilePick_ = std::clamp(twFilePick_, 0, std::max(0, int(twFiles_.size()) - 1));
}

bool Host::twLoadLayer(const std::string &path, Instrument &base, int at, int &selLayer, int &selWs, std::string &err) {
    if (path.empty()) { err = "NO TRANSWAVES"; return false; }
    Disk disk;
    Instrument src;
    if (!disk.open(path, err) || !loadInst(disk, path, 0, src, err)) return false;
    if (src.layers.empty()) { err = "NO LAYER"; return false; }
    return importLayer(base, src, 0, at, selLayer, selWs, err);
}

}  // namespace eps
