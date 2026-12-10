// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Peter
//
// se70~ -- the Boss SE-70 (1992, Super Effects Processor: 45 algorithms from hall to vocoder and guitar multis)
// as a Pd object for the Mac. Its own firmware runs on Gearmulator's emulation of the unit (OL-3S: the H8/510 CPU,
// the CSP DSP with its JIT, converters, analog path); this object links Gearmulator's libraries (built by the
// Makefile from a checkout, see README). The ROM of your SE-70 is read at run time; nothing of Roland is part of
// this object. Mac only: the effect is not meant for the Bela.
//
//   [se70~ <folder>]     folder: where the ROM is (default: the folder of the patch): a 512 KiB image of the
//                        SE-70 firmware (IC29, 27C4001), any name ending in .bin
//
//   inlet 1   signal: left (or mono); any: a message, see below
//   inlet 2   signal: right. Not connected: mono (the left input on both sides)
//   inlet 3   any: a message
//   outlet 1  signal, left       outlet 2  signal, right
//   outlet 3  messages, see below
//
// The parameters are the ones of the current algorithm, in the order of the patch record (the plugin's names,
// lower case, without the algorithm prefix; the same name in two blocks of a multi gets the block first:
// "reverb.level"). "params" lists them. A preset or an algorithm brings its own set.
//
// Messages:
//   <param> <0-127>        set a parameter of the current algorithm, spread over its range
//   val <param> <raw>      in the unit's own steps          get <param>  -> value ...
//   p <n> <raw>            by number (1 = the first)        ctl <n> <0-127>
//   params                 -> param <n> <name> <lo> <hi> <raw> <text>, one per parameter
//   algo <1-45>            the algorithm with its initial settings (the firmware's own init record)
//   preset <1-100>         factory preset, standard bank    guitar <1-100>  the guitar bank
//   step <+1|-1>           the next / previous preset of the last bank
//   list                   -> entry <n> <name> for the last bank (algos: the 45 algorithms)
//   level <0-100>          master level of the patch        input <0-100>  INPUT knob (54: as the unit ships)
//   dump                   -> dump se70 <algorithm 1-45> <raw ...>; dump se70 ... restores it
//   bypass 0|1             library <folder>   (boots again) print   status -> status <ready> <algo> <bypass> <jit>
//
// Outlet 3: value <param> <0-127> <raw> <text>, display <title> <text>, algo <n> <name>, preset <bank> <n> <name>,
// param ..., entry ..., dump ..., ready 1|0
#include "m_pd.h"
#include "g_canvas.h"

#include "ol3s/ol3sLib/ol3s.h"
#include "ol3s/ol3sLib/ol3sfactorypresets.h"
#include "ol3s/ol3sLib/ol3sliveedit.h"
#include "ol3s/ol3sLib/ol3ssysex.h"
#include "ol3s/ol3sLib/frontPanel.h"
#include "ol3s/ol3sLib/rom.h"

#include "se70_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/mman.h>
#include <unistd.h>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {

using boss::ol3s::Algorithm;
using boss::ol3s::Buffer;
using boss::ol3s::FactoryBank;
using boss::ol3s::FactoryPresets;
using boss::ol3s::ParameterEncoding;
using boss::ol3s::ParameterField;

t_class* se70_class = nullptr;
t_class* proxy_class = nullptr;

struct Obj;
struct Proxy {
    t_pd pd;
    Obj* owner;
};

// Everything the boot thread makes; handed to the object when it is done.
struct Unit {
    std::vector<uint8_t> rom;
    std::unique_ptr<boss::Ol3s> dev;
    std::optional<FactoryPresets> presets;
    std::string file, error;
    bool jit = true;
};

struct State {
    std::unique_ptr<Unit> unit;
    std::thread boot;
    std::atomic<int> booting{0};     // 0 none, 1 running, 2 ready, 3 failed
    std::unique_ptr<Unit> booted;
    std::string library;
    bool rebootPending = false;
    // the patch as the object has it: the temp record (algorithm in byte 0), the master level, INPUT
    Buffer record;
    int input = 54;
    FactoryBank bank = FactoryBank::Standard;
    int presetIndex = -1;            // in bank, -1 none
    // audio
    float sr = 44100;
    bool bypass = false, mono = false;
    std::vector<synthLib::SMidiEvent> midiIn, midiOut;
    uint32_t sequence = 0;
};

struct Obj {
    t_object obj;
    t_float f;
    t_outlet* info;
    t_canvas* canvas;
    Proxy proxy;
    t_clock* poll;
    State* s;
};

// ---- ROM --------------------------------------------------------------------------------------

std::string join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    return a.back() == '/' ? a + b : a + "/" + b;
}

// the first file in the folder that is a valid SE-70 image (512 KiB, the firmware's markers)
bool find_rom(const std::string& folder, std::vector<uint8_t>& data, std::string& file) {
    DIR* d = opendir(folder.c_str());
    if (!d) return false;
    std::vector<std::string> names;
    while (dirent* e = readdir(d)) names.push_back(e->d_name);
    closedir(d);
    std::sort(names.begin(), names.end());
    for (const auto& n : names) {
        if (n.empty() || n[0] == '.') continue;
        const std::string path = join(folder, n);
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) continue;
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        if (size != long(boss::Rom::Size)) { std::fclose(f); continue; }
        std::fseek(f, 0, SEEK_SET);
        data.resize(size_t(size));
        const bool ok = std::fread(data.data(), 1, data.size(), f) == data.size();
        std::fclose(f);
        if (ok && boss::Rom::hasRequiredMarkers(data.data(), data.size())) { file = path; return true; }
    }
    data.clear();
    return false;
}

// Can this process map memory to write and then execute it (the CSP JIT)? A Pd built with the hardened runtime and
// without the JIT entitlement cannot; Gearmulator's JIT would throw on its own thread then. So ask first, and run
// the DSP on its interpreter if not (about four times the CPU, still fine on a Mac).
bool jit_possible() {
#if defined(__APPLE__) && defined(MAP_JIT)
    const size_t size = size_t(getpagesize());
    void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
    if (p == MAP_FAILED) return false;
    munmap(p, size);
#endif
    return true;
}

// The unit: construct, run the firmware's factory reset (it powers up on the play screen afterwards, about 15 s
// of emulated time), then the presets from the same ROM.
std::unique_ptr<Unit> boot_unit(const std::string& folder, float sr) {
    auto u = std::make_unique<Unit>();
    if (!find_rom(folder, u->rom, u->file)) {
        u->error = "no SE-70 ROM (512 KiB, firmware 1.01 or 1.03) in " + folder;
        return u;
    }
    std::string err;
    u->presets = FactoryPresets::extract(u->rom.data(), u->rom.size(), &err);
    if (!u->presets) {
        u->error = "the factory presets are not readable from " + u->file + ": " + err;
        return u;
    }
    synthLib::DeviceCreateParams p;
    p.romData = u->rom;
    u->dev = std::make_unique<boss::Ol3s>(p);
    if (!u->dev->isValid()) {
        u->error = u->file + " is not an SE-70 firmware";
        u->dev.reset();
        return u;
    }
    u->jit = jit_possible();
    if (!u->jit) u->dev->cspDispatcher().forceNoJit = true;
    u->dev->setSamplerate(sr);
    u->dev->factoryReset(false);
    return u;
}

// ---- the patch record -------------------------------------------------------------------------

const FactoryPresets& presets(Obj* x) { return *x->s->unit->presets; }

int algorithm(const Buffer& r) { return r.empty() ? 0 : std::min<int>(r[0], 44); }

// The parameter fields of an algorithm in the order of kParams: the layout after the header (algorithm, master
// level, the on/off bytes), before the assigns (record offset 0x68 on), as the plugin's controller does it.
std::vector<const ParameterField*> fields(Obj* x, int a) {
    std::vector<const ParameterField*> out;
    const auto& layout = presets(x).getParameterLayout(Algorithm(a));
    const auto firstAssign = std::find_if(layout.begin(), layout.end(), [](const auto& f) { return f.recordOffset >= 0x68; });
    const int before = int(firstAssign - layout.begin());
    const int count = se70::kFirst[a + 1] - se70::kFirst[a];
    const int header = before - count;
    if (header < 2) return out;
    for (auto it = layout.begin() + header; it != firstAssign; ++it) out.push_back(&*it);
    return out;
}
const ParameterField* field_at(Obj* x, int a, uint8_t recordOffset) {
    for (const auto& f : presets(x).getParameterLayout(Algorithm(a)))
        if (f.recordOffset == recordOffset) return &f;
    return nullptr;
}

int read_field(const Buffer& r, const ParameterField& f) {
    if (f.address + f.wireSize() > r.size()) return 0;
    return f.wireSize() == 1 ? r[f.address] : boss::ol3s::unpackTwoByte(r.data() + f.address);
}
uint16_t encode(int raw, const ParameterField& f) {
    const int maximum = f.encoding == ParameterEncoding::Byte ? 0x7F : f.encoding == ParameterEncoding::ByteAsWord14 ? 0xFF : 0x3FFF;
    return uint16_t(std::clamp(raw, 0, maximum));
}
void write_field(Buffer& r, const ParameterField& f, uint16_t v) {
    if (f.address + f.wireSize() > r.size()) return;
    if (f.wireSize() == 1) r[f.address] = uint8_t(v);
    else boss::ol3s::packTwoByte(v, r.data() + f.address);
}

void queue_sysex(Obj* x, const Buffer& inner) {   // as the plugin's controller: in an ordered edit envelope
    auto& S = *x->s;
    S.sequence = (S.sequence + 1) & 0x0fffffff;
    if (!S.sequence) S.sequence = 1;
    synthLib::SMidiEvent ev(synthLib::MidiEventSource::Editor);
    const auto msg = boss::ol3s::editEnvelope(11, S.sequence, inner.data() + 1, inner.size() - 2);
    ev.sysex.assign(msg.begin(), msg.end());
    S.midiIn.push_back(std::move(ev));
}

// the whole record into the firmware's temp buffer, then the Sound Change Request that applies it
void send_record(Obj* x) {
    auto& S = *x->s;
    if (!S.unit || S.record.empty()) return;
    const auto a = Algorithm(algorithm(S.record));
    queue_sysex(x, boss::ol3s::buildDataSet(0, boss::ol3s::kAddrTemporaryBuffer, S.record.data(), S.record.size()));
    queue_sysex(x, boss::ol3s::setTemporarySoundChangeRequest(0, presets(x).getSoundChangeRequestOffset(a), a));
}

void send_input(Obj* x) {
    auto& S = *x->s;
    if (!S.unit) return;
    std::vector<synthLib::SMidiEvent> ev;
    boss::frontPanel::sendInputVolume(ev, float(S.input) * 0.01f);
    for (auto& e : ev) S.midiIn.push_back(std::move(e));
}

// ---- output -----------------------------------------------------------------------------------

std::string text(const se70::Param& p, int raw) {
    if (p.list >= 0) {
        const auto& l = se70::kLists[p.list];
        return l.text[std::clamp(raw, 0, l.n - 1)];
    }
    char b[48];
    const double v = raw * double(p.scale) + double(p.offset);
    if (std::strstr(p.format, "%d")) std::snprintf(b, sizeof b, p.format, int(std::lround(v)));
    else std::snprintf(b, sizeof b, p.format, v);
    return b;
}
double to_cc(const se70::Param& p, int raw) { return p.hi > p.lo ? double(raw - p.lo) * 127.0 / double(p.hi - p.lo) : 0; }
int to_raw(const se70::Param& p, double cc) {
    cc = std::clamp(cc, 0.0, 127.0);
    return p.lo + int(std::lround(cc * (p.hi - p.lo) / 127.0));
}

int raw_of(Obj* x, int n) {   // n: 0-based in the current algorithm
    const int a = algorithm(x->s->record);
    const auto fs = fields(x, a);
    return n < int(fs.size()) ? read_field(x->s->record, *fs[size_t(n)]) : 0;
}

void report(Obj* x, int n, bool asValue) {
    const int a = algorithm(x->s->record);
    const auto& p = se70::kParams[se70::kFirst[a] + n];
    const int raw = raw_of(x, n);
    t_atom at[4];
    if (asValue) {
        SETSYMBOL(at, gensym(p.name));
        SETFLOAT(at + 1, t_float(to_cc(p, raw)));
        SETFLOAT(at + 2, t_float(raw));
        SETSYMBOL(at + 3, gensym(text(p, raw).c_str()));
        outlet_anything(x->info, gensym("value"), 4, at);
    } else {
        SETSYMBOL(at, gensym(p.title));
        SETSYMBOL(at + 1, gensym(text(p, raw).c_str()));
        outlet_anything(x->info, gensym("display"), 2, at);
    }
}

void out_algo(Obj* x) {
    const int a = algorithm(x->s->record);
    t_atom at[2];
    SETFLOAT(at, t_float(a + 1));
    SETSYMBOL(at + 1, gensym(se70::kAlgorithms[a]));
    outlet_anything(x->info, gensym("algo"), 2, at);
}

const char* bank_name(FactoryBank b) { return b == FactoryBank::Standard ? "standard" : b == FactoryBank::Guitar ? "guitar" : "algo"; }

// ---- edits ------------------------------------------------------------------------------------

int find_param(Obj* x, const char* name) {
    const int a = algorithm(x->s->record);
    for (int i = se70::kFirst[a]; i < se70::kFirst[a + 1]; ++i)
        if (!std::strcmp(se70::kParams[i].name, name)) return i - se70::kFirst[a];
    return -1;
}

void set_param(Obj* x, int n, int raw, bool show) {
    auto& S = *x->s;
    if (!S.unit) { pd_error(x, "se70~: not ready"); return; }
    const int a = algorithm(S.record);
    const auto fs = fields(x, a);
    if (n < 0 || n >= int(fs.size())) return;
    const auto& p = se70::kParams[se70::kFirst[a] + n];
    raw = std::clamp(raw, p.lo, p.hi);
    const auto& f = *fs[size_t(n)];
    const uint16_t v = encode(raw, f);
    write_field(S.record, f, v);
    const boss::ol3s::LiveEdit edit{Algorithm(a), f.recordOffset, v};
    queue_sysex(x, edit.message());
    if (show) report(x, n, false);
}

void set_level(Obj* x, int v) {
    auto& S = *x->s;
    if (!S.unit) return;
    const int a = algorithm(S.record);
    const auto* f = field_at(x, a, 1);
    if (!f) return;
    v = std::clamp(v, 0, 100);
    write_field(S.record, *f, encode(v, *f));
    queue_sysex(x, boss::ol3s::LiveEdit{Algorithm(a), f->recordOffset, encode(v, *f)}.message());
    t_atom at[2];
    SETSYMBOL(at, gensym("Master Level"));
    char b[16];
    std::snprintf(b, sizeof b, "%d", v);
    SETSYMBOL(at + 1, gensym(b));
    outlet_anything(x->info, gensym("display"), 2, at);
}

void show_all(Obj* x) {
    const int a = algorithm(x->s->record);
    for (int n = 0; n < se70::kFirst[a + 1] - se70::kFirst[a]; ++n) report(x, n, true);
}

void load_preset(Obj* x, FactoryBank bank, int index) {
    auto& S = *x->s;
    if (!S.unit) { pd_error(x, "se70~: not ready"); return; }
    const auto& b = presets(x).getBank(bank);
    if (b.empty()) return;
    index = ((index % int(b.size())) + int(b.size())) % int(b.size());
    const auto& preset = b[size_t(index)];
    S.record.assign(preset.data.begin(), preset.data.end());
    S.bank = bank;
    S.presetIndex = index;
    send_record(x);
    out_algo(x);
    t_atom at[3];
    SETSYMBOL(at, gensym(bank_name(bank)));
    SETFLOAT(at + 1, t_float(index + 1));
    SETSYMBOL(at + 2, gensym(bank == FactoryBank::Fixed ? se70::kAlgorithms[index] : preset.name.c_str()));
    outlet_anything(x->info, gensym("preset"), 3, at);
    show_all(x);
}

// dump se70 <algorithm 1-45> <raw ...>: the algorithm's init record with these values
void restore(Obj* x, int argc, t_atom* argv) {
    auto& S = *x->s;
    if (!S.unit || argc < 2) return;
    const int a = std::clamp(int(atom_getfloat(argv + 1)) - 1, 0, 44);
    const auto& init = presets(x).getPreset(FactoryBank::Fixed, uint8_t(a));
    S.record.assign(init.data.begin(), init.data.end());
    const auto fs = fields(x, a);
    for (int n = 0; n + 2 < argc && n < int(fs.size()); ++n) {
        const auto& p = se70::kParams[se70::kFirst[a] + n];
        write_field(S.record, *fs[size_t(n)], encode(std::clamp(int(atom_getfloat(argv + 2 + n)), p.lo, p.hi), *fs[size_t(n)]));
    }
    S.presetIndex = -1;
    send_record(x);
    out_algo(x);
    show_all(x);
}

// ---- boot -------------------------------------------------------------------------------------

void start_boot(Obj* x) {
    auto& S = *x->s;
    if (S.booting.load() == 1) { S.rebootPending = true; return; }
    if (S.boot.joinable()) S.boot.join();
    S.booted.reset();
    S.booting = 1;
    const std::string lib = S.library;
    const float sr = S.sr;
    S.boot = std::thread([x, lib, sr] {
        auto u = boot_unit(lib, sr);
        const bool ok = u->dev != nullptr;
        x->s->booted = std::move(u);
        x->s->booting.store(ok ? 2 : 3, std::memory_order_release);
    });
    post("se70~: booting the firmware (factory reset) from %s ...", lib.c_str());
    clock_delay(x->poll, 50);
}

void install(Obj* x) {
    auto& S = *x->s;
    if (S.boot.joinable()) S.boot.join();
    const int st = S.booting.exchange(0);
    t_atom at;
    if (st == 3) {
        pd_error(x, "se70~: %s", S.booted->error.c_str());
        S.booted.reset();
        SETFLOAT(&at, 0);
        outlet_anything(x->info, gensym("ready"), 1, &at);
    } else if (st == 2) {
        S.unit = std::move(S.booted);
        if (S.unit->dev->getSamplerate() != S.sr) S.unit->dev->setSamplerate(S.sr);
        S.midiIn.clear();
        post("se70~: ready (%s)%s", S.unit->file.c_str(),
             S.unit->jit ? "" : ", DSP interpreted: this Pd may not create JIT code (hardened runtime)");
        SETFLOAT(&at, 1);
        outlet_anything(x->info, gensym("ready"), 1, &at);
        send_input(x);
        if (S.record.empty()) load_preset(x, FactoryBank::Standard, 0);
        else { send_record(x); out_algo(x); show_all(x); }
    }
    if (S.rebootPending) {
        S.rebootPending = false;
        start_boot(x);
    }
}

void poll(Obj* x) {
    const int st = x->s->booting.load(std::memory_order_acquire);
    if (st >= 2) install(x);
    if (x->s->booting.load() == 1) clock_delay(x->poll, 50);
}

// ---- audio ------------------------------------------------------------------------------------

t_int* perform(t_int* w) {
    Obj* x = reinterpret_cast<Obj*>(w[1]);
    auto& S = *x->s;
    const int n = int(w[2]);
    float* inL = reinterpret_cast<float*>(w[3]);
    float* inR = S.mono ? inL : reinterpret_cast<float*>(w[4]);
    float* outL = reinterpret_cast<float*>(w[5]);
    float* outR = reinterpret_cast<float*>(w[6]);
    if (S.bypass || !S.unit) {   // booting, no ROM or bypass: the input as it is
        if (outL != inL) std::memmove(outL, inL, sizeof(float) * size_t(n));
        if (outR != inR) std::memmove(outR, inR, sizeof(float) * size_t(n));
        return w + 7;
    }
    // inlets and outlets may share buffers: the device reads all input before it writes (it copies into its
    // own converters first), but keep it safe with a copy
    static thread_local std::vector<float> l, r;
    l.assign(inL, inL + n);
    r.assign(inR, inR + n);
    synthLib::TAudioInputs in{l.data(), r.data(), nullptr, nullptr};
    synthLib::TAudioOutputs out{};
    out[0] = outL;
    out[1] = outR;
    S.midiOut.clear();
    S.unit->dev->process(in, out, size_t(n), S.midiIn, S.midiOut);
    S.midiIn.clear();
    S.midiOut.clear();   // LCD and LED frames for an editor: not used
    return w + 7;
}

bool right_connected(Obj* x) {
    if (!x->canvas) return true;
    t_linetraverser t;
    linetraverser_start(&t, x->canvas);
    while (linetraverser_next(&t))
        if (t.tr_ob2 == &x->obj && t.tr_inno == 1) return true;
    return false;
}

void dsp(Obj* x, t_signal** sp) {
    auto& S = *x->s;
    S.sr = sp[0]->s_sr;
    S.mono = !right_connected(x);
    if (S.unit && S.unit->dev->getSamplerate() != S.sr) S.unit->dev->setSamplerate(S.sr);
    dsp_add(perform, 6, x, t_int(sp[0]->s_n), sp[0]->s_vec, sp[1]->s_vec, sp[2]->s_vec, sp[3]->s_vec);
}

// ---- messages ---------------------------------------------------------------------------------

std::string resolve(Obj* x, const std::string& p) {
    if (p.empty()) return canvas_getdir(x->canvas)->s_name;
    if (p[0] == '/') return p;
    if (p[0] == '~') {
        const char* h = std::getenv("HOME");
        return std::string(h ? h : "") + p.substr(1);
    }
    return join(canvas_getdir(x->canvas)->s_name, p);
}

void print_all(Obj* x) {
    auto& S = *x->s;
    if (!S.unit) { post("se70~: %s, library %s", S.booting.load() ? "booting" : "no ROM", S.library.c_str()); return; }
    const int a = algorithm(S.record);
    post("se70~: %s, algorithm %d %s, %s input", S.unit->file.c_str(), a + 1, se70::kAlgorithms[a], S.mono ? "mono" : "stereo");
    for (int n = 0; n < se70::kFirst[a + 1] - se70::kFirst[a]; ++n) {
        const auto& p = se70::kParams[se70::kFirst[a] + n];
        const int raw = raw_of(x, n);
        post("  %2d %-26s %4d  %s  (%d..%d)", n + 1, p.name, raw, text(p, raw).c_str(), p.lo, p.hi);
    }
}

void message(Obj* x, t_symbol* s, int argc, t_atom* argv) {
    auto& S = *x->s;
    const std::string m = s->s_name;
    const int v = argc > 0 ? int(atom_getfloat(argv)) : 0;
    if (S.unit) {
        const int n = find_param(x, s->s_name);
        if (n >= 0) {
            if (argc > 0) set_param(x, n, to_raw(se70::kParams[se70::kFirst[algorithm(S.record)] + n], atom_getfloat(argv)), true);
            else report(x, n, true);
            return;
        }
    }
    if (m == "val" && argc >= 2) {
        const int n = S.unit ? find_param(x, atom_getsymbol(argv)->s_name) : -1;
        if (n < 0) { pd_error(x, "se70~: val: no parameter %s in this algorithm", atom_getsymbol(argv)->s_name); return; }
        set_param(x, n, int(std::lround(atom_getfloat(argv + 1))), true);
    } else if (m == "p" && argc >= 2) {
        set_param(x, v - 1, int(std::lround(atom_getfloat(argv + 1))), true);
    } else if (m == "ctl" && argc >= 2) {
        if (!S.unit) return;
        const int a = algorithm(S.record);
        if (v >= 1 && v <= se70::kFirst[a + 1] - se70::kFirst[a])
            set_param(x, v - 1, to_raw(se70::kParams[se70::kFirst[a] + v - 1], atom_getfloat(argv + 1)), true);
    } else if (m == "get" && argc >= 1) {
        const int n = S.unit ? find_param(x, atom_getsymbol(argv)->s_name) : -1;
        if (n >= 0) report(x, n, true);
    } else if (m == "params") {
        if (!S.unit) return;
        const int a = algorithm(S.record);
        for (int n = 0; n < se70::kFirst[a + 1] - se70::kFirst[a]; ++n) {
            const auto& p = se70::kParams[se70::kFirst[a] + n];
            const int raw = raw_of(x, n);
            t_atom at[6];
            SETFLOAT(at, t_float(n + 1));
            SETSYMBOL(at + 1, gensym(p.name));
            SETFLOAT(at + 2, t_float(p.lo));
            SETFLOAT(at + 3, t_float(p.hi));
            SETFLOAT(at + 4, t_float(raw));
            SETSYMBOL(at + 5, gensym(text(p, raw).c_str()));
            outlet_anything(x->info, gensym("param"), 6, at);
        }
    } else if (m == "algo" && argc >= 1) {
        load_preset(x, FactoryBank::Fixed, v - 1);
    } else if (m == "preset" && argc >= 1) {
        load_preset(x, FactoryBank::Standard, v - 1);
    } else if (m == "guitar" && argc >= 1) {
        load_preset(x, FactoryBank::Guitar, v - 1);
    } else if (m == "step") {
        load_preset(x, S.bank, S.presetIndex + (argc > 0 ? v : 1));
    } else if (m == "list" || m == "algos") {
        if (!S.unit) return;
        const auto bank = m == "algos" ? FactoryBank::Fixed : S.bank;
        const auto& b = presets(x).getBank(bank);
        for (size_t k = 0; k < b.size(); ++k) {
            t_atom at[2];
            SETFLOAT(at, t_float(k + 1));
            SETSYMBOL(at + 1, gensym(bank == FactoryBank::Fixed ? se70::kAlgorithms[k] : b[k].name.c_str()));
            outlet_anything(x->info, gensym("entry"), 2, at);
        }
    } else if (m == "level" && argc >= 1) {
        set_level(x, v);
    } else if (m == "input" && argc >= 1) {
        S.input = std::clamp(v, 0, 100);
        send_input(x);
    } else if (m == "dump") {
        if (argc == 0) {
            if (!S.unit) return;
            const int a = algorithm(S.record);
            const int count = se70::kFirst[a + 1] - se70::kFirst[a];
            std::vector<t_atom> at(size_t(count + 2));
            SETSYMBOL(&at[0], gensym("se70"));
            SETFLOAT(&at[1], t_float(a + 1));
            for (int n = 0; n < count; ++n) SETFLOAT(&at[size_t(n + 2)], t_float(raw_of(x, n)));
            outlet_anything(x->info, gensym("dump"), int(at.size()), at.data());
        } else if (argv[0].a_type == A_SYMBOL && atom_getsymbol(argv) == gensym("se70")) {
            restore(x, argc, argv);
        }
    } else if (m == "bypass") {
        S.bypass = v != 0;
    } else if (m == "library") {
        S.library = resolve(x, argc > 0 && argv[0].a_type == A_SYMBOL ? atom_getsymbol(argv)->s_name : "");
        S.unit.reset();
        start_boot(x);
    } else if (m == "print") {
        print_all(x);
    } else if (m == "status") {
        t_atom at[4];
        SETFLOAT(at, S.unit ? 1 : 0);
        SETFLOAT(at + 1, t_float(algorithm(S.record) + 1));
        SETFLOAT(at + 2, S.bypass ? 1 : 0);
        SETFLOAT(at + 3, S.unit && S.unit->jit ? 1 : 0);
        outlet_anything(x->info, gensym("status"), 4, at);
    } else {
        pd_error(x, "se70~: unknown message %s%s", s->s_name, S.unit ? "" : " (not ready)");
    }
}

void proxy_any(Proxy* p, t_symbol* s, int argc, t_atom* argv) { message(p->owner, s, argc, argv); }

void* obj_new(t_symbol*, int argc, t_atom* argv) {
    Obj* x = reinterpret_cast<Obj*>(pd_new(se70_class));
    x->s = new State();
    x->canvas = canvas_getcurrent();
    std::string lib;
    if (argc > 0 && argv[0].a_type == A_SYMBOL) lib = atom_getsymbol(argv)->s_name;
    inlet_new(&x->obj, &x->obj.ob_pd, &s_signal, &s_signal);
    x->proxy.pd = proxy_class;
    x->proxy.owner = x;
    inlet_new(&x->obj, &x->proxy.pd, nullptr, nullptr);
    outlet_new(&x->obj, &s_signal);
    outlet_new(&x->obj, &s_signal);
    x->info = outlet_new(&x->obj, nullptr);
    x->poll = clock_new(x, reinterpret_cast<t_method>(poll));
    x->s->library = resolve(x, lib);
    if (sys_getsr() > 0) x->s->sr = sys_getsr();
    start_boot(x);
    return x;
}

void obj_free(Obj* x) {
    clock_free(x->poll);
    if (x->s->boot.joinable()) x->s->boot.join();
    delete x->s;
}

}  // namespace

extern "C" {
__attribute__((visibility("default"))) void se70_tilde_setup(void) {
    se70_class = class_new(gensym("se70~"), reinterpret_cast<t_newmethod>(obj_new), reinterpret_cast<t_method>(obj_free),
                           sizeof(Obj), CLASS_DEFAULT, A_GIMME, 0);
    CLASS_MAINSIGNALIN(se70_class, Obj, f);
    class_addmethod(se70_class, reinterpret_cast<t_method>(dsp), gensym("dsp"), A_CANT, 0);
    class_addanything(se70_class, reinterpret_cast<t_method>(message));
    proxy_class = class_new(gensym("se70~-proxy"), nullptr, nullptr, sizeof(Proxy), CLASS_PD, A_NULL);
    class_addanything(proxy_class, reinterpret_cast<t_method>(proxy_any));
}
}
