// eps_host_bank — EPS-16 PLUS banks in the native host (as eps~ does them; format: eps_bank.h):
//
//   LOAD   a bank in the browser (inside an image, or an EFE bank in a library folder): OPEN
//          asks, a second OPEN within 3 s loads. Tracks 1-8 are emptied and get the bank's
//          instruments (from the same disk: their directory indices; an EFE bank: the EFE files
//          of its folder in their order on the original disk, header $38), volume, pan,
//          output, the effect switch, and the bank effect (FX mode BANK).
//   SAVE BANK  (track command): tracks 1-8 as a bank into the folder the browser shows: inside
//          an image (their instruments must be files of that image) or as an EFE into a library
//          folder (their instruments EFE files there). The name as RENAME. A bank of that name
//          there is replaced.
//   CREATE DIR (track command): a folder named so in the folder the browser shows (inside an
//          image as the EPS makes one, else a folder of the library).
#include "eps_host.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <sys/stat.h>

#include "eps_bank.h"
#include "eps_fs.h"
#include "eps_imgwrite.h"

namespace eps {

namespace {
std::string lowerExtOf(const std::string &p) {
    const size_t d = p.rfind('.');
    std::string e = d == std::string::npos ? "" : p.substr(d + 1);
    for (char &c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e;
}
bool isFolder(const std::string &p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
std::string dirOf(const std::string &p) {
    const size_t s = p.find_last_of('/');
    return s == std::string::npos ? "." : p.substr(0, s);
}
// the EFE instrument files of a folder in the order of their first blocks on the original disk
// (EFE header $38; ties by name): an EFE bank numbers them so (from 1)
std::vector<std::string> efeFolderInstruments(const std::string &dir) {
    std::vector<std::pair<int, std::string>> v;
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *e = readdir(d)) {
            const std::string n = e->d_name;
            if (lowerExtOf(n) != "efe") continue;
            const std::string p = dir + "/" + n;
            uint8_t h[0x40] = {};
            FILE *f = std::fopen(p.c_str(), "rb");
            if (!f) continue;
            const size_t got = std::fread(h, 1, sizeof h, f);
            std::fclose(f);
            if (got == sizeof h && h[0] == 0x0d && h[0x32] == kInstrument) v.push_back({h[0x38] << 8 | h[0x39], p});
        }
        closedir(d);
    }
    std::stable_sort(v.begin(), v.end(), [](const std::pair<int, std::string> &a, const std::pair<int, std::string> &b) {
        return a.first != b.first ? a.first < b.first : a.second < b.second;
    });
    std::vector<std::string> out;
    for (const auto &p : v) out.push_back(p.second);
    return out;
}
// a track's instrument in the image: the directory indices from the root, into folders, to a file
std::string bankEntry(const Disk &d, const BankTrack &t) {
    std::string p;
    for (int idx : t.path) {
        if (idx == 0xFF) break;
        char num[8];
        std::snprintf(num, sizeof num, "%02d", idx);
        p = p.empty() ? std::string(num) : p + " " + num;
        const DirEntry *de = nullptr;
        for (const DirEntry &e : d.files()) if (e.path == p) de = &e;
        if (!de) return "";
        if (de->type == kSubdir) continue;
        return de->type == kInstrument ? p : "";
    }
    return "";
}
// bank output (0 WS, 1-3 BUS1-3 = FX1 FX2 DRY, 4 AUX, 5 ROTATE) <-> TRACK OUT
int outFromBank(int o) {
    static const int kMap[6] = {Host::kOutWs, Host::kOutFx1, Host::kOutWs, Host::kOutDry, Host::kOutAux, Host::kOutWs};
    return o >= 0 && o <= 5 ? kMap[o] : Host::kOutWs;
}
int outToBank(int o) { return o == Host::kOutFx1 ? 1 : o == Host::kOutDry ? 3 : o == Host::kOutAux ? 4 : 0; }
}  // namespace

// A bank's data: an EFE (after its 512-byte header), or file `index` of an image.
bool Host::bankRead(const std::string &path, int index, std::vector<uint8_t> &d, std::string &err) {
    d.clear();
    if (index < 0) {
        std::ifstream f(path, std::ios::binary);
        d.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        if (d.size() < 512 + kBankHeader) { err = "CANNOT READ"; return false; }
        d.erase(d.begin(), d.begin() + 512);
        return true;
    }
    Disk disk;
    if (!disk.open(path, err)) return false;
    if (index >= int(disk.files().size())) { err = "NOT FOUND"; return false; }
    return disk.readFile(disk.files()[size_t(index)], d, err);
}

bool Host::bankLoad(const std::string &path, int index, std::string &err) {
    std::vector<uint8_t> d;
    if (!bankRead(path, index, d, err)) return false;
    Bank b;
    if (!parseBank(d, b, err)) return false;
    // where each track's instrument is: (file, instrument number)
    std::vector<std::pair<std::string, int>> where(8, {"", -1});
    if (index >= 0) {                                // inside an image: its directory indices
        Disk disk;
        if (!disk.open(path, err)) return false;
        const auto l = disk.instruments();
        for (int t = 0; t < 8; ++t) {
            if (!b.track[t].valid) continue;
            const int src = b.track[t].copy && b.track[t].copyOf >= 0 && b.track[t].copyOf < 8 ? b.track[t].copyOf : t;
            const std::string e = bankEntry(disk, b.track[src]);
            for (size_t i = 0; i < l.size(); ++i) if (!e.empty() && l[i]->path == e) where[size_t(t)] = {path, int(i)};
        }
    } else {                                         // an EFE bank: the EFE files of its folder
        const std::vector<std::string> inst = efeFolderInstruments(dirOf(path));
        std::vector<int> idx;
        for (int t = 0; t < 8; ++t) {
            const BankTrack &k = b.track[t];
            if (k.valid && !k.copy && !k.path.empty() && k.path[0] != 0xFF) idx.push_back(k.path[0]);
        }
        std::sort(idx.begin(), idx.end());
        idx.erase(std::unique(idx.begin(), idx.end()), idx.end());
        std::vector<int> byIndex(256, -1);
        if (!idx.empty() && idx.size() == inst.size())          // exported from a disk: by order
            for (size_t i = 0; i < idx.size(); ++i) byIndex[size_t(idx[i])] = int(i);
        else if (!idx.empty() && idx.back() <= int(inst.size()) && idx.front() >= 1)
            for (size_t i = 0; i < inst.size(); ++i) byIndex[i + 1] = int(i);   // saved so: rank + 1
        for (int t = 0; t < 8; ++t) {
            if (!b.track[t].valid) continue;
            const int src = b.track[t].copy && b.track[t].copyOf >= 0 && b.track[t].copyOf < 8 ? b.track[t].copyOf : t;
            if (b.track[src].path.empty()) continue;
            const int r = byIndex[size_t(b.track[src].path[0] & 0xFF)];
            if (r >= 0) where[size_t(t)] = {inst[size_t(r)], 0};
        }
    }
    {
        std::lock_guard<std::mutex> g(mu_);
        for (int t = 0; t < 8; ++t) {
            trackReset(t);
            Track &T = tracks_[t];
            T.vol = std::clamp(b.track[t].volume, 0, 127);
            T.pan = std::clamp((b.track[t].pan - 0x80) / 2, -64, 63);
            T.out = outFromBank(b.track[t].output);
            T.fx = b.track[t].fxControl != 0;
        }
    }
    std::string missing;
    int first = -1;
    for (int t = 0; t < 8; ++t) {
        if (!b.track[t].valid) continue;
        std::string e;
        if (where[size_t(t)].second < 0 || !load(t, where[size_t(t)].first, where[size_t(t)].second, e)) {
            missing += " " + std::to_string(t + 1);
            continue;
        }
        if (first < 0) first = t;
    }
    {
        std::lock_guard<std::mutex> g(mu_);
        if (!b.effect.empty()) {                     // the bank effect: FX mode BANK
            fxPark();
            fxBank_ = b.effect;
            fxBankName_ = blockName(b.effect);
            fxBankFile_.clear();
            fxBankDirty_ = true;
            fxMode_ = 2;
        }
        bank_.reset(new Bank(b));
        bankName_ = b.name;
    }
    if (first >= 0) select(first);
    changed();
    err = missing.empty() ? "" : "NOT FOUND:" + missing;
    return true;
}

// SAVE BANK: tracks 1-8 into the folder the browser shows (see the top).
bool Host::bankSave(const std::string &name, std::string &saved, std::string &err) {
    std::string img, sub;
    bool inImage = imgSplit(dir_, img, sub);
    if (!inImage && !isFolder(dir_)) { img = dir_; sub.clear(); inImage = true; }   // an image's root
    if (dir_.compare(0, plugRoot().size(), plugRoot()) == 0 || dir_ == perfRoot()) { err = "NOT HERE"; return false; }
    Bank b = bank_ ? *bank_ : Bank();
    b.name = ensoniqName(name.empty() ? (b.name.empty() ? std::string("BANK") : b.name) : name);
    std::string label;
    int device = 0;
    std::vector<const DirEntry *> list;
    Disk disk;
    std::vector<std::string> inst;
    if (inImage) {
        if (!disk.open(img, err)) return false;
        if (!imageWritable(img)) { err = "IMAGE NOT WRITABLE"; return false; }
        label = disk.label();
        list = disk.instruments();
        struct stat st;
        device = stat(img.c_str(), &st) == 0 && st.st_size <= 2 * 1024 * 1024 ? 0 : 1;   // floppy, else SCSI 0
    } else inst = efeFolderInstruments(dir_);
    std::string missing;
    for (int t = 0; t < 8; ++t) {
        const Track &T = tracks_[t];
        BankTrack k = b.track[t];
        if (!T.sampler) { b.track[t].valid = false; continue; }
        std::string entry;
        int rank = -1;
        if (inImage) {
            if (T.file == img && T.index >= 0 && T.index < int(list.size())) entry = list[size_t(T.index)]->path;
        } else {
            for (size_t i = 0; i < inst.size(); ++i) if (inst[i] == T.file) rank = int(i);
        }
        if (inImage ? entry.empty() : rank < 0) { missing += " " + std::to_string(t + 1); b.track[t].valid = false; continue; }
        k.valid = true;
        k.copy = false;
        for (int u = 0; u < t; ++u)                  // the same instrument as an earlier track: a copy
            if (tracks_[u].sampler && tracks_[u].file == T.file && tracks_[u].index == T.index && b.track[u].valid && !b.track[u].copy) {
                k.copy = true;
                k.copyOf = u;
                break;
            }
        k.device = device;
        k.disk = label.substr(0, 7);
        k.path.clear();
        if (!inImage) k.path.push_back(rank + 1);
        for (size_t pos = 0; inImage && pos < entry.size();) {
            const size_t sp = entry.find(' ', pos);
            k.path.push_back(std::atoi(entry.substr(pos, sp == std::string::npos ? std::string::npos : sp - pos).c_str()));
            pos = sp == std::string::npos ? entry.size() : sp + 1;
        }
        k.volume = std::clamp(T.vol, 0, 127);
        k.pan = std::clamp(0x80 + 2 * T.pan, 0, 0xFF);
        if (T.out != kOutWs || k.output != 5) k.output = outToBank(T.out);
        k.fxControl = T.fx ? 1 : 0;
        b.track[t] = k;
    }
    fxPark();
    b.effect = fxBank_;
    const std::vector<uint8_t> data = buildBank(b);
    if (inImage) {
        ImageEdit ed;
        if (!ed.open(img, err)) return false;
        Volume &v = ed.volume();
        uint32_t dir = 0;
        if (!v.dirOfPath(sub, false, dir, err)) return false;
        int replace = -1;                            // a bank of that name there: replaced
        std::vector<FsEntry> es;
        if (v.list(dir, es, err))
            for (const FsEntry &e : es) if (e.type == kPlusBank && e.name == b.name) replace = e.slot;
        const auto held = imgHold(img);
        int slot = -1;
        bool exists = false;
        if (!v.writeFile(dir, b.name, kPlusBank, data, replace, slot, exists, err)) {
            if (exists) err = b.name + " EXISTS";
            return false;
        }
        if (!ed.commit(err)) return false;
        imgFollow(img, held);
    } else {
        std::string fn = b.name;
        while (!fn.empty() && fn.back() == ' ') fn.pop_back();
        for (char &c : fn) if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '+')) c = '_';
        if (!writeEfe(dir_ + "/" + fn + ".efe", b.name, kPlusBank, data, err)) return false;
    }
    bank_.reset(new Bank(b));
    bankName_ = b.name;
    saved = b.name;
    const int was = pick_;
    listDir();
    pick_ = std::clamp(was, 0, std::max(0, int(items_.size()) - 1));
    if (!missing.empty()) err = "NOT IN IT:" + missing;
    return true;
}

// CREATE DIR: a folder in the folder the browser shows.
bool Host::createDir(const std::string &name, std::string &made, std::string &err) {
    std::string img, sub;
    bool inImage = imgSplit(dir_, img, sub);
    if (!inImage && !isFolder(dir_)) { img = dir_; sub.clear(); inImage = true; }
    if (dir_.compare(0, plugRoot().size(), plugRoot()) == 0 || dir_ == perfRoot()) { err = "NOT HERE"; return false; }
    std::string n = name;
    while (!n.empty() && n.back() == ' ') n.pop_back();
    if (n.empty()) { err = "NO NAME"; return false; }
    if (inImage) {
        ImageEdit ed;
        if (!ed.open(img, err)) return false;
        Volume &v = ed.volume();
        uint32_t dir = 0;
        if (!v.dirOfPath(sub, false, dir, err)) return false;
        const auto held = imgHold(img);
        int slot = -1;
        made = ensoniqName(n);
        if (!v.makeDir(dir, made, slot, err)) return false;
        if (!ed.commit(err)) return false;
        imgFollow(img, held);
    } else {
        made = n;
        if (mkdir((dir_ + "/" + n).c_str(), 0755) != 0) { err = "CANNOT MAKE IT"; return false; }
    }
    listDir();
    for (size_t i = 0; i < items_.size(); ++i)
        if (items_[i].name == made + "/" || items_[i].name == ensoniqName(made) + "/") pick_ = int(i);
    return true;
}

}  // namespace eps
