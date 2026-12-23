// eps_host_session — what the native host keeps between runs, and SAVE.
//
// The session (HostConfig::session, e.g. /root/eps-native/epsp-session.txt) is written by
// itself about a second after a change (an instrument loaded or saved, the mixer, MIDI channels,
// the engine) and read at the start: every track gets its instrument and settings back. One line
// per track, tab-separated:
//   track <n 1-16> <ch> <vol> <pan> <send1> <send2> <send3> <out> <fx> <mout> <engine> <index> <trigger> <file>
// plus "selected <n>", "fx <mode> <bank file>", "drive <track> <0-127>",
// "ins <track> <1|2> <type> <p1> <p2> <p3> <p4> [<mix>]" (INSERT 1 / 2, eps_insert.h), per effect track
//   fxtrack <k 1-2> <rom effect, -1 none> <return> <bypass> <effect file (#entry inside an image)>
//   fxnative <k 1-2> <type 1-4> <preset> <place of each control...>   (after its fxtrack line)
// and per plugin track "plugin <k> <name> <preset, -1 none>", "prand <k> <kind> <seed>" (a random
// patch) and "pset <k> <parameter> <0-127>"
// (the parameters turned since the preset)
// The instruments themselves are not in it: edits are lost unless saved (also FX track edits).
//
// SAVE (Record in TRACK MODE, pressed twice within 3 s): the selected track's instrument as it
// is now, as an EFE. Loaded from an EFE: that file is replaced. From an image (EDE, IMG ...):
// a new <NAME>.efe in the image's folder (writing into images is not native yet).
#include "eps_host.h"
#include "eps_imgwrite.h"
#include "eps_fs.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <map>
#include <sys/stat.h>
#include <sstream>

namespace eps {

namespace {
std::string lowerExt(const std::string &p) {
    const size_t d = p.rfind('.');
    std::string e = d == std::string::npos ? "" : p.substr(d + 1);
    for (char &c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e;
}
bool isDirPath(const std::string &p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
std::string fileSafe(std::string n) {
    while (!n.empty() && n.back() == ' ') n.pop_back();
    for (char &c : n)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '+' || c == '.')) c = '_';
    return n.empty() ? "INSTRUMENT" : n;
}
}  // namespace

void Host::changed() {
    sessionDirty_ = true;
    dirtyMs_ = -1;
    tracks_[sel_].check = true;                      // the selected track may have been edited
}

// ---- the state as it was: work copies of edited instruments, the surface -------------------

std::string Host::workDir() const {
    const size_t sl = cfg_.session.find_last_of('/');
    return (sl == std::string::npos ? std::string(".") : cfg_.session.substr(0, sl)) + "/epsp-work";
}

// The instrument as the EPS file holds it, plus what the .epsx holds (FNV-1a 64).
uint64_t Host::instHash(const Instrument &in) {
    std::vector<uint8_t> d;
    std::string err;
    if (!encodeInstrument(in, d, err)) return 1;
    const std::string x = extensionText(in) + "|" + in.name;
    uint64_t h = 1469598103934665603ull;
    for (uint8_t b : d) { h ^= b; h *= 1099511628211ull; }
    for (char c : x) { h ^= uint8_t(c); h *= 1099511628211ull; }
    return h ? h : 2;
}

// An instrument that differs from its file goes to a work copy (epsp-work/T<n>.efe, with its
// .epsx); one back as it was loaded or saved, or a track emptied, loses it. Only this (the
// control) thread changes instruments, so they are read here without the lock.
void Host::workUpdate() {
    for (int k = 0; k < kTracks; ++k) {
        Track &T = tracks_[k];
        const Sampler *s = T.sampler.get();
        if (!T.check && s == T.seen) continue;
        T.check = false;
        T.seen = s;
        const std::string path = workDir() + "/T" + std::to_string(k + 1) + ".efe";
        if (!s) {
            if (!T.work.empty()) { std::remove(T.work.c_str()); std::remove((T.work + ".epsx").c_str()); T.work.clear(); }
            continue;
        }
        const Instrument &in = s->instrument();
        const uint64_t h = instHash(in);
        if (h == T.cleanHash) {                      // as its file: no work copy
            if (!T.work.empty()) { std::remove(T.work.c_str()); std::remove((T.work + ".epsx").c_str()); T.work.clear(); }
            T.workHash = 0;
            continue;
        }
        if (h == T.workHash && !T.work.empty()) continue;
        std::vector<uint8_t> data;
        std::string err;
        if (!encodeInstrument(in, data, err)) continue;
        mkdir(workDir().c_str(), 0755);
        const std::string tmp = path + ".new";
        if (!writeEfe(tmp, in.name, kInstrument, data, err) || std::rename(tmp.c_str(), path.c_str()) != 0) {
            say("work copy T" + std::to_string(k + 1) + ": " + err);
            continue;
        }
        const std::string ext = extensionText(in);
        if (ext.empty()) std::remove((path + ".epsx").c_str());
        else std::ofstream(path + ".epsx") << ext;
        T.work = path;
        T.workHash = h;
    }
}

// What the surface showed: mode, EDIT menu, layer, WS, envelope, mixer page, the folder.
std::string Host::uiState() const {
    std::ostringstream o;
    o << (lcx_.mode == Lcx3::Edit ? 2 : 1) << '\t' << lcx_.current().id << '\t' << editor_.layer << '\t' << editor_.ws
      << '\t' << lcx_.env << '\t' << lcx_.mixPage << '\t' << dir_;
    return o.str();
}

void Host::saveSession() {
    if (cfg_.session.empty()) return;
    workUpdate();                                    // (this thread alone changes instruments)
    mkdir(workDir().c_str(), 0755);
    const std::string text = sessionText(nullptr, workDir() + "/");
    const std::string tmp = cfg_.session + ".new";
    {
        std::ofstream f(tmp);
        if (!f) { say("session: cannot write " + tmp); return; }
        f << text;
    }
    if (std::rename(tmp.c_str(), cfg_.session.c_str()) != 0) say("session: cannot write " + cfg_.session);
}

// The state as text (the session, a performance); work: the work copies to name instead of
// the tracks' own (a performance keeps copies of its own), nullptr: the tracks' own.
std::string Host::sessionText(const std::map<int, std::string> *work, const std::string &fxPrefix) {
    std::ostringstream o;
    std::vector<std::pair<std::string, std::vector<uint8_t>>> copies;   // the effects' copies to write
    {
        std::lock_guard<std::mutex> g(mu_);
        fxPark();                                    // FX EDIT's changes into their places first
        for (int k = 0; k < kTracks; ++k) {          // before its track line: loaded in place of the file
            if (!tracks_[k].sampler || tracks_[k].work.empty()) continue;
            std::string w = tracks_[k].work;
            if (work) { auto it = work->find(k); if (it == work->end()) continue; w = it->second; }
            o << "work\t" << k + 1 << '\t' << w << '\n';
        }
        for (int k = 0; k < kTracks; ++k) {
            const Track &T = tracks_[k];
            if (!T.sampler && !T.plug && T.work.empty() && T.channel == k + 1 && T.vol == 127 && T.pan == 0 && !T.send[0] && !T.send[1] &&
                !T.send[2] && T.out == kOutWs && T.fx && !T.mout && T.trigger == 1 && !T.drive &&
                !T.ins[0] && !T.ins[1])
                continue;                            // an empty track as it starts
            o << "track\t" << k + 1 << '\t' << T.channel << '\t' << T.vol << '\t' << T.pan << '\t' << T.send[0]
              << '\t' << T.send[1] << '\t' << T.send[2] << '\t' << T.out << '\t' << (T.fx ? 1 : 0) << '\t' << T.mout
              << '\t' << (T.sampler ? T.sampler->engine() : 0) << '\t' << T.index << '\t' << T.trigger << '\t'
              << (T.sampler ? T.file : "")
              << '\n';
        }
        o << "selected\t" << sel_ + 1 << '\n';
        o << "ui\t" << uiState() << '\n';
        for (int k = 0; k < kTracks; ++k)
            if (tracks_[k].drive) o << "drive\t" << k + 1 << '\t' << tracks_[k].drive << '\n';
        for (int k = 0; k < kTracks; ++k)             // INSERT 1 / 2: type and parameters
            for (int sl = 0; sl < 2; ++sl)
                if (tracks_[k].ins[sl]) {
                    const int *p = tracks_[k].insp[sl];
                    o << "ins\t" << k + 1 << '\t' << sl + 1 << '\t' << tracks_[k].ins[sl] << '\t' << p[0] << '\t'
                      << p[1] << '\t' << p[2] << '\t' << p[3] << '\t' << tracks_[k].insmix[sl] << '\n';
                }
        browseKeep();                                // where the browser was, per track: item, folder
        for (int k = 0; k < kTracks; ++k)
            if (!tracks_[k].bdir.empty()) o << "browser\t" << k + 1 << '\t' << tracks_[k].bpick << '\t' << tracks_[k].bdir << '\n';
        for (int k = 0; k < kTracks; ++k)             // MIDI SEND, LOCAL, MIDI PORT (written when not the defaults)
            if (!tracks_[k].msend || !tracks_[k].local || tracks_[k].mport)
                o << "midisend\t" << k + 1 << '\t' << int(tracks_[k].msend) << '\t' << int(tracks_[k].local) << '\t'
                  << tracks_[k].mport << '\n';
        for (int k = 0; k < kTracks; ++k)             // the pads' notes (ROOT, SCALE)
            if (tracks_[k].root || tracks_[k].scale || tracks_[k].oct)
                o << "scale\t" << k + 1 << '\t' << tracks_[k].root << '\t' << tracks_[k].scale << '\t' << tracks_[k].oct << '\n';
        for (int k = 0; k < kTracks; ++k) {
            const Track &T = tracks_[k];
            if (!T.plug) continue;
            o << "plugin\t" << k + 1 << '\t' << T.plug->name() << '\t' << T.pidx << '\n';
            if (T.prkind >= 0) o << "prand\t" << k + 1 << '\t' << T.prkind << '\t' << T.prseed << '\n';
            for (const auto &kv : T.pset) o << "pset\t" << k + 1 << '\t' << kv.first << '\t' << kv.second << '\n';
        }
        o << "fx\t" << fxMode_ << '\t' << fxBankFile_ << '\n';
        if (!fxBank_.empty() && (fxBankDirty_ || fxBankFile_.empty())) {   // the bank effect as it is
            const std::string p = fxPrefix + "BANKFX.efe";
            o << "fxbank\t" << p << '\n';
            copies.push_back({p, fxBank_});
        }
        for (int k = 0; k < kFxTracks; ++k) {
            const FxTrack &t = fxt_[k];
            o << "fxtrack\t" << k + 1 << '\t' << t.rom << '\t' << t.ret << '\t' << (t.bypass ? 1 : 0) << '\t'
              << (t.rom < 0 ? t.filePath : "") << '\n';
            if (t.edited && !t.loaded.empty()) {       // its EPS effect as FX EDIT left it
                std::vector<uint8_t> b = t.run.m.loaded() ? t.run.m.block() : t.loaded;
                const std::string p = fxPrefix + "FXT" + std::to_string(k + 1) + ".efe";
                o << "fxtwork\t" << k + 1 << '\t' << p << '\n';
                copies.push_back({p, b});
            }
            if (t.nfx) {
                o << "fxnative\t" << k + 1 << '\t' << t.type << '\t' << t.nfx->preset();
                for (int i = 0; i < t.nfx->def().n; ++i) o << '\t' << t.nfx->place(i);
                o << '\n';
            }
        }
    }
    for (const auto &c : copies) {                   // (written only when changed)
        uint64_t h = 1469598103934665603ull;
        for (uint8_t b : c.second) h = (h ^ b) * 1099511628211ull;
        auto it = fxCopyHash_.find(c.first);
        if (it != fxCopyHash_.end() && it->second == h) continue;
        std::string err, n = blockName(c.second);
        if (n.empty()) n = "EFFECT";
        if (writeEfe(c.first, n, kPlusFx, c.second, err)) fxCopyHash_[c.first] = h;
        else say("session: " + err);
    }
    return o.str();
}

void Host::loadSession() {
    if (cfg_.session.empty()) return;
    loadState(cfg_.session, false);
}

// The state from a file: the session (at the start), or a performance (perf: on the cleared
// state; its surface line is not taken, its instrument copies stay its own: the tracks get
// work copies of their own).
void Host::loadState(const std::string &path, bool perf) {
    std::ifstream f(path);
    std::string line, ui;
    int selected = 1;
    std::map<int, std::string> work;                 // track -> its work copy
    std::map<int, std::pair<std::string, std::string>> places;   // track -> browser item, folder
    while (std::getline(f, line)) {
        std::istringstream s(line);
        std::string what;
        s >> what;
        if (what == "selected") { s >> selected; continue; }
        if (what == "work") {
            int k = 0;
            std::string p;
            s >> k;
            std::getline(s >> std::ws, p);
            if (k >= 1 && k <= kTracks) work[k - 1] = p;
            continue;
        }
        if (what == "ui") { if (!perf) std::getline(s >> std::ws, ui); continue; }
        if (what == "fx") {
            int m = 1;
            s >> m;
            std::string bank;
            std::getline(s >> std::ws, bank);
            for (size_t i = 0; i < fxFiles_.size(); ++i)
                if (!bank.empty() && fxFiles_[i].path == bank) { fxFilePick_ = int(i); std::string err; fxLoadFile(int(i), err); }
            fxMode_ = std::clamp(m, 0, 2 + int(romFx_.size()));
            continue;
        }
        if (what == "midisend") {
            int k = 0, sd = 1, lc = 1, pt = 0;
            s >> k >> sd >> lc >> pt;
            if (k >= 1 && k <= kTracks) {
                std::lock_guard<std::mutex> g(mu_);
                tracks_[k - 1].msend = sd != 0;
                tracks_[k - 1].local = lc != 0;
                tracks_[k - 1].mport = std::clamp(pt, 0, 3);
            }
            continue;
        }
        if (what == "browser") {                     // where the browser was on a track
            int k = 0;
            std::string pick, dir;
            s >> k;
            s.get();
            std::getline(s, pick, '\t');
            std::getline(s, dir);
            if (k >= 1 && k <= kTracks && !dir.empty()) places[k - 1] = {pick, dir};
            continue;
        }
        if (what == "scale") {
            int k = 0, r = 0, sc = 0, oc = 0;
            s >> k >> r >> sc;
            if (s && !(s >> oc)) oc = 0;             // (OCTAVE: newer sessions)
            if (k >= 1 && k <= kTracks) {
                tracks_[k - 1].root = std::clamp(r, -12, 12);
                tracks_[k - 1].scale = std::clamp(sc, 0, 15);
                tracks_[k - 1].oct = std::clamp(oc, -3, 3);
            }
            continue;
        }
        if (what == "fxbank" || what == "fxtwork") {   // an effect as it was edited (an EFE of its own)
            int k = 0;
            if (what == "fxtwork") s >> k;
            std::string p;
            std::getline(s >> std::ws, p);
            std::vector<uint8_t> d;
            {
                std::ifstream f(p, std::ios::binary);
                d.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
            }
            if (d.size() < 512 + 0x100) { say("session: cannot read " + p); continue; }
            d.erase(d.begin(), d.begin() + 512);
            const uint32_t len = (uint32_t(d[2] << 8 | d[3]) >> 4) << 12 | (uint32_t(d[0] << 8 | d[1]) >> 4);
            if (len >= 0x100 && len <= d.size()) d.resize((len + 1) & ~1u);
            std::lock_guard<std::mutex> g(mu_);
            if (what == "fxbank") {
                fxBank_ = d;
                if (fxBankName_.empty()) fxBankName_ = blockName(d);
                fxBankDirty_ = true;
                fxLoaded_.clear();                   // (played anew)
            } else if (k >= 1 && k <= kFxTracks) {
                fxtLoad(k - 1, d);
                fxt_[k - 1].edited = true;
            }
            continue;
        }
        if (what == "plugin") {                      // (after its track line: the settings stay)
            int k = 0, pi = -1;
            std::string nm;
            s >> k >> nm >> pi;
            if (nm == "pdoly8") nm = "poly800";      // (its name before 2026-12-23)
            std::string err;
            if (k < 1 || k > kTracks || !setPlugin(k - 1, nm, err) || (pi >= 0 && !plugPreset(k - 1, pi, err)))
                say("session: plugin " + nm + ": " + err);
            continue;
        }
        if (what == "prand") {                       // a random patch: the same seed, the same patch
            int k = 0, kind = -1;
            unsigned seed = 0;
            s >> k >> kind >> seed;
            std::string err;
            if (k >= 1 && k <= kTracks && !plugRandom(k - 1, kind, seed, err)) say("session: random: " + err);
            continue;
        }
        if (what == "pset") {
            int k = 0, v = 0;
            std::string nm;
            s >> k >> nm >> v;
            std::lock_guard<std::mutex> g(mu_);
            if (k < 1 || k > kTracks || !tracks_[k - 1].plug) continue;
            Track &T = tracks_[k - 1];
            T.plug->param(nm, std::clamp(v, 0, 127));
            T.pset[nm] = std::clamp(v, 0, 127);
            continue;
        }
        if (what == "drive") {
            int k = 0, v = 0;
            s >> k >> v;
            std::lock_guard<std::mutex> g(mu_);
            if (k >= 1 && k <= kTracks) tracks_[k - 1].drive = std::clamp(v, 0, 127);
            continue;
        }
        if (what == "ins") {
            int k = 0, sl = 0, type = 0, p[4] = {0, 0, 0, 0}, mx = 127;
            s >> k >> sl >> type >> p[0] >> p[1] >> p[2] >> p[3];
            const bool got = bool(s);
            if (got && !(s >> mx)) mx = 127;
            std::lock_guard<std::mutex> g(mu_);
            if (k < 1 || k > kTracks || sl < 1 || sl > 2) continue;
            Track &T = tracks_[k - 1];
            insSet(T, sl - 1, type);
            if (got) for (int i = 0; i < 4; ++i) T.insp[sl - 1][i] = std::clamp(p[i], 0, 127);
            T.insmix[sl - 1] = std::clamp(mx, 0, 127);
            continue;
        }
        if (what == "fxnative") {
            int k = 0, type = 0, pre = 0;
            s >> k >> type >> pre;
            if (k < 1 || k > kFxTracks) continue;
            std::lock_guard<std::mutex> g(mu_);
            fxtSetType(k - 1, type);
            NativeFx *f = fxt_[k - 1].nfx.get();
            if (!f) continue;
            f->setPreset(pre);
            int v = 0;
            for (int i = 0; i < f->def().n && (s >> v); ++i) f->setPlace(i, v);
            continue;
        }
        if (what == "fxtrack") {
            int k = 0, rom = -1, ret = 100, byp = 0;
            s >> k >> rom >> ret >> byp;
            std::string file;
            std::getline(s >> std::ws, file);
            if (k < 1 || k > kFxTracks) continue;
            std::lock_guard<std::mutex> g(mu_);
            FxTrack &t = fxt_[k - 1];
            t.ret = std::clamp(ret, 0, 127);
            t.bypass = byp != 0;
            std::vector<uint8_t> block;
            if (rom >= 0 && size_t(rom) < romFx_.size()) {
                const RomEffect &r = romFx_[size_t(rom)];
                if (r.offset + r.size <= rom_.size()) block.assign(rom_.begin() + long(r.offset), rom_.begin() + long(r.offset + r.size));
                t.rom = rom;
            } else if (!file.empty()) {
                for (size_t i = 0; i < fxFiles_.size(); ++i) {
                    const FxFile &ff = fxFiles_[i];
                    if (ff.path + (ff.entry >= 0 ? "#" + std::to_string(ff.entry) : "") != file) continue;
                    std::string err;
                    if (fxReadFile(int(i), block, err)) {
                        t.rom = -1; t.file = int(i); t.fileName = ff.name; t.filePath = file;
                    }
                    break;
                }
            }
            fxtLoad(k - 1, block);
            continue;
        }
        if (what != "track") continue;
        int n = 0, ch = 0, vol = 127, pan = 0, s1 = 0, s2 = 0, s3 = 0, out = 0, fx = 1, mout = 0, engine = 0, index = 0, trig = 1;
        s >> n >> ch >> vol >> pan >> s1 >> s2 >> s3 >> out >> fx >> mout >> engine >> index >> trig;
        std::string file;
        std::getline(s >> std::ws, file);            // the rest: the path (may hold spaces)
        if (n < 1 || n > kTracks) continue;
        const int k = n - 1;
        const auto wk = work.find(k);
        if (wk != work.end()) {                      // the edited instrument; its file stays its file
            std::string err;
            if (load(k, wk->second, 0, err)) {
                std::lock_guard<std::mutex> g(mu_);
                Track &T = tracks_[k];
                T.workHash = T.cleanHash;
                T.cleanHash = 0;
                T.work = perf ? "" : wk->second;      // (a performance's copy is never removed)
                if (perf) T.workHash = 0;
                T.file = file;
                T.index = index;
                T.seen = T.sampler.get();
                T.check = perf;
            } else say("session: T" + std::to_string(n) + " work copy: " + err);
        } else if (!file.empty()) {
            std::string err;
            if (!load(k, file, index, err)) say("session: T" + std::to_string(n) + " " + file + ": " + err);
        }
        std::lock_guard<std::mutex> g(mu_);
        Track &T = tracks_[k];
        T.channel = ch; T.vol = vol; T.pan = pan; T.send[0] = s1; T.send[1] = s2; T.send[2] = s3;
        T.out = out; T.fx = fx != 0; T.mout = mout; T.trigger = trig > 4 ? (trig <= 54 ? 0 : trig >= 66 ? 2 : 1) : trig > 2 ? 1 : std::max(0, trig);   // (ARP, CHORD: C3)   // (a note: older sessions)
        if (T.sampler && engine) T.sampler->setEngine(engine);
    }
    select(std::max(1, std::min(selected, kTracks)) - 1);
    {   // (after select: it would keep the place before into the track left)
        std::lock_guard<std::mutex> g(mu_);
        for (auto &p : places) { tracks_[p.first].bpick = p.second.first; tracks_[p.first].bdir = p.second.second; }
    }
    if (!ui.empty()) {                               // the surface as it was
        std::istringstream u(ui);
        int mode = 1, layer = 0, ws = 1, env = 0, page = 0;
        std::string menu, dir;
        u >> mode >> menu >> layer >> ws >> env >> page;
        std::getline(u >> std::ws, dir);
        std::lock_guard<std::mutex> g(mu_);
        lcx_.mode = mode == 2 ? Lcx3::Edit : Lcx3::Track;
        const int m = Lcx3::findMenu(menu.c_str());
        if (m >= 0) lcx_.menu = m;
        lcx_.env = std::clamp(env, 0, 2);
        lcx_.mixPage = std::clamp(page, 0, kLcxMixerCount - 1);
        if (const Sampler *sp = tracks_[sel_].sampler.get()) {
            editor_.layer = layer;
            editor_.ws = ws;
            editor_.fit(sp->instrument());
        }
        if (!dir.empty() && (isDirPath(dir) || dir == perfRoot() || dir.compare(0, plugRoot().size(), plugRoot()) == 0)) { dir_ = dir; listDir(); browseBack(); }
    }
    fxFollow();
    for (Track &T : tracks_) { T.seen = T.sampler.get(); T.check = perf; }
    uiLast_ = uiState();
    sessionDirty_ = perf;                            // a performance loaded: the session follows
    dirtyMs_ = -1;
}

// SAVE: the first press asks (YES?), Play (or Record) answers.
// ---- saving into files and images -----------------------------------------------------------

namespace {
// the image a track's instrument came from, if it can be written (eps_imgwrite: raw floppy and
// SCSI / ZuluSCSI images, EDE, EDA, GKH, HFE); the entry's path ("03 07") of its instrument number
bool writableImage(const std::string &file, int index, std::string &entry) {
    if (file.empty() || lowerExt(file) == "efe") return false;
    Disk d;
    std::string err;
    if (!d.open(file, err) || !imageWritable(file)) return false;
    const auto l = d.instruments();
    if (index < 0 || index >= int(l.size())) return false;
    entry = l[size_t(index)]->path;
    return true;
}
std::string parentOf(const std::string &entry) {
    const size_t sp = entry.find_last_of(' ');
    return sp == std::string::npos ? "" : entry.substr(0, sp);
}
int slotOf(const std::string &entry) {
    const size_t sp = entry.find_last_of(' ');
    return std::atoi(entry.c_str() + (sp == std::string::npos ? 0 : sp + 1));
}
std::string baseOf(const std::string &p) {
    const size_t sl = p.find_last_of('/');
    return sl == std::string::npos ? p : p.substr(sl + 1);
}
}  // namespace

// The extension (.epsx) of an instrument inside an image: beside the image, named after its
// entry: test.img + "03 07" -> test.img.#03-07.epsx
std::string imgExtPath(const std::string &img, const std::string &entry) {
    std::string e = entry;
    for (char &c : e) if (c == ' ') c = '-';
    return img + ".#" + e + ".epsx";
}

std::vector<std::pair<int, std::string>> Host::imgHold(const std::string &img) {
    std::vector<std::pair<int, std::string>> v;
    Disk d;
    std::string err;
    if (!d.open(img, err)) return v;
    const auto l = d.instruments();
    for (int k = 0; k < kTracks; ++k)
        if (tracks_[k].sampler && tracks_[k].file == img && tracks_[k].index >= 0 && tracks_[k].index < int(l.size()))
            v.push_back({k, l[size_t(tracks_[k].index)]->path});
    return v;
}

void Host::imgFollow(const std::string &img, const std::vector<std::pair<int, std::string>> &held) {
    Disk d;
    std::string err;
    const bool ok = d.open(img, err);
    const auto l = ok ? d.instruments() : std::vector<const DirEntry *>();
    for (const auto &h : held) {
        Track &T = tracks_[h.first];
        int at = -1;
        for (size_t i = 0; i < l.size(); ++i) if (l[i]->path == h.second) at = int(i);
        if (at >= 0) T.index = at;
        else { T.file.clear(); T.index = 0; }       // its file is gone: the sound stays, unsaved
    }
    changed();
}

bool Host::saveInstrument(int k, bool asNew, const std::string &name, std::string &where, std::string &err) {
    Track &T = tracks_[k];
    Instrument in = T.sampler->instrument();
    if (!name.empty()) in.name = name;
    std::vector<uint8_t> data;
    std::string entry;
    if (writableImage(T.file, T.index, entry)) {     // into the image
        const std::string img = T.file;
        ImageEdit ed;                                // (raw: in place, old blocks in .undo; a container: packed back)
        if (!ed.open(img, err)) return false;
        Volume &v = ed.volume();
        uint32_t dir = 0;
        const std::string parent = parentOf(entry);
        if (!v.dirOfPath(parent, false, dir, err)) return false;
        const std::string nm = ensoniqName(in.name);
        in.name = nm;
        if (!encodeInstrument(in, data, err)) return false;
        int slot = -1;
        bool exists = false;
        const auto held = imgHold(img);
        if (!v.writeFile(dir, nm, kInstrument, data, asNew ? -1 : slotOf(entry), slot, exists, err)) {
            if (exists) err = nm + " EXISTS";
            return false;
        }
        if (!ed.commit(err)) return false;
        imgFollow(img, held);
        char num[8];
        std::snprintf(num, sizeof num, "%02d", slot);
        const std::string mine = parent.empty() ? num : parent + " " + num;
        {   // what the EPS file cannot hold: beside the image, per entry
            const std::string ext = extensionText(in);
            if (ext.empty()) std::remove(imgExtPath(img, mine).c_str());
            else std::ofstream(imgExtPath(img, mine)) << ext;
        }
        Disk d;
        if (d.open(img, err)) {
            const auto l = d.instruments();
            for (size_t i = 0; i < l.size(); ++i) if (l[i]->path == mine) T.index = int(i);
            where = imgFolderName(d, parent);
        }
        T.file = img;
        where = "IN " + baseOf(img) + (where.empty() ? "" : "/" + where);
    } else {                                         // an EFE (beside an image this writer cannot write)
        if (!encodeInstrument(in, data, err)) return false;
        std::string path;
        if (!asNew && lowerExt(T.file) == "efe") path = T.file;
        else {
            const size_t sl = T.file.find_last_of('/');
            path = (sl == std::string::npos ? cfg_.library : T.file.substr(0, sl)) + "/" + fileSafe(in.name) + ".efe";
            if (asNew && std::ifstream(path).good()) { err = fileSafe(in.name) + ".EFE EXISTS"; return false; }
        }
        if (!writeEfe(path, in.name, kInstrument, data, err)) return false;
        const std::string ext = extensionText(in);   // beside the file: what the EPS file cannot hold
        if (ext.empty()) std::remove((path + ".epsx").c_str());
        else std::ofstream(path + ".epsx") << ext;
        T.file = path;
        T.index = 0;
        const std::string dirp = path.substr(0, path.find_last_of('/'));
        where = "IN " + baseOf(dirp) + "/" + baseOf(path);
    }
    T.sampler->editInstrument().name = in.name;
    T.name = in.name;
    T.cleanHash = instHash(T.sampler->instrument());   // saved: no work copy any more
    T.check = true;
    changed();
    return true;
}

bool Host::deleteChosen(std::string &what, std::string &err) {
    if (pick_ < 0 || pick_ >= int(items_.size())) { err = "NOTHING CHOSEN"; return false; }
    const Item it = items_[size_t(pick_)];
    what = it.name;
    std::string img, sub;
    if (it.kind == 'I' || (it.kind == 'D' && imgSplit(it.path, img, sub))) {
        std::string entry;
        if (it.kind == 'I') {
            img = it.path;
            if (!writableImage(img, it.index, entry)) { err = "IMAGE NOT WRITABLE"; return false; }
        } else {
            entry = sub;
            if (!imageWritable(img)) { err = "IMAGE NOT WRITABLE"; return false; }
        }
        ImageEdit ed;
        if (!ed.open(img, err)) return false;
        Volume &v = ed.volume();
        uint32_t dir = 0;
        if (!v.dirOfPath(parentOf(entry), false, dir, err)) return false;
        const auto held = imgHold(img);
        if (!v.deleteFile(dir, slotOf(entry), err)) return false;
        if (!ed.commit(err)) return false;
        if (it.kind == 'I') std::remove(imgExtPath(img, entry).c_str());
        imgFollow(img, held);
    } else if (it.kind == 'F' && lowerExt(it.path) == "efe") {
        if (std::remove(it.path.c_str()) != 0) { err = "CANNOT DELETE"; return false; }
        std::remove((it.path + ".epsx").c_str());
        for (int k = 0; k < kTracks; ++k)
            if (tracks_[k].file == it.path) { tracks_[k].file.clear(); tracks_[k].index = 0; changed(); }
    } else {
        err = it.kind == 'D' ? "ONLY FOLDERS IN IMAGES" : "ONLY EFE FILES";
        return false;
    }
    const int was = pick_;
    listDir();
    pick_ = std::clamp(was, 0, int(items_.size()) - 1);
    return true;
}

// RENAME FILE: the name the entry starts with (the chosen item's, without "/", " (BANK)", ".EFE")
std::string Host::renameDefault() const {
    if (pick_ < 0 || pick_ >= int(items_.size())) return "";
    std::string n = items_[size_t(pick_)].name;
    auto cut = [&](const std::string &tail) {
        if (n.size() >= tail.size()) {
            std::string t = n.substr(n.size() - tail.size());
            for (char &c : t) c = char(std::toupper(static_cast<unsigned char>(c)));
            if (t == tail) n.resize(n.size() - tail.size());
        }
    };
    cut("/");
    cut(" (BANK)");
    cut(".EFE");
    std::replace(n.begin(), n.end(), '_', ' ');      // (file names hold the spaces as _)
    return n;
}

// RENAME FILE (lock held): the browser's choice named anew.
//   an EFE (an instrument, a bank, an effect): the file, the name in its header (and in the
//       instrument), its .epsx; tracks that play it follow
//   an instrument in an image: its entry and the name in the instrument; a bank, a folder in an
//       image: the entry
//   a library folder: the folder (tracks with files in it follow); a performance: the .PRF and its
//       copies (<NAME>.*), the paths in it
bool Host::renameChosen(const std::string &name0, std::string &done, std::string &err) {
    if (pick_ < 0 || pick_ >= int(items_.size())) { err = "NOTHING CHOSEN"; return false; }
    const Item it = items_[size_t(pick_)];
    const std::string nm = ensoniqName(name0);
    if (nm.empty()) { err = "NO NAME"; return false; }
    std::string img, sub;
    const bool plugOrPerfDir = it.path == perfRoot() || it.path.compare(0, plugRoot().size(), plugRoot()) == 0;
    auto follow = [&](const std::string &from, const std::string &to, bool prefix) {   // tracks' files
        for (int k = 0; k < kTracks; ++k) {
            Track &T = tracks_[k];
            if (T.file == from || (prefix && T.file.compare(0, from.size() + 1, from + "/") == 0)) {
                T.file = to + T.file.substr(from.size());
                changed();
            }
            if (prefix && (T.bdir == from || T.bdir.compare(0, from.size() + 1, from + "/") == 0)) T.bdir = to + T.bdir.substr(from.size());
        }
    };
    auto exists = [](const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0; };
    if (it.kind == 'U' || it.kind == 'Q' || it.kind == 'R' || plugOrPerfDir || (it.kind == 'P' && it.path.empty())) {
        err = "NOT THIS ONE";
        return false;
    }
    if (it.kind == 'I' || (it.kind == 'B' && lowerExt(it.path) != "efe") || (it.kind == 'D' && imgSplit(it.path, img, sub))) {
        std::string entry;
        if (it.kind == 'I') {
            img = it.path;
            if (!writableImage(img, it.index, entry)) { err = "IMAGE NOT WRITABLE"; return false; }
        } else if (it.kind == 'B') {
            img = it.path;
            Disk d;
            if (!d.open(img, err)) return false;
            if (it.index < 0 || it.index >= int(d.files().size())) { err = "NO BANK"; return false; }
            entry = d.files()[size_t(it.index)].path;
            if (!imageWritable(img)) { err = "IMAGE NOT WRITABLE"; return false; }
        } else {
            entry = sub;
            if (!imageWritable(img)) { err = "IMAGE NOT WRITABLE"; return false; }
        }
        std::vector<uint8_t> data;                   // an instrument: its own name too
        if (it.kind == 'I') {
            Disk d;
            Instrument in;
            const auto l = d.open(img, err) ? d.instruments() : std::vector<const DirEntry *>();
            if (it.index < 0 || it.index >= int(l.size()) || !d.loadInstrument(*l[size_t(it.index)], in, err)) return false;
            in.name = nm;
            if (!encodeInstrument(in, data, err)) return false;
        }
        ImageEdit ed;
        if (!ed.open(img, err)) return false;
        Volume &v = ed.volume();
        uint32_t dir = 0;
        if (!v.dirOfPath(parentOf(entry), false, dir, err)) return false;
        const auto held = imgHold(img);
        bool there = false;
        if (!v.renameEntry(dir, slotOf(entry), nm, there, err)) { if (there) err = nm + " EXISTS"; return false; }
        int slot = -1;
        if (!data.empty() && !v.writeFile(dir, nm, kInstrument, data, slotOf(entry), slot, there, err)) return false;
        if (!ed.commit(err)) return false;
        imgFollow(img, held);
        for (const auto &h : held)                   // tracks playing it: its new name
            if (it.kind == 'I' && h.second == entry) {
                Track &T = tracks_[h.first];
                const bool clean = T.sampler && instHash(T.sampler->instrument()) == T.cleanHash;
                T.name = nm;
                if (T.sampler) {
                    T.sampler->editInstrument().name = nm;
                    if (clean) T.cleanHash = instHash(T.sampler->instrument());
                }
            }
    } else if ((it.kind == 'F' || it.kind == 'B') && lowerExt(it.path) == "efe") {
        const std::string dirp = it.path.substr(0, it.path.find_last_of('/'));
        const std::string to = dirp + "/" + fileSafe(nm) + ".efe";
        if (to != it.path && exists(to)) { err = fileSafe(nm) + ".EFE EXISTS"; return false; }
        std::ifstream f(it.path, std::ios::binary);
        std::vector<uint8_t> all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (all.size() < 512 || all[0] != 0x0d) { err = "NOT AN EFE"; return false; }
        const int type = all[0x32];
        std::vector<uint8_t> data(all.begin() + 512, all.end());
        if (type == kInstrument) {                   // the instrument's own name too
            Instrument in;
            if (!parseInstrumentFile(data.data(), data.size(), nm, in, err)) return false;
            in.name = nm;
            if (!encodeInstrument(in, data, err)) return false;
        }
        const std::string tmp = to + ".new";
        if (!writeEfe(tmp, nm, type, data, err)) return false;
        if (std::rename(tmp.c_str(), to.c_str()) != 0) { std::remove(tmp.c_str()); err = "CANNOT WRITE"; return false; }
        if (to != it.path) {
            std::remove(it.path.c_str());
            if (exists(it.path + ".epsx")) std::rename((it.path + ".epsx").c_str(), (to + ".epsx").c_str());
            follow(it.path, to, false);
        }
        for (int k = 0; k < kTracks; ++k) {          // tracks playing it: its new name
            Track &T = tracks_[k];
            if (T.file != to || !T.sampler || type != kInstrument) continue;
            const bool clean = instHash(T.sampler->instrument()) == T.cleanHash;
            T.name = nm;
            T.sampler->editInstrument().name = nm;
            if (clean) T.cleanHash = instHash(T.sampler->instrument());
        }
    } else if (it.kind == 'D' && isDirPath(it.path)) {   // a library folder
        const std::string to = it.path.substr(0, it.path.find_last_of('/')) + "/" + nm;
        if (exists(to)) { err = nm + " EXISTS"; return false; }
        if (std::rename(it.path.c_str(), to.c_str()) != 0) { err = "CANNOT RENAME"; return false; }
        follow(it.path, to, true);
        if (dir_.compare(0, it.path.size(), it.path) == 0) dir_ = to + dir_.substr(it.path.size());
    } else if (it.kind == 'P') {                     // a performance and its copies
        const std::string old = baseOf(it.path).substr(0, baseOf(it.path).size() - 4);   // (.PRF)
        std::string up = nm;
        for (char &c : up) if (c == ' ') c = '_';
        if (exists(perfDir() + "/" + up + ".PRF")) { err = nm + " EXISTS"; return false; }
        std::ifstream f(it.path);
        std::stringstream b;
        b << f.rdbuf();
        std::string text = b.str();
        const std::string from = perfDir() + "/" + old + ".", into = perfDir() + "/" + up + ".";
        for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + into.size()))
            text.replace(at, from.size(), into);
        if (DIR *d = opendir(perfDir().c_str())) {   // its copies: <OLD>.T3.efe ...
            std::vector<std::string> mine;
            while (dirent *e = readdir(d)) {
                const std::string n = e->d_name;
                if (n.compare(0, old.size() + 1, old + ".") == 0 && n != old + ".PRF") mine.push_back(n);
            }
            closedir(d);
            for (const std::string &n : mine)
                std::rename((perfDir() + "/" + n).c_str(), (perfDir() + "/" + up + n.substr(old.size())).c_str());
        }
        std::ofstream(perfDir() + "/" + up + ".PRF") << text;
        std::remove(it.path.c_str());
    } else {
        err = "NOT THIS ONE";
        return false;
    }
    done = nm;
    listDir();
    for (size_t i = 0; i < items_.size(); ++i) {     // the browser on the renamed one
        std::string n = items_[i].name;
        if (n.size() && n.back() == '/') n.pop_back();
        std::string u = n;
        for (char &c : u) c = char(std::toupper(static_cast<unsigned char>(c)));
        if (u == nm || u == nm + " (BANK)" || u == fileSafe(nm) + ".EFE" || n == nm) { pick_ = int(i); break; }
    }
    return true;
}

void Host::saveAsk(double, bool fromCmd) {
    if (dir_ == perfRoot() && !fromCmd) {            // in PERFS: the state as a new performance
        if (askKey_ != ":save") {
            askKey_ = ":save";
            show("PERFS", "SAVE AS NEW PERFORMANCE", "YES?");
            return;
        }
        askKey_.clear();
        perfSaveReq_ = true;                         // (tick saves: it reads the state under the lock itself)
        show("PERFS", "SAVING", "");
        return;
    }
    Track &T = tracks_[sel_];
    if (T.plug && T.plug->name() == "poly800") { p8Store(); return; }   // into a user place
    if (T.plug) { pop("SAVE", "NOT FOR PLUGINS YET"); return; }
    if (!T.sampler) { pop("SAVE", "TRACK EMPTY"); return; }
    std::string entry;
    const bool img = writableImage(T.file, T.index, entry);
    if (askKey_ != "save") {
        askKey_ = "save";
        const bool efe = lowerExt(T.file) == "efe";
        show("SAVE " + T.name, img ? "REPLACE IN IMAGE" : efe ? "REPLACE FILE" : "AS NEW EFE", "YES?");
        return;
    }
    askKey_.clear();
    std::string err, where;
    if (!saveInstrument(sel_, false, "", where, err)) { show("SAVE " + T.name, "FAILED", err); return; }
    show("SAVED " + T.name, where, "");
    say("saved " + T.name + " " + where);
}

}  // namespace eps
