// eps_host — see eps_host.h. The mixer and the effect as eps~ (eps_perform), the plugin tracks
// (eps_host_plug.cpp) and the effect tracks (eps_host_fxtrk.cpp); the surface as eps_lcx.inc.
#include "eps_host.h"
#include "eps_bank.h"

#include <sstream>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <sstream>
#include <sys/stat.h>
#include <chrono>
#include <pthread.h>
#include <sched.h>
#include <time.h>

namespace eps {

namespace {
float trackGain(int v) { const float g = std::clamp(v, 0, 127) / 127.f; return g * g; }
std::string upper(std::string s, size_t n) {
    for (char &c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s.size() > n ? s.substr(0, n) : s;
}
bool readAll(const std::string &p, std::vector<uint8_t> &out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}
bool isDir(const std::string &p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
bool epsFile(const std::string &n) {
    const size_t d = n.rfind('.');
    if (d == std::string::npos) return false;
    std::string e = n.substr(d + 1);
    for (char &c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e == "efe" || e == "ede" || e == "eda" || e == "gkh" || e == "img" || e == "iso" || e == "edm" || e == "hfe";
}
std::string baseName(const std::string &p) {
    const size_t s = p.find_last_of('/');
    return s == std::string::npos ? p : p.substr(s + 1);
}
std::string lowerOf(std::string s) {
    for (char &c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
// The ROM and OS in the library, as eps~ finds them: eps16plus-rom.bin or the two chip dumps
// (*.u28 even bytes, *.u27 odd bytes), eps16plus-os.efe or any EFE of the OS (type 27).
void findSystem(const std::string &dir, std::vector<uint8_t> &rom, std::vector<uint8_t> &os) {
    readAll(dir + "/eps16plus-rom.bin", rom);
    readAll(dir + "/eps16plus-os.efe", os);
    std::vector<uint8_t> hi, lo;
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *e = readdir(d)) {
            const std::string n = lowerOf(e->d_name);
            auto ends = [&](const char *x) { return n.size() > std::strlen(x) && n.compare(n.size() - std::strlen(x), std::string::npos, x) == 0; };
            if (rom.empty() && (ends(".u28") || (n.find("upper") != std::string::npos && n.find("eps") != std::string::npos))) readAll(dir + "/" + e->d_name, hi);
            else if (rom.empty() && (ends(".u27") || (n.find("lower") != std::string::npos && n.find("eps") != std::string::npos))) readAll(dir + "/" + e->d_name, lo);
            else if (os.empty() && ends(".efe")) {
                std::vector<uint8_t> v;
                if (readAll(dir + "/" + e->d_name, v) && v.size() > 0x10000 && v[0] == 0x0d && v[0x32] == 27) os = std::move(v);
            }
        }
        closedir(d);
    }
    if (rom.empty() && hi.size() == 0x10000 && lo.size() == 0x10000) {
        rom.resize(0x20000);
        for (size_t i = 0; i < 0x10000; ++i) { rom[2 * i] = hi[i]; rom[2 * i + 1] = lo[i]; }
    }
}
}  // namespace

// A folder inside an image: <image>/#03/#07 for the folder whose entries are "03 07 nn" (the
// browser goes up by cutting at the last '/'). img: the image, sub: "03 07" ("" its root).
bool imgSplit(const std::string &dir, std::string &img, std::string &sub) {
    // the first "/#" after a file (a folder of the library may have a name starting with #)
    size_t at = dir.find("/#");
    while (at != std::string::npos && isDir(dir.substr(0, at))) at = dir.find("/#", at + 2);
    img = dir.substr(0, at);
    sub.clear();
    if (at == std::string::npos) { img = dir; return false; }
    for (size_t i = at; i < dir.size();) {
        const size_t j = dir.find("/#", i + 2);
        sub += (sub.empty() ? "" : " ") + dir.substr(i + 2, j == std::string::npos ? std::string::npos : j - i - 2);
        i = j == std::string::npos ? dir.size() : j;
    }
    return true;
}
// the name of the folder sub in an image ("" its root)
std::string imgFolderName(const Disk &d, const std::string &sub) {
    for (const DirEntry &e : d.files()) if (e.path == sub) return e.name;
    return "";
}


Host::Host(const HostConfig &c) : cfg_(c) {
    editor_.allWs = true;                            // edits per layer, as the EPS (Peter 2026-12-23)
    for (int k = 0; k < kTracks; ++k) tracks_[k].channel = k + 1;
    const size_t n = size_t(std::max(64, c.maxBlock));
    for (auto *v : {ch_, tc_}) for (int i = 0; i < 8; ++i) v[i].assign(n, 0.f);
    for (auto &v : tmp_) v.assign(n, 0.f);
    for (auto &v : wet_) v.assign(n, 0.f);
    for (auto &v : s3_) v.assign(n, 0.f);
    recIn_.assign(n, 0.f);
    pdShimLog([this](const std::string &m) { say("plugin: " + m); });
    recInit();
    std::vector<uint8_t> rom, os;
    if (!c.rom.empty()) readAll(c.rom, rom);
    if (!c.os.empty()) readAll(c.os, os);
    if ((rom.empty() || os.empty()) && !c.library.empty()) findSystem(c.library, rom, os);
    std::string err;
    if (!rom.empty() && !os.empty() && !fx_.m.setSystem(rom, os, err)) say("effects: " + err);
    for (FxTrack &t : fxt_)                          // the effect tracks: an effect machine each
        if (!rom.empty() && !os.empty()) t.run.m.setSystem(rom, os, err);
    for (auto &b : fs_) for (auto &v : b) v.assign(n, 0.f);
    for (auto &b : twet_) for (auto &v : b) v.assign(n, 0.f);
    zero_.assign(n, 0.f);
    rom_ = rom;
    romFx_ = findRomEffects(rom_);
    dir_ = c.library;
    listDir();
    if (!c.library.empty() && c.compileEffects) espc_.reset(new EspCompiler(c.library + "/esp-cache"));
    fxScanFiles();
    if (c.fxThread) {
        fxw_.reset(new FxWorker());
        for (auto &v : fxw_->in) v.assign(n, 0.f);
        for (auto &v : fxw_->out) v.assign(n, 0.f);
        for (auto &b : fxw_->tin) for (auto &v : b) v.assign(n, 0.f);
        for (auto &b : fxw_->tout) for (auto &v : b) v.assign(n, 0.f);
        fxw_->th = std::thread(&Host::fxWorkerLoop, this);
    }
}

Host::~Host() {
    if (fxw_) {
        fxw_->quit.store(true);
        if (fxw_->th.joinable()) fxw_->th.join();
    }
}

// The effect's worker: a block when render asks (state 1), on any core but the audio thread's.
void Host::fxWorkerLoop() {
    sched_param sp{};
    sp.sched_priority = 50;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);   // if allowed; else a normal thread
    FxWorker &W = *fxw_;
    int avoided = -1;
    while (!W.quit.load(std::memory_order_acquire)) {
        const int ac = W.audioCpu.load(std::memory_order_relaxed);
        if (ac >= 0 && ac != avoided) {              // every core but the audio thread's
            avoided = ac;
            cpu_set_t set;
            CPU_ZERO(&set);
            const int cores = int(std::thread::hardware_concurrency());
            for (int c = 0; c < cores; ++c) if (c != ac) CPU_SET(c, &set);
            if (cores > 1) pthread_setaffinity_np(pthread_self(), sizeof set, &set);
        }
        if (W.state.load(std::memory_order_acquire) == 1) {
            if (W.mainOn) {
                const float *in[6] = {W.in[0].data(), W.in[1].data(), W.in[2].data(), W.in[3].data(), W.in[4].data(), W.in[5].data()};
                fx_.process(cfg_.sampleRate, in, W.n, W.out[0].data(), W.out[1].data());
            }
            for (int k = 0; k < kFxTracks; ++k)      // the effect tracks: SEND k on bus 1
                if (W.tOn[k]) {
                    const float *in[6] = {W.tin[k][0].data(), W.tin[k][1].data(), zero_.data(), zero_.data(), zero_.data(), zero_.data()};
                    fxtProcess(k, in, W.n, W.tout[k][0].data(), W.tout[k][1].data());
                }
            W.state.store(2, std::memory_order_release);
            continue;
        }
        timespec ts{0, 100000};                      // 0.1 ms
        nanosleep(&ts, nullptr);
    }
}

// Before the control thread touches the effect (with the lock held): the worker's block done.
void Host::fxSync() {
    if (!fxw_) return;
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(50);
    while (fxw_->state.load(std::memory_order_acquire) == 1 && std::chrono::steady_clock::now() < until) {}
}

Instrument *Host::editInstrument() {
    Sampler *s = tracks_[sel_].sampler.get();
    return s ? &s->editInstrument() : nullptr;
}

// ---- loading, selection, browser ---------------------------------------------------------

bool Host::load(int k, const std::string &path, int index, std::string &err) {
    if (k < 0 || k >= kTracks) { err = "no track " + std::to_string(k + 1); return false; }
    Disk disk;
    if (!disk.open(path, err)) return false;
    const auto list = disk.instruments();
    if (index < 0 || index >= int(list.size())) {
        err = list.empty() ? "no instrument in the file" : "no instrument " + std::to_string(index + 1);
        return false;
    }
    Instrument inst;
    if (!disk.loadInstrument(*list[size_t(index)], inst, err)) return false;
    {   // what the EPS file cannot hold (LP RES, resonance, its modulation, drive): beside an EFE,
        // or beside the image for an instrument inside one (imgExtPath)
        std::ifstream x(disk.format() == ImageFormat::Efe ? path + ".epsx" : imgExtPath(path, list[size_t(index)]->path));
        if (x) {
            std::stringstream b;
            b << x.rdbuf();
            applyExtensionText(inst, b.str());
        }
    }
    Sampler::Settings set;
    set.sampleRate = cfg_.sampleRate;
    set.maxVoices = 20;
    std::unique_ptr<Sampler> s(new Sampler(set));
    if (!s->load(inst, err)) return false;
    if (disk.format() == ImageFormat::Mirage) s->setEngine(Sampler::kEngineMirage);   // a Mirage sound
    const uint64_t clean = instHash(s->instrument());   // as loaded: not edited
    std::unique_ptr<Sampler> old;
    {
        std::lock_guard<std::mutex> g(mu_);
        old.swap(tracks_[k].sampler);
        plugDrop(k);                                 // a plugin track becomes an EPS track
        tracks_[k].sampler = std::move(s);
        tracks_[k].name = inst.name;
        tracks_[k].file = path;
        tracks_[k].index = index;
        tracks_[k].cleanHash = clean;
        tracks_[k].check = true;
        if (k == sel_) {
            editor_.fit(tracks_[k].sampler->instrument());
            fit();
            for (int e = 0; e < 3; ++e) { envPos_[e] = -1; envScale_[e] = 0; }
            showMenu();
        }
    }
    if (k == sel_) fxFollow();
    flush();
    changed();
    say("T" + std::to_string(k + 1) + ": " + inst.name);
    return true;
}

void Host::select(int k) {
    if (k < 0 || k >= kTracks || k == sel_) return;
    {
        std::lock_guard<std::mutex> g(mu_);
        fxPark();
        browseKeep();                                // the browser: where this track was, back on that one
        sel_ = k;
        browseBack();
        lcx_.track = k;
        for (int e = 0; e < 3; ++e) { envPos_[e] = -1; envScale_[e] = 0; }
        if (Sampler *s = tracks_[k].sampler.get()) editor_.fit(s->instrument());
        fit();
    }
    changed();
    fxFollow();
}

void Host::browseKeep() {
    Track &T = tracks_[sel_];
    T.bdir = dir_;
    T.bpick = pick_ >= 0 && pick_ < int(items_.size()) ? items_[size_t(pick_)].name : "";
}

bool Host::browseBack() {
    const Track &T = tracks_[sel_];
    if (T.bdir.empty()) return false;
    if (T.bdir != dir_ || items_.empty()) {
        std::string img, sub;
        struct stat st;
        const bool there = T.bdir == perfRoot() || T.bdir.compare(0, plugRoot().size(), plugRoot()) == 0 ||
                           stat((imgSplit(T.bdir, img, sub) ? img : T.bdir).c_str(), &st) == 0;
        if (!there) return false;
        dir_ = T.bdir;
        listDir();
    }
    for (size_t i = 0; i < items_.size(); ++i)
        if (items_[i].name == T.bpick) { pick_ = int(i); break; }
    browseMs_ = -1e9;                                // the first press shows where it is
    return true;
}

// The block the effect mode plays: OFF none, INST the selected instrument's (as edited),
// BANK the bank effect, ROM k the ROM's effect k. Into the ESP when it differs from the one there.
void Host::fxFollow() {
    std::vector<uint8_t> block;
    {
        std::lock_guard<std::mutex> g(mu_);
        if (fxMode_ == 1) {
            if (const Sampler *s = tracks_[sel_].sampler.get()) {
                const Instrument &in = s->instrument();
                if (in.effectSet) block = in.effect;
                else instrumentEffect(in, block);
            }
        } else if (fxMode_ == 2) block = fxBank_;
        else if (fxMode_ >= 3 && size_t(fxMode_ - 3) < romFx_.size()) {
            const RomEffect &r = romFx_[size_t(fxMode_ - 3)];
            if (r.offset + r.size <= rom_.size()) block.assign(rom_.begin() + r.offset, rom_.begin() + r.offset + r.size);
        }
    }
    if (block == fxLoaded_) return;
    std::lock_guard<std::mutex> g(mu_);
    fxSync();
    if (fxw_) fxw_->state.store(0, std::memory_order_release);   // its last block belongs to the old effect
    fx_.m.unload();
    fx_.reset();
    fxLoaded_ = block;
    fxEdited_ = false;
    espTold_ = false;
    // what happened, in the IDE's console (to find out why an effect stays silent)
    if (!fx_.m.hasSystem()) { if (!block.empty()) say("effect: no EPS ROM / OS found in the library, effects off"); return; }
    if (block.empty()) {
        say(fxMode_ == 0 ? "effect: FX MODE OFF" : fxMode_ == 1 ? "effect: the instrument has no effect (FX MODE INST)" : "effect: none");
        return;
    }
    std::string err;
    if (!fx_.m.load(block.data(), block.size(), err)) say("effect: " + err);
    else say("effect: " + fx_.m.name() + " (FX MODE " + fxModeText() + ")");
}

void Host::listDir() {
    items_.clear();
    pick_ = 0;
    if (dir_.empty()) return;
    std::string img, sub;
    const bool inImg = imgSplit(dir_, img, sub);
    if (dir_ != cfg_.library) {
        const std::string up = dir_.substr(0, dir_.find_last_of('/'));
        std::string upName = baseName(up), ui, us;
        if (imgSplit(up, ui, us)) {                  // up to a folder of the image
            Disk d;
            std::string e;
            if (d.open(ui, e)) upName = imgFolderName(d, us);
        }
        items_.push_back({"EXIT TO " + upper(upName, 20), "", 'U', -1});
    }
    if (dir_.compare(0, plugRoot().size(), plugRoot()) == 0) {   // PLUGINS (not on disk)
        plugBrowse(items_);
        if (items_.size() > 1) pick_ = 1;
        if (items_.size() > 2 && items_[1].name == "RANDOM/") pick_ = 2;   // the first preset chosen
        return;
    }
    if (dir_ == perfRoot()) {                       // PERFS: INIT and the performances
        perfBrowse(items_);
        if (items_.size() > 1) pick_ = 1;
        return;
    }
    if (dir_ == cfg_.library) {
        items_.push_back({"PERFS/", perfRoot(), 'D', -1});
        items_.push_back({"PLUGINS/", plugRoot(), 'D', -1});
    }
    if (inImg || !isDir(dir_)) {                     // an image: its folders, then its instruments
        Disk d;
        std::string err;
        if (d.open(img, err)) {
            // the entries of this folder: path "<sub> nn" (root: "nn"); index = place among all
            // instruments (as load() and the session count)
            const auto l = d.instruments();
            std::vector<Item> dirs, insts, banks;
            for (const DirEntry &e : d.files()) {
                const size_t sp = e.path.find_last_of(' ');
                const std::string parent = sp == std::string::npos ? "" : e.path.substr(0, sp);
                if (parent != sub) continue;
                const std::string num = e.path.substr(sp == std::string::npos ? 0 : sp + 1);
                if (e.type == kSubdir) dirs.push_back({e.name + "/", dir_ + "/#" + num, 'D', -1});
                else if (e.type == kPlusBank)            // a bank: OPEN (twice) loads it
                    banks.push_back({e.name + " (BANK)", img, 'B', int(&e - d.files().data())});
                else if (e.type == kInstrument)
                    for (size_t i = 0; i < l.size(); ++i)
                        if (l[i] == &e) insts.push_back({e.name, img, 'I', int(i)});
            }
            items_.insert(items_.end(), dirs.begin(), dirs.end());
            items_.insert(items_.end(), banks.begin(), banks.end());
            items_.insert(items_.end(), insts.begin(), insts.end());
            if (items_.size() > 1 && items_[0].kind == 'U') pick_ = 1;
        }
        return;
    }
    std::vector<Item> dirs, files;
    if (DIR *d = opendir(dir_.c_str())) {
        while (dirent *e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.empty() || n[0] == '.' || n == "esp-cache") continue;
            // the library's own PLUGINS folder holds the plugins' files (TX81Z ROM): the browser
            // shows only the PLUGINS above, with the plugins and their presets
            if (dir_ == cfg_.library && (upper(n, 40) == "PLUGINS" || upper(n, 40) == "PERFS")) continue;
            const std::string p = dir_ + "/" + n;
            if (isDir(p)) dirs.push_back({n + "/", p, 'D', -1});   // folders end in /
            else if (epsFile(n)) {
                uint8_t h[0x40] = {};                    // an EFE bank (type 23): OPEN (twice) loads it
                FILE *f = std::fopen(p.c_str(), "rb");
                const size_t got = f ? std::fread(h, 1, sizeof h, f) : 0;
                if (f) std::fclose(f);
                const bool bank = got == sizeof h && h[0] == 0x0d && h[0x32] == kPlusBank;
                files.push_back(bank ? Item{n.substr(0, n.size() - 4) + " (BANK)", p, 'B', -1} : Item{n, p, 'F', -1});
            }
        }
        closedir(d);
    }
    auto byName = [](const Item &a, const Item &b) { return a.name < b.name; };
    std::sort(dirs.begin(), dirs.end(), byName);
    std::sort(files.begin(), files.end(), byName);
    items_.insert(items_.end(), dirs.begin(), dirs.end());
    items_.insert(items_.end(), files.begin(), files.end());
    if (items_.size() > 1 && items_[0].kind == 'U') pick_ = 1;
}

void Host::browseStep(int d) {
    // After a pause of 2 s the folder is read again (files and folders copied in while epsp
    // runs show up), and the first press only shows what is chosen: from the start of a
    // folder the first item (a folder) is not stepped over.
    const double now = nowMs_;                       // the control clock (the surface's time)
    const bool fresh = now - browseMs_ > 2000.0;
    browseMs_ = now;
    if (fresh) {
        const std::string was = pick_ >= 0 && pick_ < int(items_.size()) ? items_[size_t(pick_)].name : "";
        listDir();
        for (size_t i = 0; i < items_.size(); ++i)
            if (items_[i].name == was) pick_ = int(i);
        return;
    }
    if (items_.empty()) return;
    const int n = int(items_.size());
    pick_ = ((pick_ + d) % n + n) % n;
}

void Host::browseUp() {
    if (dir_ == cfg_.library || dir_.empty()) return;
    const bool plug = dir_.compare(0, plugRoot().size(), plugRoot()) == 0;
    std::string from = dir_ == perfRoot() ? "PERFS/" : dir_ == plugRoot() ? "PLUGINS/" : plug ? upper(baseName(dir_), 40) + "/"
                                                             : baseName(dir_) + (isDir(dir_) ? "/" : "");
    std::string img, sub;
    if (imgSplit(dir_, img, sub)) {                  // out of a folder of an image: back onto it
        Disk d;
        std::string e;
        if (d.open(img, e)) from = imgFolderName(d, sub) + "/";
    }
    dir_ = dir_.substr(0, dir_.find_last_of('/'));
    listDir();
    for (size_t i = 0; i < items_.size(); ++i)
        if (items_[i].name == from) pick_ = int(i);
}

void Host::browseOpen() {
    if (pick_ < 0 || pick_ >= int(items_.size())) return;
    const Item it = items_[size_t(pick_)];
    std::string err;
    if (it.kind == 'U') { browseUp(); return; }
    if (it.kind == 'D') { dir_ = it.path; listDir(); return; }
    if (it.kind == 'P') {                            // a performance (INIT: path ""): asked first
        const std::string what = it.path.empty() ? "INIT PERFORMANCE" : "LOAD " + it.name;
        browseSaid_ = true;
        if (askKey_ != "perf:" + it.path) {
            askKey_ = "perf:" + it.path;
            std::lock_guard<std::mutex> g(mu_);
            show("PERFS", what, "YES?");
            return;
        }
        askKey_.clear();
        if (!perfLoad(it.path, err)) { std::lock_guard<std::mutex> g(mu_); show("PERFS", it.name, err); return; }
        say((it.path.empty() ? "init performance" : "performance " + it.name));
        std::lock_guard<std::mutex> g(mu_);
        show("PERFS", it.path.empty() ? "INIT" : it.name, "LOADED");
        return;
    }
    if (it.kind == 'B') {                            // a bank: asked first (it replaces tracks 1-8)
        const std::string key = "bank:" + it.path + "#" + std::to_string(it.index);
        browseSaid_ = true;
        std::lock_guard<std::mutex> g(mu_);
        if (askKey_ != key) {
            askKey_ = key;
            show("LOAD BANK", it.name, "YES?");
            return;
        }
        askKey_.clear();
        bankReqPath_ = it.path;
        bankReqIndex_ = it.index;
        bankReq_ = true;
        show("LOAD BANK", it.name, "LOADING");
        return;
    }
    if (it.kind == 'R') {                            // RANDOM/<kind>: every OPEN a new patch
        if (sel_ < kPlugFirst) {
            show("TRACK " + std::to_string(sel_ + 1), "PLUGINS", "TRACKS 9-16 ONLY");
            browseSaid_ = true;
            return;
        }
        static unsigned count = 0;
        const unsigned seed = unsigned(nowMs_ * 7.0) * 2654435761u + ++count * 40503u;
        if (!setPlugin(sel_, it.path, err) || !plugRandom(sel_, it.index, seed, err)) say(err);
        return;
    }
    if (it.kind == 'V' || it.kind == 'T' || it.kind == 'N' || it.kind == 'W') { p8Open(it); return; }   // poly800's own
    if (it.kind == 'Q') {                            // a plugin's preset: into the selected track
        if (sel_ < kPlugFirst) {
            show("TRACK " + std::to_string(sel_ + 1), "PLUGINS", "TRACKS 9-16 ONLY");
            browseSaid_ = true;
            return;
        }
        if (!setPlugin(sel_, it.path, err) || !plugPreset(sel_, it.index, err)) say(err);
        return;
    }
    if (it.kind == 'I') {
        if (!load(sel_, it.path, it.index, err)) say(err);
        return;
    }
    Disk d;                                          // a file: one instrument loads, several open
    if (!d.open(it.path, err)) { say(err); return; }
    const auto l = d.instruments();
    bool folders = false;
    for (const DirEntry &e : d.files()) folders = folders || e.type == kSubdir;
    if (l.size() == 1 && !folders) { if (!load(sel_, it.path, 0, err)) say(err); return; }
    dir_ = it.path;
    listDir();
}

// ---- keyboard MIDI ------------------------------------------------------------------------

void Host::midi(int status, int d1, int d2) {
    const int type = status & 0xF0, ch = (status & 0x0F) + 1;
    std::lock_guard<std::mutex> g(mu_);
    for (int k = 0; k < kTracks; ++k) {
        Track &T = tracks_[k];
        Sampler *s = T.sampler.get();
        if (!(T.channel == ch || (k == sel_ && T.channel == 0))) continue;
        if (T.plug) {                                // a plugin track: its plugin takes the MIDI
            if (type >= 0x80 && type <= 0xE0) T.plug->midi(type, d1, d2);
            if (type == 0x80 || type == 0x90) midiOut(T, type, d1, d2);
            continue;
        }
        if (!s) {                                    // an empty track can still take a root key
            if (type == 0x90 && d2 > 0 && k == sel_) recRootKey(d1);
            continue;
        }
        if (type == 0x90 && d2 > 0 && k == sel_ && recRootKey(d1)) continue;
        if (type == 0x90 && d2 > 0 && k == sel_ && lcx_.cmdOpen && cmdMenu_ == "PITCH") {
            pt_.key = d1;                            // EDIT PITCH TABLE: the key played is the one edited
            ptKeyNew_ = true;
        }
        if (type == 0x90 && d2 > 0) {
            s->noteOn(d1, d2);
            if (k == sel_ && editor_.follow && editor_.followKey(s->instrument(), d1, 1)) {}
        } else if (type == 0x80 || type == 0x90) s->noteOff(d1);
        else if (type == 0xB0 && d1 == 1) s->setModWheel(d2 / 127.f);
        else if (type == 0xB0 && d1 == 64) s->setSustain(d2 >= 64);
        else if (type == 0xB0 && (d1 == 120 || d1 == 123)) s->allNotesOff();
        else if (type == 0xD0) s->setPressure(d1 / 127.f);
        else if (type == 0xE0) s->setBend(((d2 << 7 | d1) - 8192) / 8192.f);
        else continue;
        if (type == 0x80 || type == 0x90) midiOut(T, type, d1, d2);
    }
}

// A note out on the track's MIDI OUT channel and MIDI PORT (MIDI SEND on, a channel set).
void Host::midiOut(const Track &T, int type, int d1, int d2) {
    if (!T.mout || !T.msend) return;
    const std::vector<uint8_t> b = {uint8_t(type | (T.mout - 1)), uint8_t(d1 & 127), uint8_t(d2 & 127)};
    if (toMidiPort) toMidiPort(std::clamp(T.mport, 0, 3), b);
    else if (toMidiOut) toMidiOut(b);
}

// ---- audio --------------------------------------------------------------------------------

void Host::render(float *l, float *r, int n, const float *inL, const float *inR) {
    p8Feed(inL, inR, n);                             // (listening for a Poly-800 tape)
    std::fill(l, l + n, 0.f);
    std::fill(r, r + n, 0.f);
    if (n > int(ch_[0].size())) return;
    // SAMPLE: the input (atomics only, before the lock: never misses a block)
    const int recSt = rec_.state.load(std::memory_order_acquire);
    const bool sampling = recSt >= kRecLevel && recSt <= kRecRecording;
    float *rin = recIn_.data();
    if (sampling && rec_.input < 3 && (inL || inR)) {
        for (int i = 0; i < n; ++i) {
            const float a = inL ? inL[i] : 0.f, b = inR ? inR[i] : a;
            rin[i] = rec_.input == 0 ? a : rec_.input == 1 ? b : 0.5f * (a + b);
        }
        recBlock(rin, n);
    }
    // never wait on the audio thread: if the control thread holds the lock (a few
    // microseconds for an edit, a swap after a load), this block stays silent
    audioCpu_.store(sched_getcpu(), std::memory_order_relaxed);
    // the control thread holds the lock only briefly (a load swaps a pointer, a command its
    // result): try again for up to 0.3 ms (it runs on another core) before this block stays silent
    std::unique_lock<std::mutex> g(mu_, std::try_to_lock);
    if (!g.owns_lock()) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(300);
        while (!g.try_lock() && std::chrono::steady_clock::now() < until) {}
        if (!g.owns_lock()) { ++missed_; return; }
    }
    // the effect on its own core: the block it was given at the end of the last render is done
    // by now (it had a whole block for it); taken here, never waited for
    if (as_.on && as_.ext && (inL || inR)) {         // AUTO SAMPLE of an external instrument: the input
        float *ai = tmp_[0].data();
        for (int i = 0; i < n; ++i) {
            const float a = inL ? inL[i] : 0.f, b = inR ? inR[i] : a;
            ai[i] = as_.in == 0 ? a : as_.in == 1 ? b : 0.5f * (a + b);
        }
        asCapture(ai, nullptr, n);
    }
    bool fxGot = false, tGot[kFxTracks] = {false, false};
    if (fxw_) {
        fxw_->audioCpu.store(sched_getcpu(), std::memory_order_relaxed);
        const int st = fxw_->state.load(std::memory_order_acquire);
        if (st == 2 && fxw_->n == n) {
            if (fxw_->mainOn) {
                std::copy(fxw_->out[0].begin(), fxw_->out[0].begin() + n, wet_[0].begin());
                std::copy(fxw_->out[1].begin(), fxw_->out[1].begin() + n, wet_[1].begin());
                fxGot = true;
            }
            for (int k = 0; k < kFxTracks; ++k)
                if (fxw_->tOn[k]) {
                    std::copy(fxw_->tout[k][0].begin(), fxw_->tout[k][0].begin() + n, twet_[k][0].begin());
                    std::copy(fxw_->tout[k][1].begin(), fxw_->tout[k][1].begin() + n, twet_[k][1].begin());
                    tGot[k] = true;
                }
            fxw_->state.store(0, std::memory_order_release);
        } else if (st == 2) fxw_->state.store(0, std::memory_order_release);
        else if (st == 1) ++fxw_->overruns;          // still busy: this block without its output
    }
    float *ch[8], *tc[8];
    for (int c = 0; c < 8; ++c) {
        ch[c] = ch_[c].data();
        tc[c] = tc_[c].data();
        std::fill(ch[c], ch[c] + n, 0.f);
    }
    float *s3l = s3_[0].data(), *s3r = s3_[1].data();
    std::fill(s3l, s3l + n, 0.f);
    std::fill(s3r, s3r + n, 0.f);
    bool any = false, send3 = false;
    bool tOn[kFxTracks];
    for (int t = 0; t < kFxTracks; ++t) {
        tOn[t] = fxt_[t].on();
        if (tOn[t]) { std::fill(fs_[t][0].begin(), fs_[t][0].begin() + n, 0.f); std::fill(fs_[t][1].begin(), fs_[t][1].begin() + n, 0.f); }
    }
    for (int k = 0; k <= kTracks; ++k) {             // the tracks, then the preview slot (eps_host_preview)
        Track &T = k < kTracks ? tracks_[k] : preview_;
        Sampler *s = T.sampler.get();
        if (!s && !T.plug) continue;
        if (T.plug) {
            // a plugin: its stereo out onto one chip pair (as eps~): WS BUS / DRY to DRY (6), FX1
            // (0), AUX (2); the effect off: AUX
            static const int kPair[4] = {6, 0, 6, 2};
            const int pr = !T.fx ? 2 : kPair[std::clamp(T.out, 0, 3)];
            for (int c = 0; c < 8; ++c) std::fill(tc[c], tc[c] + n, 0.f);
            T.plug->process(tc[pr], tc[pr + 1], n);
            if (as_.on && !as_.ext && k == as_.track) asCapture(tc[pr], tc[pr + 1], n);   // AUTO SAMPLE: dry
        } else {
            // the buses: 0 FX1 1 FX2 2 DRY 3 AUX, -1 as the wavesamples say
            s->setBusOverride(!T.fx ? 3 : T.out == kOutFx1 ? 0 : T.out == kOutDry ? 2 : T.out == kOutAux ? 3 : -1);
            s->processChannels(tc, n);
        }
        any = true;
        if (T.drive || driveK_[k] > 0.f) {
            // OVERDRIVE (insert, before volume and pan): the LXR-02 channel distortion
            // (balticbang fx_core.h, from the LXR-02 firmware's distortion.c, GPL-3.0):
            // y = (1 + k) x / (1 + k |x|), k = 2 s / (1 - s), s = drive / 127 - 1/128; the shape
            // glides (one pole, 0.01 a sample at 44.1 kHz) as on the drum channels; on every
            // bus of the track (its four stereo channels apart, so the effect buses stay)
            float target = 0.f;
            if (T.drive) {
                const float sh = float(T.drive) / 127.f - 0.0078125f;
                target = 2.f * sh / (1.f - sh);
            }
            const float rc = 1.f - std::pow(0.99f, 44100.f / cfg_.sampleRate);
            float kk = driveK_[k];
            for (int i = 0; i < n; ++i) {
                kk += rc * (target - kk);
                const float a = 1.f + kk;
                for (int c = 0; c < 8; ++c) {
                    const float x = tc[c][i];
                    tc[c][i] = a * x / (1.f + kk * std::fabs(x));
                }
            }
            driveK_[k] = kk < 1e-4f && !T.drive ? 0.f : kk;
        }
        // INSERT 1 / 2, after the drive, before volume and pan; always the modulations first, then
        // the dynamics (VARIMU, BUTTERCOMP2), whichever slot holds them (Peter 2026-12-23)
        for (int pass = 0; pass < 4; ++pass) {
            const int sl = pass & 1;
            if (!T.ins[sl] || insertDynamics(T.ins[sl]) != (pass >= 2)) continue;
            for (int c = 0; c < 4; ++c) {
                InsertFx *f = insFx_[k][sl][c].get();
                if (!f) continue;
                const float *a = tc[2 * c], *b = tc[2 * c + 1];
                bool sig = false;
                for (int i = 0; i < n && !sig; ++i) sig = a[i] != 0.f || b[i] != 0.f;
                int &idle = insIdle_[k][sl][c];
                idle = sig ? 0 : std::min(idle + n, 1 << 30);
                if (idle > int(2.f * cfg_.sampleRate)) continue;   // its tail is over: rests
                f->set(T.ins[sl], T.insp[sl], T.insmix[sl]);
                f->process(tc[2 * c], tc[2 * c + 1], n);
            }
        }
        const float gv = trackGain(T.vol);
        const float gl = (T.pan > 0 ? 1.f - T.pan / 64.f : 1.f) * gv, gr = (T.pan < 0 ? 1.f + T.pan / 64.f : 1.f) * gv;
        for (int t = 0; t < kFxTracks; ++t)          // SEND 1 / 2: the effect tracks
            if (tOn[t] && T.send[t]) {
                const float sg = T.send[t] / 127.f;
                float *fl = fs_[t][0].data(), *fr = fs_[t][1].data();
                for (int i = 0; i < n; ++i) {
                    fl[i] += (tc[0][i] + tc[2][i] + tc[4][i] + tc[6][i]) * gl * sg;
                    fr[i] += (tc[1][i] + tc[3][i] + tc[5][i] + tc[7][i]) * gr * sg;
                }
            }
        if (T.fx && T.send[2]) {                     // SEND 3: bus 1 of the EPS effect
            send3 = true;
            const float sg = T.send[2] / 127.f;
            for (int i = 0; i < n; ++i) {
                s3l[i] += (tc[0][i] + tc[2][i] + tc[4][i] + tc[6][i]) * gl * sg;
                s3r[i] += (tc[1][i] + tc[3][i] + tc[5][i] + tc[7][i]) * gr * sg;
            }
        }
        for (int c = 0; c < 8; ++c) {
            const float gg = c & 1 ? gr : gl;
            for (int i = 0; i < n; ++i) ch[c][i] += tc[c][i] * gg;
        }
    }
    const bool esp = any && fx_.m.loaded();
    float *el = wet_[0].data(), *er = wet_[1].data();
    bool wetHere = false;                            // el, er hold the effect's output
    static const int kIn[6] = {0, 1, 4, 5, 6, 7};
    const float *in6[6];
    for (int k = 0; k < 6; ++k) in6[k] = ch[kIn[k]];
    if (esp && send3) {
        for (int i = 0; i < n; ++i) { tmp_[0][size_t(i)] = ch[0][i] + s3l[i]; tmp_[1][size_t(i)] = ch[1][i] + s3r[i]; }
        in6[0] = tmp_[0].data();
        in6[1] = tmp_[1].data();
    }
    if (fxw_) {
        wetHere = fxGot;
        if (cfg_.fxWait && !fxGot && fxw_->state.load(std::memory_order_acquire) == 1) {   // offline: wait for it
            while (fxw_->state.load(std::memory_order_acquire) == 1) {}
        }
        const bool tAny = tOn[0] || tOn[1];
        if ((esp || tAny) && fxw_->state.load(std::memory_order_acquire) == 0) {   // done by the next render
            fxw_->mainOn = esp;
            if (esp) for (int k = 0; k < 6; ++k) std::copy(in6[k], in6[k] + n, fxw_->in[k].begin());
            for (int t = 0; t < kFxTracks; ++t) {
                fxw_->tOn[t] = tOn[t];
                if (tOn[t]) for (int c = 0; c < 2; ++c) std::copy(fs_[t][c].begin(), fs_[t][c].begin() + n, fxw_->tin[t][c].begin());
            }
            fxw_->n = n;
            fxw_->state.store(1, std::memory_order_release);
        }
    } else {
        if (esp) {
            fx_.process(cfg_.sampleRate, in6, n, el, er);
            wetHere = true;
        }
        for (int t = 0; t < kFxTracks; ++t)
            if (tOn[t]) {
                const float *in[6] = {fs_[t][0].data(), fs_[t][1].data(), zero_.data(), zero_.data(), zero_.data(), zero_.data()};
                fxtProcess(t, in, n, twet_[t][0].data(), twet_[t][1].data());
                tGot[t] = true;
            }
    }
    if (esp || wetHere) {
        for (int i = 0; i < n; ++i) {               // 0, 4, 6 went into the ESP, 2 (DRY, AUX) past it
            const float wl = wetHere ? el[i] : 0.f, wr = wetHere ? er[i] : 0.f;
            l[i] = (esp ? wl : wl + ch[0][i] + ch[4][i] + ch[6][i]) + ch[2][i];
            r[i] = (esp ? wr : wr + ch[1][i] + ch[5][i] + ch[7][i]) + ch[3][i];
        }
    } else {
        for (int i = 0; i < n; ++i) {
            l[i] = ch[0][i] + ch[2][i] + ch[4][i] + ch[6][i];
            r[i] = ch[1][i] + ch[3][i] + ch[5][i] + ch[7][i];
        }
    }
    for (int t = 0; t < kFxTracks; ++t)              // the effect tracks' returns
        if (tGot[t] && !fxt_[t].bypass) {
            const float g = fxt_[t].ret / 127.f;
            for (int i = 0; i < n; ++i) { l[i] += twet_[t][0][i] * g; r[i] += twet_[t][1][i] * g; }
        }
    if (sampling && rec_.input == 3) {               // RESAMPLE: the main out (L+R, L or R)
        for (int i = 0; i < n; ++i) rin[i] = rec_.rsOut == 1 ? l[i] : rec_.rsOut == 2 ? r[i] : 0.5f * (l[i] + r[i]);
        recBlock(rin, n);
    } else if (sampling && rec_.monitor && (inL || inR)) {
        for (int i = 0; i < n; ++i) { l[i] += rin[i]; r[i] += rin[i]; }
    }
}

void Host::tick(double nowMs) {
    // Only what the audio thread reads takes the lock (the samplers, the mixer, the effects):
    // the surface's state, the trash and the pictures belong to the control thread alone. Every
    // lock taken is a chance for render() to find it held and leave a block silent.
    {   // this (the control) thread off the audio thread's core: there the audio thread would
        // interrupt it while it holds the lock, and find the lock held
        const int ac = audioCpu_.load(std::memory_order_relaxed);
        const int cores = int(std::thread::hardware_concurrency());
        if (ac >= 0 && ac != controlAvoids_ && cores > 1) {
            controlAvoids_ = ac;
            cpu_set_t set;
            CPU_ZERO(&set);
            for (int c = 0; c < cores; ++c) if (c != ac) CPU_SET(c, &set);
            pthread_setaffinity_np(pthread_self(), sizeof set, &set);
        }
    }
    insEnsure();
    p8Tick();
    twTick(nowMs);
    asTick(nowMs);
    send(lcx_.poll(nowMs));
    std::vector<std::unique_ptr<Sampler>> trash;
    trash.swap(trash_);                              // (filled by this thread only)
    flush();
    trash.clear();
    nowMs_ = nowMs;
    gfxTick(nowMs);
    if (lcx_.legend > 0 && lcx_.mode == Lcx3::Edit && nowMs - pulseMs_ >= 250.0) {   // the legend row pulses
        pulseMs_ = nowMs;
        lcx_.pulse = !lcx_.pulse;
        leds(false);
        flush();
    }
    if (bankReq_) {                                  // a bank to load (OPEN twice on it)
        bankReq_ = false;
        std::string err;
        const bool ok = bankLoad(bankReqPath_, bankReqIndex_, err);
        {
            std::lock_guard<std::mutex> g(mu_);
            const std::string n = bankName_.empty() ? std::string("BANK") : bankName_;
            if (!ok) show("LOAD BANK", "FAILED", err);
            else show("BANK " + n, "LOADED", err);
        }
        say(ok ? "bank " + bankName_ + (err.empty() ? "" : " " + err) : "bank: " + err);
        flush();
    }
    if (perfSaveReq_) {                              // a performance to save (Record twice in PERFS)
        perfSaveReq_ = false;
        std::string name, err;
        const bool ok = perfSave(name, err);
        {
            std::lock_guard<std::mutex> g(mu_);
            if (ok) {
                listDir();
                for (size_t i = 0; i < items_.size(); ++i) if (items_[i].name == name) pick_ = int(i);
                show("PERFS", "SAVED", name);
            } else show("PERFS", "SAVE FAILED", err);
        }
        if (ok) say("saved performance " + name);
        flush();
    }
    if (nowMs - plugTickMs_ >= 5.0) { plugTickMs_ = nowMs; plugTick(nowMs); flush(); }
    if (ptKeyNew_) {
        { std::lock_guard<std::mutex> g(mu_); ptKeyNew_ = false; cmdShow(); }
        flush();
    }
    const int recSt = rec_.state.load();
    if (rs_.on) { rsTick(nowMs); flush(); }
    else if (recSt == kRecPlacing) { recPlace(); flush(); }
    else if (recSt != kRecOff && nowMs - rec_.shownMs >= 100.0) {   // the level, 10 times a second
        rec_.shownMs = nowMs;
        { std::lock_guard<std::mutex> g(mu_); recShow(false); }
        flush();
    }
    {   // the surface moved on (mode, menu, selection, page, folder): the session follows
        std::string ui = uiState();
        if (ui != uiLast_) { uiLast_ = std::move(ui); sessionDirty_ = true; dirtyMs_ = -1; }
    }
    if (sessionDirty_) {                             // written a second after the last change
        if (dirtyMs_ < 0) dirtyMs_ = nowMs;
        else if (nowMs - dirtyMs_ >= 1000.0) { sessionDirty_ = false; dirtyMs_ = -1; saveSession(); }
    }
    // the compiled effect: asked for every 100 ms (the compiler works in the background)
    if (espc_ && fx_.m.loaded() && !fx_.m.esp().usingCompiled() && nowMs - espAskMs_ >= 100.0) {
        espAskMs_ = nowMs;
        // the effect as native code once compiled (in the background, cached); install takes
        // the lock: the chip runs on the audio thread
        std::lock_guard<std::mutex> g(mu_);
        if (fxw_ && fxw_->state.load(std::memory_order_acquire) == 1) {
            espAskMs_ = nowMs - 100.0;               // busy: again at the next tick
        } else if (!fx_.m.loaded()) {
        } else if (espc_->install(fx_.m.esp())) {
            say("effect " + fx_.m.name() + ": native code");
        } else if (!espTold_ && espc_->status(fx_.m.esp().program().key) == 3) {
            espTold_ = true;
            say("effect not compiled (the interpreter runs): " + espc_->lastError());
        }
    }
    bool tWant = false;                              // an effect track's effect not yet native code
    for (FxTrack &t : fxt_) tWant = tWant || (t.run.m.loaded() && !t.run.m.esp().usingCompiled() && !t.espTold);
    if (espc_ && tWant && nowMs - espAskMs2_ >= 100.0) {   // the effect tracks' effects as native code
        espAskMs2_ = nowMs;
        std::lock_guard<std::mutex> g(mu_);
        if (!fxw_ || fxw_->state.load(std::memory_order_acquire) != 1)
            for (FxTrack &t : fxt_) {
                if (!t.run.m.loaded() || t.run.m.esp().usingCompiled()) continue;
                if (espc_->install(t.run.m.esp())) say("FX track " + t.run.m.name() + ": native code");
                else if (!t.espTold && espc_->status(t.run.m.esp().program().key) == 3) {
                    t.espTold = true;
                    say("FX track effect not compiled: " + espc_->lastError());
                }
            }
    }
    bool anyFx = fx_.m.loaded();
    for (const FxTrack &t : fxt_) anyFx = anyFx || t.run.m.loaded();
    if (anyFx && nowMs - fxTickMs_ >= 13.0) {        // the effects' real-time routine, ~77 Hz
        fxTickMs_ = nowMs;
        std::lock_guard<std::mutex> g(mu_);
        if (!fxw_ || fxw_->state.load(std::memory_order_acquire) != 1) {
            if (fx_.m.loaded()) fx_.m.tick();
            for (FxTrack &t : fxt_) if (t.run.m.loaded()) t.run.m.tick();
        } else fxTickMs_ = nowMs - 13.0;             // busy: again at the next tick
    }
}

}  // namespace eps

namespace eps {

// the engines of the inserts chosen: made here (the control thread), put in place under the lock
void Host::insEnsure() {
    for (int k = 0; k <= kTracks; ++k) {
        const Track &T = k < kTracks ? tracks_[k] : preview_;
        for (int sl = 0; sl < 2; ++sl) {
            if (!T.ins[sl] || insFx_[k][sl][0]) continue;
            std::unique_ptr<InsertFx> made[4];
            for (auto &m : made) m.reset(new InsertFx(cfg_.sampleRate, 256));
            std::lock_guard<std::mutex> g(mu_);
            for (int c = 0; c < 4; ++c) { insFx_[k][sl][c] = std::move(made[c]); insIdle_[k][sl][c] = 1 << 30; }
        }
    }
}

void Host::insSet(Track &T, int slot, int type) {
    type = insertValid(type);                        // (the retired COMP: OFF)
    T.ins[slot] = type;
    std::copy(insertDef(type).preset, insertDef(type).preset + 4, T.insp[slot]);
}

}  // namespace eps
