// eps_host_p8tape — poly800's user bank and the Poly-800 II tape as audio (Peter 2026-12-23).
//
// The browser's PLUGINS/POLY800 holds, after RANDOM/:
//   USER/              the user bank: 64 places (11-88), <library>/PLUGINS/POLY800/p8user-bank.txt,
//                      one line "poly800 v ...;" a place ("-;" empty), as poly800's editor keeps it;
//                      their names in p8user-names.txt beside it, a line "<place 0-63> <NAME>" (as
//                      eps~ kept them; a tape carries none: loading one drops them);
//                      OPEN a place: its sound into the track; Record on a poly800 track with a
//                      place chosen: the track's sound into it (YES?)
//   FROM INPUT (TAPE)  OPEN: the Bela listens at its input (1 + 2) for a tape (a cassette, the
//                      Poly-800's TO TAPE, a recording) until its sum holds: 64 programs TO USER YES?
//                      (OPEN again or another key: stop listening)
//   SAVE USER TAPE     the user bank as a tape (.wav) in the same folder, USER01.WAV ... (YES?)
//   <NAME> (TAPE)      the .wav files of <library>/PLUGINS/POLY800: OPEN: TO USER YES?
// The tape (p8tape.h) is read and written here; poly800~ turns its memory into presets and back
// (syxread / syxbank / syxwrite on a poly800 of its own, never the tracks').
#include "eps_host.h"

#include <sys/stat.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>

#if __has_include("plug/instruments/poly800mk3/pd/p8tape.h")
#include "plug/instruments/poly800mk3/pd/p8tape.h"
#else
#include "../../../poly800mk3/pd/p8tape.h"
#endif
#include "epsp_p8factory.h"

namespace eps {

namespace {
bool isWav(const std::string &n) {
    std::string e = n.substr(n.size() - 4);
    for (char &c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e == ".wav";
}
std::string progName(int i) { return std::to_string(11 + 10 * (i / 8) + i % 8); }
std::string upperBase(const std::string &f) {
    std::string b = f.substr(0, f.find_last_of('.'));
    for (char &c : b) c = char(std::toupper(static_cast<unsigned char>(c)));
    return b;
}
const char *const kTmpIn = "/tmp/epsp-p8in.syx", *const kTmpTpl = "/tmp/epsp-p8tpl.syx", *const kTmpOut = "/tmp/epsp-p8out.syx";

// a Poly-800 II dump of this memory (channel 1)
bool writeSyx(const char *path, const unsigned char *ram) {
    std::ofstream o(path, std::ios::binary);
    if (!o) return false;
    unsigned sum = 0;
    o.put(char(0xF0)); o.put(0x42); o.put(0x20); o.put(0x0C);
    for (int k = 0; k < P8TAPE_RAM; ++k) { o.put(char(ram[k] & 15)); o.put(char(ram[k] >> 4)); sum += ram[k]; }
    o.put(char(sum & 15)); o.put(char((sum >> 4) & 15)); o.put(char(0xF7));
    return bool(o);
}
bool readSyx(const char *path, unsigned char *ram) {
    std::ifstream f(path, std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < size_t(4 + 2 * P8TAPE_RAM)) return false;
    for (int k = 0; k < P8TAPE_RAM; ++k)
        ram[k] = static_cast<unsigned char>((d[size_t(4 + 2 * k)] & 15) | (d[size_t(5 + 2 * k)] & 15) << 4);
    return true;
}
}  // namespace

std::string Host::p8Dir() const {
    std::string d = cfg_.library + "/PLUGINS";
    ::mkdir(d.c_str(), 0755);
    d += "/POLY800";
    ::mkdir(d.c_str(), 0755);
    return d;
}

void Host::p8UserLoad() const {
    if (p8UserRead_) return;
    p8UserRead_ = true;
    p8User_.assign(64, "");
    p8Names_.assign(64, "");
    {
        std::ifstream nf(p8Dir() + "/p8user-names.txt");
        std::string l;
        while (std::getline(nf, l)) {
            std::istringstream ls(l);
            int u = -1;
            if (!(ls >> u) || u < 0 || u >= 64) continue;
            std::string nm;
            std::getline(ls >> std::ws, nm);
            while (!nm.empty() && (nm.back() == '\r' || nm.back() == ' ')) nm.pop_back();
            p8Names_[size_t(u)] = nm;
        }
    }
    std::ifstream f(p8Dir() + "/p8user-bank.txt");
    std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::istringstream is(all);
    std::string ln;
    int i = 0;
    while (i < 64 && std::getline(is, ln, ';')) {
        std::replace(ln.begin(), ln.end(), '\n', ' ');
        const size_t a = ln.find_first_not_of(" \t\r");
        if (a == std::string::npos) continue;        // (the text after the last line)
        ln = ln.substr(a, ln.find_last_not_of(" \t\r") - a + 1);
        if (ln.compare(0, 7, "pdoly8 ") == 0) ln = "poly800 " + ln.substr(7);   // (its name before 2026-12-23)
        p8User_[size_t(i++)] = ln.compare(0, 8, "poly800 ") == 0 ? ln : "";
    }
}

bool Host::p8UserSave() {
    std::ofstream o(p8Dir() + "/p8user-bank.txt");
    for (const std::string &l : p8User_) o << (l.empty() ? std::string("-") : l) << ";\n";
    std::ofstream n(p8Dir() + "/p8user-names.txt");
    for (int i = 0; i < 64; ++i)
        if (!p8Names_[size_t(i)].empty()) n << i << ' ' << p8Names_[size_t(i)] << '\n';
    return bool(o) && bool(n);
}

// a place's name: "11 DARK ANALOGUE PAD 1" (or "USER 11")
std::string Host::p8Name(int i) const {
    p8UserLoad();
    const std::string &n = p8Names_[size_t(std::clamp(i, 0, 63))];
    return n.empty() ? "USER " + progName(i) : progName(i) + " " + n;
}

// the browser: the folder POLY800 (after RANDOM/) or its USER/
void Host::p8Browse(std::vector<Item> &out, bool user) const {
    p8UserLoad();
    if (user) {
        for (int i = 0; i < 64; ++i)
            out.push_back({p8User_[size_t(i)].empty() ? "USER " + progName(i) + " -" : p8Name(i), "poly800", 'V', i});
        return;
    }
    out.push_back({"USER/", plugRoot() + "/poly800/USER", 'D', -1});
    out.push_back({"FROM INPUT (TAPE)", "", 'N', -1});
    out.push_back({"SAVE USER TAPE", "", 'W', -1});
    const std::string d = p8Dir();
    std::vector<std::string> wavs;
    if (DIR *dp = ::opendir(d.c_str())) {
        while (dirent *e = ::readdir(dp)) {
            const std::string n = e->d_name;
            if (n.size() > 4 && n[0] != '.' && isWav(n)) wavs.push_back(n);
        }
        ::closedir(dp);
    }
    std::sort(wavs.begin(), wavs.end());
    for (const std::string &n : wavs) out.push_back({upperBase(n) + " (TAPE)", d + "/" + n, 'T', -1});
}

// a poly800 of its own: turns memory into presets and back (made once)
Plugin *Host::p8Conv(std::string &err) {
    if (!p8Conv_) p8Conv_ = Plugin::make("poly800", plugDir(), cfg_.sampleRate, err);
    return p8Conv_.get();
}

// (no lock held) a memory (from a tape) into the user bank
bool Host::p8ToUser(const unsigned char *ram, std::string &err) {
    if (!writeSyx(kTmpIn, ram)) { err = "CAN'T WRITE /tmp"; return false; }
    std::lock_guard<std::mutex> g(mu_);
    Plugin *c = p8Conv(err);
    if (!c) return false;
    c->bankGot = 0;
    c->message(std::string("syxread ") + kTmpIn);
    c->poll();
    std::remove(kTmpIn);
    if (c->bankGot < 64) { err = c->syxStatus.empty() ? "NOT READ" : c->syxStatus; return false; }
    p8UserLoad();
    p8User_ = c->bankIn;
    p8Names_.assign(64, "");                         // (a tape has no names)
    if (!p8UserSave()) { err = "CAN'T WRITE THE USER BANK"; return false; }
    listDir();
    return true;
}

// (no lock held) the user bank as a tape: the factory memory, the user's programs over it
bool Host::p8WriteTape(std::string &name, std::string &err) {
    unsigned char ram[P8TAPE_RAM];
    {
        std::lock_guard<std::mutex> g(mu_);
        Plugin *c = p8Conv(err);
        if (!c) return false;
        if (!writeSyx(kTmpTpl, kP8FactoryRam)) { err = "CAN'T WRITE /tmp"; return false; }
        c->message(std::string("syxtemplate ") + kTmpTpl);
        p8UserLoad();
        for (int i = 0; i < 64; ++i)
            if (!p8User_[size_t(i)].empty()) c->message("syxbank " + std::to_string(i) + " " + p8User_[size_t(i)]);
        c->message(std::string("syxwrite ") + kTmpOut);
        c->poll();
        std::remove(kTmpTpl);
    }
    const bool got = readSyx(kTmpOut, ram);
    std::remove(kTmpOut);
    if (!got) { err = "NOT WRITTEN"; return false; }
    const std::string d = p8Dir();
    struct stat st;
    for (int n = 1; n < 100; ++n) {
        char b[16];
        std::snprintf(b, sizeof b, "USER%02d.WAV", n);
        if (::stat((d + "/" + b).c_str(), &st) == 0) continue;
        if (!p8tape_write_wav((d + "/" + b).c_str(), ram)) { err = "CAN'T WRITE"; return false; }
        name = b;
        std::lock_guard<std::mutex> g(mu_);
        listDir();
        return true;
    }
    err = "100 TAPES: FULL";
    return false;
}

// OPEN on the folder's own items ('V' a place, 'T' a tape, 'N' the input, 'W' write)
void Host::p8Open(const Item &it) {
    std::string err;
    browseSaid_ = true;
    auto show = [this](const std::string &a, const std::string &b, const std::string &c) {
        std::lock_guard<std::mutex> g(mu_);
        Host::show(a, b, c);
    };
    if (it.kind == 'V') {
        if (sel_ < kPlugFirst) { show("TRACK " + std::to_string(sel_ + 1), "PLUGINS", "TRACKS 9-16 ONLY"); return; }
        p8UserLoad();
        if (p8User_[size_t(it.index)].empty()) { show(p8Name(it.index), "EMPTY", "RECORD STORES HERE"); return; }
        if (!setPlugin(sel_, "poly800", err) || !plugPreset(sel_, 100 + it.index, err)) say(err);
        return;
    }
    if (it.kind == 'T') {
        if (askKey_ != "p8tape:" + it.path) {
            askKey_ = "p8tape:" + it.path;
            show("LOAD TAPE", it.name.substr(0, it.name.size() - 7) + " TO USER", "YES?");
            return;
        }
        askKey_.clear();
        unsigned char ram[P8TAPE_RAM];
        if (!p8tape_read_wav(it.path.c_str(), ram)) { show("LOAD TAPE", "NO POLY-800 II TAPE", "OR A BAD SUM"); return; }
        if (!p8ToUser(ram, err)) { show("LOAD TAPE", err, ""); return; }
        show("LOAD TAPE", "64 PROGRAMS", "IN USER");
        return;
    }
    if (it.kind == 'N') {
        if (askKey_ == "p8in") {                     // YES: what came in goes to the user bank
            askKey_.clear();
            if (!p8ToUser(p8Dec_->ram, err)) { show("TAPE IN", err, ""); return; }
            show("TAPE IN", "64 PROGRAMS", "IN USER");
            return;
        }
        if (p8Listen_.load()) {                      // OPEN again: stop
            p8Listen_ = false;
            askKey_.clear();
            show("TAPE IN", "STOPPED", "");
            return;
        }
        if (!p8Dec_) p8Dec_ = std::shared_ptr<p8tape_dec>(new p8tape_dec);
        p8tape_dec_init(p8Dec_.get(), cfg_.sampleRate);
        p8Got_ = false;
        p8Bytes_ = -1;
        askKey_ = "p8listen";
        p8Listen_ = true;
        show("TAPE IN", "PLAY THE TAPE (IN 1+2)", "LISTENING");
        return;
    }
    if (it.kind == 'W') {
        if (askKey_ != "p8write") {
            askKey_ = "p8write";
            show("SAVE USER TAPE", "AS A NEW WAV", "YES?");
            return;
        }
        askKey_.clear();
        std::string name;
        if (!p8WriteTape(name, err)) { show("SAVE USER TAPE", err, ""); return; }
        show("SAVE USER TAPE", name, "SAVED");
    }
}

// (the audio thread) the input, while listening for a tape
void Host::p8Feed(const float *inL, const float *inR, int n) {
    if (!p8Listen_.load(std::memory_order_relaxed) || !p8Dec_ || (!inL && !inR)) return;
    float x[256];
    for (int o = 0; o < n; o += 256) {
        const int k = std::min(256, n - o);
        for (int i = 0; i < k; ++i) {
            const float a = inL ? inL[o + i] : 0.f, b = inR ? inR[o + i] : a;
            x[i] = 0.5f * (a + b);
        }
        if (p8tape_dec_feed(p8Dec_.get(), x, k)) { p8Got_ = true; p8Listen_ = false; return; }
    }
}

// (tick) listening: what arrives, the end
void Host::p8Tick() {
    if (p8Got_.exchange(false)) {
        askKey_ = "p8in";
        show("TAPE IN", "64 PROGRAMS TO USER", "YES?");
        return;
    }
    if (!p8Listen_.load()) return;
    if (askKey_ != "p8listen") { p8Listen_ = false; show("TAPE IN", "STOPPED", ""); return; }   // another key
    if (p8Dec_->bad) {                               // a whole tape with a bad sum: listen on
        p8tape_dec_init(p8Dec_.get(), cfg_.sampleRate);
        show("TAPE IN", "BAD SUM, AGAIN", "LISTENING");
        return;
    }
    const long b = p8Dec_->bytes / 128;
    if (b != p8Bytes_ && p8Dec_->phase >= 2) {
        p8Bytes_ = b;
        show("TAPE IN", "RECEIVING", std::to_string(p8Dec_->n * 100 / P8TAPE_RAM) + " %");
    }
}

// (Record on a poly800 track, the lock held) the track's sound into the chosen place
void Host::p8Store() {
    Track &T = tracks_[sel_];
    const Item *it = pick_ >= 0 && pick_ < int(items_.size()) ? &items_[size_t(pick_)] : nullptr;
    if (!it || it->kind != 'V') { pop("SAVE", "CHOOSE USER/ PLACE"); return; }
    const std::string key = "save";
    if (askKey_ != key || p8StoreAt_ != it->index) {
        askKey_ = key;
        p8StoreAt_ = it->index;
        show("STORE " + T.name, "TO " + p8Name(it->index), "YES?");
        return;
    }
    askKey_.clear();
    T.plug->dumpLine.clear();
    T.plug->message("dump");
    T.plug->poll();
    if (T.plug->dumpLine.compare(0, 8, "poly800 ") != 0) { pop("STORE", "NO ANSWER"); return; }
    p8UserLoad();
    p8User_[size_t(it->index)] = T.plug->dumpLine;
    if (!p8UserSave()) { pop("STORE", "CAN'T WRITE"); return; }
    T.pidx = 100 + it->index;
    T.pset.clear();
    changed();
    listDir();
    show(p8Name(it->index), T.name, "STORED");
}

}  // namespace eps
