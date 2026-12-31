// eps_plugin — a plugin of a plugin track (see eps_plugin.h).
#include "eps_plugin.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

#include "epsp_p8factory.h"

namespace juno {                                     // juno_core.h (linked in with juno~)
int patch_count();
const char *patch_name(int index);
}  // namespace juno
extern "C" int syncussion_preset_count(void);        // syncussion~.cpp, sophie~.cpp
extern "C" const char *syncussion_preset_name(int i);
extern "C" int sophie_preset_count(void);
extern "C" const char *sophie_preset_name(int i);
extern "C" int chords_preset_count(void);            // chords~.cpp, lofichords~.cpp
extern "C" const char *chords_preset_name(int i);
extern "C" int lofichords_preset_count(void);
extern "C" const char *lofichords_preset_name(int i);

namespace eps {

namespace {
std::string afterWords(const std::string &s, int k) {   // the text after the first k words
    size_t i = 0;
    for (int w = 0; w < k && i != std::string::npos; ++w) {
        i = s.find_first_not_of(' ', i);
        if (i == std::string::npos) return "";
        i = s.find(' ', i);
    }
    if (i == std::string::npos) return "";
    i = s.find_first_not_of(' ', i);
    if (i == std::string::npos) return "";
    std::string t = s.substr(i);
    // poly800 writes no-break spaces (one symbol in Pd): plain spaces here
    std::string o;
    for (size_t j = 0; j < t.size(); ++j) {
        if (j + 1 < t.size() && uint8_t(t[j]) == 0xC2 && uint8_t(t[j + 1]) == 0xA0) { o += ' '; ++j; }
        else o += t[j];
    }
    return o;
}
}  // namespace

const std::vector<std::string> &Plugin::names() {
    static const std::vector<std::string> v = {"juno", "tx81z", "poly800", "syncussion", "sophie", "chords", "lofichords"};
    return v;
}

std::vector<std::string> Plugin::presetList(const std::string &name) {
    std::vector<std::string> v;
    if (name == "juno")
        for (int i = 0; i < juno::patch_count(); ++i) v.push_back(juno::patch_name(i));
    else if (name == "tx81z")
        for (int i = 0; i < 160; ++i) {
            char b[8];
            std::snprintf(b, sizeof b, "%c%02d", i < 128 ? "ABCD"[i / 32] : 'I', i % 32 + 1);
            v.push_back(b);
        }
    else if (name == "poly800")
        for (int i = 0; i < 64; ++i) v.push_back("PROG " + std::to_string((i / 8 + 1) * 10 + i % 8 + 1));
    else if (name == "syncussion")
        for (int i = 0; i < syncussion_preset_count(); ++i) v.push_back(syncussion_preset_name(i));
    else if (name == "sophie")
        for (int i = 0; i < sophie_preset_count(); ++i) v.push_back(sophie_preset_name(i));
    else if (name == "chords")
        for (int i = 0; i < chords_preset_count(); ++i) v.push_back(chords_preset_name(i));
    else if (name == "lofichords")
        for (int i = 0; i < lofichords_preset_count(); ++i) v.push_back(lofichords_preset_name(i));
    return v;
}

std::unique_ptr<Plugin> Plugin::make(const std::string &name, const std::string &dir, float sampleRate,
                                     std::string &err) {
    std::string cls;
    std::vector<std::string> args;
    if (name == "juno") cls = "juno~";
    else if (name == "tx81z") { cls = "tx81zn~"; args = {"tx81z-v1.6.bin", "tx81z.nvram"}; }
    else if (name == "poly800") cls = "poly800~";
    else if (name == "syncussion" || name == "sophie" || name == "chords" || name == "lofichords") cls = name + "~";
    else { err = "no plugin " + name; return nullptr; }
    std::unique_ptr<Plugin> p(new Plugin());
    p->name_ = name;
    for (int i = 0; i < kPlugDefCount; ++i)
        if (name == kPlugDefs[i].name) p->def_ = &kPlugDefs[i];
    p->obj_ = PdObject::create(cls, args, dir, sampleRate, p->block_, err);
    if (!p->obj_) return nullptr;
    // its own pictures stay on (lkgfx): poll puts them together, the host shows them (envelopes ...)
    if (name == "poly800") p->obj_->send("ch1 0");    // as epsp-slot: omni
    p->presets_ = presetList(name);
    p->poll();
    return p;
}

void Plugin::midi(int status, int d1, int d2) {
    const int t = status & 0xF0;
    if (name_ == "poly800") {                         // notes as lists, bend as a message
        if (t == 0x90 || t == 0x80) obj_->sendList(0, {float(d1), float(t == 0x80 ? 0 : d2)});
        else if (t == 0xE0) {
            char b[48];
            std::snprintf(b, sizeof b, "bend %g", double(((d2 << 7 | d1) - 8192) / 8192.f));
            obj_->send(b);
        }
        return;
    }
    const int inlet = name_ == "juno" ? 2 : 0;       // raw bytes (juno: its MIDI inlet)
    const int nb = t == 0xC0 || t == 0xD0 ? 2 : 3;
    const int b[3] = {status & 0xFF, d1 & 0x7F, d2 & 0x7F};
    for (int i = 0; i < nb; ++i) obj_->sendFloat(inlet, float(b[i]));
}

void Plugin::preset(int i) {
    char b[48];
    if (name_ == "juno" || drum()) { std::snprintf(b, sizeof b, "preset %d", i); obj_->send(b); }
    else if (name_ == "tx81z") {
        std::snprintf(b, sizeof b, "bank %c %d", i < 128 ? "ABCD"[i / 32] : 'I', i % 32 + 1);
        obj_->send(b);
    } else if (i >= 0 && i < 64) obj_->send(std::string("dump ") + kP8Factory[i]);
    if (i >= 0 && i < int(presets_.size())) shown = presets_[size_t(i)];
    if (name_ == "tx81z") code_ = shown;
    if (name_ != "poly800") askAll();
}

// the kinds of RANDOM/ (their index is what the session keeps: new kinds go at the end);
// tx81z also EVOLVING and STAB (Peter 2026-12-23)
const std::vector<std::string> &Plugin::randomKinds(const std::string &plugin) {
    static const std::vector<std::string> k = {"PLUCK", "BASS", "LEAD", "BRASS", "PAD", "STRINGS", "TOTAL"};
    static const std::vector<std::string> tx = {"PLUCK", "BASS", "LEAD", "BRASS", "PAD", "STRINGS", "TOTAL", "EVOLVING", "STAB"};
    return plugin == "tx81z" ? tx : k;
}

void Plugin::random(int kind, unsigned seed) {
    const auto &k = randomKinds(name_);
    if (kind < 0 || kind >= int(k.size())) return;
    std::string w = k[size_t(kind)];
    for (char &c : w) c = char(std::tolower(static_cast<unsigned char>(c)));
    obj_->send("random " + w + " " + std::to_string(seed % 16000000u + 1u));   // (a float: exact below 2^24)
    shown = "RANDOM " + k[size_t(kind)];
    if (name_ == "tx81z") code_.clear();
    if (name_ != "poly800") askAll();
}

void Plugin::param(const std::string &nm, int v) {
    pval[nm] = v;
    turning = nm;
    turningMs = nowMs;
    obj_->send("n " + nm + " " + std::to_string(v));
}

void Plugin::ask(const std::string &nm) {
    if (name_ == "poly800" || drum()) obj_->send("ninfo " + nm);
}

void Plugin::askAll() {
    if (name_ == "juno" || drum()) obj_->send("dump");
    else if (name_ == "tx81z") obj_->send("dumpreq");
    else if (def_)
        for (int r = 0; r < def_->rows; ++r)
            for (const char *nm : def_->row[r].names) if (*nm) ask(nm);
}

void Plugin::init() {
    if (name_ == "poly800") obj_->send(std::string("dump ") + kP8Factory[0]);
    else obj_->send("init");
    shown = "INIT";
    askAll();
}

void Plugin::poll() {
    for (const std::string &m : obj_->take()) {
        std::istringstream is(m);
        std::string w, a;
        is >> w;
        if (w == "info" || w == "fm") {              // info <name> <0-127> <text>
            int v = 0;
            if (!(is >> a >> v)) continue;
            const bool held = a == turning && nowMs - turningMs < 1000.0;   // a switch answers with the
            if (!held) pval[a] = v;                                          // middle of its zone
            ptext[a] = afterWords(m, 3);
        } else if (w == "preset") {                  // preset <i> <name> (juno's list)
            int i = -1;
            if (!(is >> i) || i < 0 || i > 1023) continue;
            if (int(presets_.size()) <= i) presets_.resize(size_t(i + 1));
            presets_[size_t(i)] = afterWords(m, 2);
        } else if (w == "lkgfx") {                    // F0 7D 4C 4B 02 <page> <x> <n> <7-bit packed> F7 | ... 03 F7
            std::vector<int> b;
            int v;
            while (is >> v) b.push_back(v);
            if (b.size() >= 6 && b[0] == 0xF0 && b[1] == 0x7D && b[4] == 0x03) { picNew = true; continue; }
            if (b.size() < 9 || b[0] != 0xF0 || b[1] != 0x7D || b[4] != 0x02) continue;
            const int page = b[5], x = b[6], n = b[7];
            if (page < 0 || page >= 6 || x < 0 || n <= 0 || x + n > 128) continue;
            size_t k = 8;
            for (int i = 0; i < n && k < b.size(); i += 7) {   // groups: the high bits, then up to 7 bytes
                const int hi = b[k++];
                for (int j = 0; j < 7 && i + j < n && k < b.size(); ++j)
                    pic[page][x + i + j] = uint8_t((b[k++] & 0x7F) | ((hi >> j & 1) << 7));
            }
        } else if (w == "bank") {                     // bank <n> poly800 ... (a dump or tape read)
            int i = -1;
            if (!(is >> i) || i < 0 || i >= 64) continue;
            bankIn[size_t(i)] = afterWords(m, 2);
            ++bankGot;
        } else if (w == "dump") {                     // dump poly800 ... (its sound now)
            dumpLine = afterWords(m, 1);
        } else if (w == "syxstatus") {
            syxStatus = afterWords(m, 1);
        } else if (w == "name" || w == "voice") {     // tx81z: A04 <its name>
            shown = (w == "voice" && !code_.empty() ? code_ + " " : "") + afterWords(m, 1);
        }
    }
}

void Plugin::process(float *l, float *r, int n) { obj_->process(l, r, n); }

}  // namespace eps
