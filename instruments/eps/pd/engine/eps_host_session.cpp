// eps_host_session — what the native host keeps between runs, and SAVE.
//
// The session (HostConfig::session, e.g. /root/eps-native/epsp-session.txt) is written by
// itself about a second after a change (an instrument loaded or saved, the mixer, MIDI channels,
// the engine) and read at the start: every track gets its instrument and settings back. One line
// per track, tab-separated:
//   track <n 1-16> <ch> <vol> <pan> <send1> <send2> <send3> <out> <fx> <mout> <engine> <index> <trigger> <file>
// plus "selected <n>", "fx <mode> <bank file>", "drive <track> <0-127>", per effect track
//   fxtrack <k 1-2> <rom effect, -1 none> <return> <bypass> <effect file (#entry inside an image)>
// and per plugin track "plugin <k> <name> <preset, -1 none>" and "pset <k> <parameter> <0-127>"
// (the parameters turned since the preset)
// The instruments themselves are not in it: edits are lost unless saved (also FX track edits).
//
// SAVE (Record in TRACK MODE, pressed twice within 3 s): the selected track's instrument as it
// is now, as an EFE. Loaded from an EFE: that file is replaced. From an image (EDE, IMG ...):
// a new <NAME>.efe in the image's folder (writing into images is not native yet).
#include "eps_host.h"
#include "eps_fs.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace eps {

namespace {
std::string lowerExt(const std::string &p) {
    const size_t d = p.rfind('.');
    std::string e = d == std::string::npos ? "" : p.substr(d + 1);
    for (char &c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e;
}
std::string fileSafe(std::string n) {
    while (!n.empty() && n.back() == ' ') n.pop_back();
    for (char &c : n)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '+' || c == '.')) c = '_';
    return n.empty() ? "INSTRUMENT" : n;
}
}  // namespace

void Host::changed() { sessionDirty_ = true; dirtyMs_ = -1; }

void Host::saveSession() {
    if (cfg_.session.empty()) return;
    std::ostringstream o;
    {
        std::lock_guard<std::mutex> g(mu_);
        for (int k = 0; k < kTracks; ++k) {
            const Track &T = tracks_[k];
            if (!T.sampler && !T.plug && T.channel == k + 1 && T.vol == 127 && T.pan == 0 && !T.send[0] && !T.send[1] &&
                !T.send[2] && T.out == kOutWs && T.fx && !T.mout && T.trigger == 1 && !T.drive)
                continue;                            // an empty track as it starts
            o << "track\t" << k + 1 << '\t' << T.channel << '\t' << T.vol << '\t' << T.pan << '\t' << T.send[0]
              << '\t' << T.send[1] << '\t' << T.send[2] << '\t' << T.out << '\t' << (T.fx ? 1 : 0) << '\t' << T.mout
              << '\t' << (T.sampler ? T.sampler->engine() : 0) << '\t' << T.index << '\t' << T.trigger << '\t'
              << (T.sampler ? T.file : "")
              << '\n';
        }
        o << "selected\t" << sel_ + 1 << '\n';
        for (int k = 0; k < kTracks; ++k)
            if (tracks_[k].drive) o << "drive\t" << k + 1 << '\t' << tracks_[k].drive << '\n';
        for (int k = 0; k < kTracks; ++k) {
            const Track &T = tracks_[k];
            if (!T.plug) continue;
            o << "plugin\t" << k + 1 << '\t' << T.plug->name() << '\t' << T.pidx << '\n';
            for (const auto &kv : T.pset) o << "pset\t" << k + 1 << '\t' << kv.first << '\t' << kv.second << '\n';
        }
        o << "fx\t" << fxMode_ << '\t' << fxBankFile_ << '\n';
        for (int k = 0; k < kFxTracks; ++k) {
            const FxTrack &t = fxt_[k];
            o << "fxtrack\t" << k + 1 << '\t' << t.rom << '\t' << t.ret << '\t' << (t.bypass ? 1 : 0) << '\t'
              << (t.rom < 0 ? t.filePath : "") << '\n';
        }
    }
    const std::string tmp = cfg_.session + ".new";
    {
        std::ofstream f(tmp);
        if (!f) { say("session: cannot write " + tmp); return; }
        f << o.str();
    }
    if (std::rename(tmp.c_str(), cfg_.session.c_str()) != 0) say("session: cannot write " + cfg_.session);
}

void Host::loadSession() {
    if (cfg_.session.empty()) return;
    std::ifstream f(cfg_.session);
    std::string line;
    int selected = 1;
    while (std::getline(f, line)) {
        std::istringstream s(line);
        std::string what;
        s >> what;
        if (what == "selected") { s >> selected; continue; }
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
        if (what == "plugin") {                      // (after its track line: the settings stay)
            int k = 0, pi = -1;
            std::string nm;
            s >> k >> nm >> pi;
            std::string err;
            if (k < 1 || k > kTracks || !setPlugin(k - 1, nm, err) || (pi >= 0 && !plugPreset(k - 1, pi, err)))
                say("session: plugin " + nm + ": " + err);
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
        if (!file.empty()) {
            std::string err;
            if (!load(k, file, index, err)) say("session: T" + std::to_string(n) + " " + file + ": " + err);
        }
        std::lock_guard<std::mutex> g(mu_);
        Track &T = tracks_[k];
        T.channel = ch; T.vol = vol; T.pan = pan; T.send[0] = s1; T.send[1] = s2; T.send[2] = s3;
        T.out = out; T.fx = fx != 0; T.mout = mout; T.trigger = trig > 4 ? (trig <= 54 ? 0 : trig >= 66 ? 2 : 1) : std::max(0, trig);   // (a note: older sessions)
        if (T.sampler && engine) T.sampler->setEngine(engine);
    }
    select(std::max(1, std::min(selected, kTracks)) - 1);
    fxFollow();
    sessionDirty_ = false;
}

// SAVE: the first press asks, the second (within 3 s) saves.
// ---- saving into files and images -----------------------------------------------------------

namespace {
// the image a track's instrument came from, if this writer can write it (a raw Ensoniq image:
// floppy, SCSI / ZuluSCSI); the entry's path ("03 07") of its instrument number
bool writableImage(const std::string &file, int index, std::string &entry) {
    if (file.empty() || lowerExt(file) == "efe") return false;
    Disk d;
    std::string err;
    if (!d.open(file, err) || d.format() != ImageFormat::Raw) return false;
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
        Volume v;
        if (!v.open(img, err)) return false;
        v.setJournal(img + ".undo");                 // the old blocks (eps_fs_tool undo)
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
        v.close();
        imgFollow(img, held);
        char num[8];
        std::snprintf(num, sizeof num, "%02d", slot);
        const std::string mine = parent.empty() ? num : parent + " " + num;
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
            Disk d;
            if (!d.open(img, err) || d.format() != ImageFormat::Raw) { err = "IMAGE NOT WRITABLE"; return false; }
        }
        Volume v;
        if (!v.open(img, err)) return false;
        v.setJournal(img + ".undo");
        uint32_t dir = 0;
        if (!v.dirOfPath(parentOf(entry), false, dir, err)) return false;
        const auto held = imgHold(img);
        if (!v.deleteFile(dir, slotOf(entry), err)) return false;
        v.close();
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

void Host::saveAsk(double nowMs, bool fromCmd) {
    Track &T = tracks_[sel_];
    if (T.plug) { pop("SAVE", "NOT FOR PLUGINS YET"); return; }
    if (!T.sampler) { pop("SAVE", "TRACK EMPTY"); return; }
    std::string entry;
    const bool img = writableImage(T.file, T.index, entry);
    if (nowMs - saveArmMs_ > 3000.0) {
        saveArmMs_ = nowMs;
        const bool efe = lowerExt(T.file) == "efe";
        show("SAVE " + T.name, img ? "REPLACE IN IMAGE?" : efe ? "REPLACE FILE?" : "AS NEW EFE?",
             fromCmd ? "PLAY = YES" : "RECORD AGAIN = YES");
        return;
    }
    saveArmMs_ = -1e9;
    std::string err, where;
    if (!saveInstrument(sel_, false, "", where, err)) { show("SAVE " + T.name, "FAILED", err); return; }
    show("SAVED " + T.name, where, "");
    say("saved " + T.name + " " + where);
}

}  // namespace eps
