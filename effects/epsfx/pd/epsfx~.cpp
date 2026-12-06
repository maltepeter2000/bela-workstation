// epsfx~: the effects of the Ensoniq EPS-16 PLUS as a Pd object of their own, for the Bela
// performance tool: the ROM effects and effect files (EFE type 24) run on the ES5510 model of
// eps~ (instruments/eps/pd/engine: es5510, eps_fx), with the ROM and OS of the user's EPS read
// from a library folder at run time (nothing of Ensoniq is part of this object).
//
//   [epsfx~ <library folder> <pairs>]   pairs 1 (default): stereo in, into the effect's FX1
//                                        bus; 2: two stereo pairs, FX1 and FX2 as on the EPS
//   signal inlets: L R (FX1), with pairs 2 also L R (FX2); outlets: L R, messages
//
// For efficiency: the 68000 of the EPS (Musashi) only runs when an effect loads, a parameter
// changes and in the real-time routine (77 Hz), never per sample; the chip sleeps when the
// input is silent and the output has died away (idle 1); with thread 1 it runs on a core of its
// own, one block later (Bela Gem: 4 cores).
#include "m_pd.h"

#include "eps_fxcat.h"
#include "eps_fx.h"
#include "eps_fs.h"
#include "eps_loader.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <dirent.h>
#include <pthread.h>
#include <time.h>
#endif

namespace {

t_class* epsfx_class = nullptr;

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    return a.back() == '/' ? a + b : a + "/" + b;
}
std::vector<uint8_t> read_whole(const std::string& path) {
    std::vector<uint8_t> v;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return v;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n > 0) {
        v.resize(size_t(n));
        if (std::fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    }
    std::fclose(f);
    return v;
}
bool ends_with(const std::string& n, const char* s) {
    const size_t k = std::strlen(s);
    return n.size() > k && n.compare(n.size() - k, k, s) == 0;
}
int efe_type(const std::vector<uint8_t>& d) { return d.size() >= 0x40 && d[0] == 0x0d ? d[0x32] : -1; }
std::string efe_title(std::string n) {   // "CMP+DST+RV+X.[24].EFE" -> "CMP+DST+RV+X"
    const size_t k = n.find(".[");
    if (k != std::string::npos) n.resize(k);
    else if (ends_with(lower(n), ".efe")) n.resize(n.size() - 4);
    return n;
}
std::string underscores(std::string s) {
    for (char& c : s) if (c == ' ') c = '_';
    return s;
}
// The block of an effect file (without the 512-byte EFE header), cut to its stored length.
bool trim_block(std::vector<uint8_t>& d) {
    if (d.size() < 0x100) return false;
    const uint32_t len = (uint32_t(d[2] << 8 | d[3]) >> 4) << 12 | (uint32_t(d[0] << 8 | d[1]) >> 4);
    if (len >= 0x100 && len <= d.size()) d.resize((len + 1) & ~1u);
    return true;
}

// An effect to choose: from the ROM, an EFE file or a file in a disk image.
struct Source {
    std::string name, folder;
    char kind = 'R';             // R the ROM, F an EFE file, I in an image
    std::string file, path;      // F: the file; I: the image and the file's path in it
    uint32_t offset = 0, size = 0;
    int rom = -1;                // R: ROM effect k (0 ..), as the EPS numbers them
};

// The ES5510 on a core of its own: the audio thread hands it a block and takes the result of
// the block before (one block of latency). No locks, no system calls on the audio side.
struct Worker {
    std::thread th;
    std::atomic<int> state{0};   // 0 idle, 1 a block to do, 2 done
    std::atomic<bool> quit{false};
    std::function<void()> job;
};

struct Fx {
    eps::FxMachine m;
    double rate = 44643.0;
    // resampling to and from the ESP rate (as in eps~): the inputs linearly between two Pd
    // samples, the output between the last two ESP outputs (one ESP frame late)
    double clock = 0, next = 0, t0 = 0, t1 = 0;
    float prev[4] = {}, o0[2] = {}, o1[2] = {};
    // idle: Pd samples of silent input / silent ESP output, asleep
    double quietIn = 0, quietOut = 0;
    bool asleep = false;
    int16_t lastL = 0, lastR = 0;            // the last ESP output: a still output is constant
};

}  // namespace

struct t_epsfx {
    t_object obj;
    t_float f;
    t_outlet* info;
    t_clock* tickClock;
    t_clock* infoClock;
    int pairs;
    float sr;
    int n;                                   // block size
    Fx* fx;
    std::string* lib;
    std::vector<uint8_t>* rom;
    std::vector<uint8_t>* os;
    std::vector<Source>* sources;
    int current;                             // the source that plays (-1 none)
    int mix;                                 // 0 dry .. 127 wet (default: wet, a send effect)
    bool bypass, idleOn, threaded;
    int mods[16];
    Worker* worker;
    std::vector<float>* buf;                 // the worker's blocks: in 0-3, out 4-5
    std::vector<std::function<void()>>* queue;   // what waits until the worker is idle
    bool infoPending, idleShown;
    long overruns;
    t_canvas* canvas;
    t_sample* in[4];
    t_sample* out[2];
};

namespace {

// ---- the chip, one Pd block ---------------------------------------------------------------

constexpr float kQuiet = 1.0f / 65536.f;     // below half a 16-bit step: the ESP sees 0

void reset_audio(Fx& F) {
    F.clock = F.next = F.t0 = F.t1 = 0;
    std::fill(F.prev, F.prev + 4, 0.f);
    F.o0[0] = F.o0[1] = F.o1[0] = F.o1[1] = 0;
    F.quietIn = F.quietOut = 0;
    F.asleep = false;
}

inline int16_t pcm(float v) {
    v *= 32768.f;
    return int16_t(v > 32767.f ? 32767 : (v < -32768.f ? -32768 : std::lrint(v)));
}

// in: 2 or 4 channels (FX1 L R, FX2 L R), out: L R; n samples at the Pd rate sr.
void process(Fx& F, double sr, int pairs, const float* const* in, float* outL, float* outR, int n, int mix,
             bool bypass, bool idleOn) {
    const float wet = float(mix) / 127.f;
    if (bypass || !F.m.loaded()) {
        for (int i = 0; i < n; ++i) {
            outL[i] = in[0][i] + (pairs > 1 ? in[2][i] : 0.f);
            outR[i] = in[1][i] + (pairs > 1 ? in[3][i] : 0.f);
        }
        if (!F.m.loaded()) for (int i = 0; i < n; ++i) { outL[i] *= 1.f - wet; outR[i] *= 1.f - wet; }
        return;
    }
    // idle: the input of this block silent?
    bool silent = true;
    for (int c = 0; c < 2 * pairs && silent; ++c)
        for (int i = 0; i < n; ++i) if (std::fabs(in[c][i]) >= kQuiet) { silent = false; break; }
    if (!silent || !idleOn) { F.quietIn = 0; F.asleep = false; }
    else F.quietIn += n;
    if (F.asleep) {                           // the output stays where it was (a reverb leaves a
        for (int i = 0; i < n; ++i) {         // few steps of DC): no step when it sleeps or wakes
            outL[i] = F.o1[0] * wet;
            outR[i] = F.o1[1] * wet;
        }
        return;
    }
    const double step = sr / F.rate;          // Pd samples per ESP frame
    bool outQuiet = true;
    for (int i = 0; i < n; ++i) {
        float cur[4];
        for (int c = 0; c < 4; ++c) cur[c] = c < 2 * pairs ? in[c][i] : 0.f;
        while (F.next <= F.clock + 1.0) {
            const float f = float(F.next - F.clock);
            int16_t s[6] = {0, 0, 0, 0, 0, 0};
            for (int c = 0; c < 4; ++c) s[c] = pcm(F.prev[c] + (cur[c] - F.prev[c]) * f);
            int16_t ol, orr;
            F.m.frame(s, ol, orr);
            if (ol != F.lastL || orr != F.lastR) outQuiet = false;
            F.lastL = ol;
            F.lastR = orr;
            F.o0[0] = F.o1[0]; F.o0[1] = F.o1[1];
            F.o1[0] = ol / 32768.f; F.o1[1] = orr / 32768.f;
            F.t0 = F.t1;
            F.t1 = F.next;
            F.next += step;
        }
        std::copy(cur, cur + 4, F.prev);
        F.clock += 1.0;
        const double span = F.t1 - F.t0;
        float g = span > 0 ? float((F.clock - 1.0 - F.t0) / span) : 1.f;
        g = g < 0.f ? 0.f : (g > 1.f ? 1.f : g);
        const float el = F.o0[0] + (F.o1[0] - F.o0[0]) * g, er = F.o0[1] + (F.o1[1] - F.o0[1]) * g;
        const float dl = cur[0] + cur[2], dr = cur[1] + cur[3];
        outL[i] = el * wet + dl * (1.f - wet);
        outR[i] = er * wet + dr * (1.f - wet);
    }
    if (F.clock > 1e9) { F.clock -= 1e9; F.next -= 1e9; F.t0 -= 1e9; F.t1 -= 1e9; }
    // sleep when the input has been silent for longer than the delay memory holds and the
    // output has stood still for half a second: nothing can come out any more (an effect that
    // keeps sounding on its own never has a still output, so it never sleeps)
    F.quietOut = outQuiet ? F.quietOut + n : 0;
    if (idleOn && F.quietIn > 0) {
        const double memory = double(F.m.esp().delayWords()) / F.rate + 0.5;
        if (F.quietIn >= memory * sr && F.quietOut >= 0.5 * sr) F.asleep = true;
    }
}

// ---- the worker -----------------------------------------------------------------------

void worker_loop(Worker* w) {
#ifndef _WIN32
    sched_param sp{};
    sp.sched_priority = 50;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);   // if allowed; else a normal thread
#endif
    while (!w->quit.load(std::memory_order_acquire)) {
        if (w->state.load(std::memory_order_acquire) == 1) {
            w->job();
            w->state.store(2, std::memory_order_release);
            continue;
        }
#ifndef _WIN32
        timespec ts{0, 100000};                 // 0.1 ms: a block of 64 at 44.1 kHz is 1.45 ms
        nanosleep(&ts, nullptr);
#else
        std::this_thread::sleep_for(std::chrono::microseconds(100));
#endif
    }
}

bool worker_busy(t_epsfx* x) { return x->worker && x->worker->state.load(std::memory_order_acquire) == 1; }

// What changes the chip (load, parameters, the real-time routine): at once, or, while the
// worker runs a block, when it is done (in the next DSP tick).
void flush(t_epsfx* x) {
    if (worker_busy(x) || x->queue->empty()) return;
    std::vector<std::function<void()>> q;
    q.swap(*x->queue);
    for (auto& f : q) f();
}
void run(t_epsfx* x, std::function<void()> f) {
    if (!worker_busy(x)) {
        flush(x);
        f();
    } else {
        x->queue->push_back(std::move(f));
    }
}

void start_worker(t_epsfx* x) {
    if (x->worker) return;
    x->worker = new Worker();
    x->worker->job = [x] {
        const int n = x->n;
        std::vector<float>* b = x->buf;
        const float* in[4] = {b[0].data(), b[1].data(), b[2].data(), b[3].data()};
        process(*x->fx, x->sr, x->pairs, in, b[4].data(), b[5].data(), n, x->mix, x->bypass, x->idleOn);
    };
    x->worker->th = std::thread(worker_loop, x->worker);
}
void stop_worker(t_epsfx* x) {
    if (!x->worker) return;
    x->worker->quit.store(true, std::memory_order_release);
    if (x->worker->th.joinable()) x->worker->th.join();
    delete x->worker;
    x->worker = nullptr;
    flush(x);
}

// ---- library, effects --------------------------------------------------------------------

void out_info(t_epsfx* x);

void read_system(t_epsfx* x, const std::string& dir) {
    std::vector<uint8_t> rom = read_whole(join(dir, "eps16plus-rom.bin")), os = read_whole(join(dir, "eps16plus-os.efe"));
#ifndef _WIN32
    std::vector<uint8_t> hi, lo;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) {
            const std::string n = lower(e->d_name);
            if (rom.empty() && (ends_with(n, ".u28") || (n.find("upper") != std::string::npos && n.find("eps") != std::string::npos)))
                hi = read_whole(join(dir, e->d_name));
            else if (rom.empty() && (ends_with(n, ".u27") || (n.find("lower") != std::string::npos && n.find("eps") != std::string::npos)))
                lo = read_whole(join(dir, e->d_name));
            else if (os.empty() && ends_with(n, ".efe")) {
                std::vector<uint8_t> v = read_whole(join(dir, e->d_name));
                if (v.size() > 0x10000 && efe_type(v) == 27) os = std::move(v);
            }
        }
        closedir(d);
    }
    if (rom.empty() && hi.size() == 0x10000 && lo.size() == 0x10000) {
        rom.resize(0x20000);
        for (size_t i = 0; i < 0x10000; ++i) { rom[2 * i] = hi[i]; rom[2 * i + 1] = lo[i]; }
    }
#endif
    *x->rom = std::move(rom);
    *x->os = std::move(os);
}

bool source_block(t_epsfx* x, const Source& s, std::vector<uint8_t>& b, std::string& err);

void scan(t_epsfx* x, const std::string& dir) {
    std::vector<Source>& S = *x->sources;
    S.clear();
    read_system(x, dir);
    for (const eps::RomEffect& e : eps::findRomEffects(*x->rom)) {
        Source s;
        s.name = e.name;
        s.kind = 'R';
        s.folder = "ROM";
        s.rom = int(S.size());
        s.offset = e.offset;
        s.size = e.size;
        S.push_back(s);
    }
#ifndef _WIN32
    // effect files (EFE type 24) in the library and its folders, and in its disk images
    std::vector<std::string> images;
    std::function<void(const std::string&, int)> walk = [&](const std::string& rel, int depth) {
        DIR* d = opendir((rel.empty() ? dir : join(dir, rel)).c_str());
        if (!d) return;
        std::vector<std::string> names;
        while (dirent* e = readdir(d)) names.push_back(e->d_name);
        closedir(d);
        std::sort(names.begin(), names.end());
        for (const std::string& n : names) {
            if (n.empty() || n[0] == '.') continue;
            const std::string r = rel.empty() ? n : join(rel, n), full = join(dir, r), ln = lower(n);
            if (ends_with(ln, ".efe")) {
                FILE* f = std::fopen(full.c_str(), "rb");
                uint8_t h[0x40] = {};
                const bool ok = f && std::fread(h, 1, sizeof h, f) == sizeof h;
                if (f) std::fclose(f);
                if (ok && h[0] == 0x0d && h[0x32] == 24) {
                    Source s;
                    s.name = efe_title(n);
                    s.kind = 'F';
                    s.file = full;
                    s.folder = rel.empty() ? "LIBRARY" : rel;
                    S.push_back(s);
                }
            } else if (ends_with(ln, ".img") || ends_with(ln, ".hfe") || ends_with(ln, ".gkh") || ends_with(ln, ".ede") ||
                       ends_with(ln, ".eda") || ends_with(ln, ".hda") || ends_with(ln, ".iso")) {
                images.push_back(r);
            } else if (depth < 4) {
                if (DIR* sd = opendir(full.c_str())) {
                    closedir(sd);
                    walk(r, depth + 1);
                }
            }
        }
    };
    walk("", 0);
    for (const std::string& img : images) {
        eps::Disk disk;
        std::string err;
        if (!disk.open(join(dir, img), err)) continue;
        for (const eps::DirEntry& e : disk.files()) {
            if (e.type != 24) continue;
            Source s;
            s.name = e.name;
            s.kind = 'I';
            s.file = join(dir, img);
            s.path = e.path;
            s.folder = img;
            S.push_back(s);
        }
    }
#endif
    // each effect once (the same block: the first, ROM before files), then by bus logic
    // (eps_fxcat.h, FXCAT.TXT in the library): folder = the category, as eps~ lists them
    eps::FxCategories cats;
    cats.readUser(join(dir, "FXCAT.TXT"));
    std::vector<Source> keep;
    std::vector<uint64_t> seen;
    std::vector<int> cat;
    for (const Source& src : S) {
        std::vector<uint8_t> b;
        std::string err;
        uint64_t h = 1469598103934665603ull ^ uint64_t(keep.size() + seen.size() + 1);
        if (source_block(x, src, b, err)) {
            h = 1469598103934665603ull;
            for (uint8_t c : b) h = (h ^ c) * 1099511628211ull;
        }
        if (std::find(seen.begin(), seen.end(), h) != seen.end()) continue;
        seen.push_back(h);
        Source t = src;
        cat.push_back(cats.category(t.name));
        t.folder = eps::fxCategoryName(cat.back());
        keep.push_back(t);
    }
    std::vector<size_t> ord(keep.size());
    for (size_t i = 0; i < ord.size(); ++i) ord[i] = i;
    std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) {
        if (cat[a] != cat[b]) return cat[a] < cat[b];
        return eps::fxKey(keep[a].name) < eps::fxKey(keep[b].name);
    });
    S.clear();
    for (size_t i : ord) S.push_back(keep[i]);
    int roms = 0, files = 0;
    for (const Source& s : S) (s.kind == 'R' ? roms : files)++;
    post("epsfx~: %s: %s, %d ROM effects, %d effect files", dir.c_str(),
         x->rom->empty() || x->os->empty() ? "no ROM / OS (U27 U28 or eps16plus-rom.bin, the OS EFE)" : "ROM and OS",
         roms, files);
}

bool source_block(t_epsfx* x, const Source& s, std::vector<uint8_t>& b, std::string& err) {
    b.clear();
    if (s.kind == 'R') {
        if (s.offset + s.size > x->rom->size()) { err = "ROM"; return false; }
        b.assign(x->rom->begin() + s.offset, x->rom->begin() + s.offset + s.size);
        return true;
    }
    if (s.kind == 'F') {
        b = read_whole(s.file);
        if (b.size() < 512 + 0x100) { err = "cannot read " + s.file; return false; }
        b.erase(b.begin(), b.begin() + 512);
    } else {
        eps::Disk disk;
        if (!disk.open(s.file, err)) return false;
        const eps::DirEntry* de = nullptr;
        for (const eps::DirEntry& e : disk.files()) if (e.path == s.path && e.type == 24) de = &e;
        if (!de) { err = "not found in " + s.file; return false; }
        if (!disk.readFile(*de, b, err)) return false;
    }
    if (!trim_block(b)) { err = "too short"; return false; }
    return true;
}

// Load source k (into the chip when the worker is idle).
void load(t_epsfx* x, int k) {
    std::vector<Source>& S = *x->sources;
    if (S.empty()) { pd_error(x, "epsfx~: no effects (library?)"); return; }
    k = ((k % int(S.size())) + int(S.size())) % int(S.size());
    std::vector<uint8_t> block;
    std::string err;
    if (!source_block(x, S[size_t(k)], block, err)) { pd_error(x, "epsfx~: %s: %s", S[size_t(k)].name.c_str(), err.c_str()); return; }
    x->current = k;
    run(x, [x, block] {
        Fx& F = *x->fx;
        std::string e;
        if (!F.m.hasSystem() && !F.m.setSystem(*x->rom, *x->os, e)) {
            pd_error(x, "epsfx~: the effects need the ROM (U27 U28) and the OS of your EPS-16 PLUS: %s", e.c_str());
            return;
        }
        if (!F.m.load(block.data(), block.size(), e)) { pd_error(x, "epsfx~: %s", e.c_str()); return; }
        for (int s = 0; s < 16; ++s) if (x->mods[s] >= 0) F.m.setMod(s, x->mods[s]);
        F.rate = F.m.rate();
        reset_audio(F);
    });
    x->infoPending = true;
    clock_delay(x->infoClock, 0);
}

// ---- messages out -----------------------------------------------------------------------

void out_params(t_epsfx* x) {
    const eps::FxMachine& m = x->fx->m;
    for (size_t i = 0; i < m.params().size(); ++i) {
        const auto& p = m.params()[i];
        t_atom a[6];
        SETFLOAT(&a[0], float(i));
        SETSYMBOL(&a[1], gensym(underscores(p.name).c_str()));
        SETFLOAT(&a[2], float(p.value));
        const std::string t = p.items.empty() ? std::to_string(p.value) : p.items[size_t(std::clamp(p.value - p.lo, 0, int(p.items.size()) - 1))];
        SETSYMBOL(&a[3], gensym(underscores(t).c_str()));
        SETFLOAT(&a[4], float(p.lo));
        SETFLOAT(&a[5], float(p.hi));
        outlet_anything(x->info, gensym(p.variation ? "var" : "param"), 6, a);
    }
}

void out_info(t_epsfx* x) {
    const eps::FxMachine& m = x->fx->m;
    t_atom a[4];
    SETFLOAT(&a[0], float(x->current + 1));
    const bool has = m.loaded() && x->current >= 0 && x->current < int(x->sources->size());
    SETSYMBOL(&a[1], gensym(has ? underscores((*x->sources)[size_t(x->current)].name).c_str() : "-"));
    SETFLOAT(&a[2], m.loaded() ? float(m.rate()) : 0.f);
    SETFLOAT(&a[3], m.loaded() ? float(m.params().size()) : 0.f);
    outlet_anything(x->info, gensym("effect"), 4, a);
    if (m.loaded()) out_params(x);
}

void info_tick(t_epsfx* x) {
    if (worker_busy(x) && !x->queue->empty()) { clock_delay(x->infoClock, 5); return; }   // not loaded yet
    flush(x);
    if (x->infoPending) { x->infoPending = false; out_info(x); }
}

// the real-time routine of the effect, 77 times a second
void tick(t_epsfx* x) {
    run(x, [x] { x->fx->m.tick(); });
    const bool asleep = x->fx->asleep;
    if (asleep != x->idleShown) {
        x->idleShown = asleep;
        t_atom a;
        SETFLOAT(&a, asleep ? 1 : 0);
        outlet_anything(x->info, gensym("asleep"), 1, &a);
    }
    clock_delay(x->tickClock, 1000.0 / 77.0);
}

// ---- Pd -----------------------------------------------------------------------------

t_int* perform(t_int* w) {
    t_epsfx* x = reinterpret_cast<t_epsfx*>(w[1]);
    const int n = int(w[2]);
    float* outL = x->out[0];
    float* outR = x->out[1];
    if (!x->threaded || !x->worker || int(x->buf[0].size()) < n) {
        flush(x);
        const float* in[4] = {x->in[0], x->in[1], x->pairs > 1 ? x->in[2] : x->in[0], x->pairs > 1 ? x->in[3] : x->in[1]};
        // inlets and outlets may share their buffers: the inputs first
        float* tmp = x->buf[6].data();
        float* tmp2 = x->buf[7].data();
        if (int(x->buf[6].size()) >= n) {
            process(*x->fx, x->sr, x->pairs, in, tmp, tmp2, n, x->mix, x->bypass, x->idleOn);
            std::copy(tmp, tmp + n, outL);
            std::copy(tmp2, tmp2 + n, outR);
        }
        return w + 3;
    }
    Worker& W = *x->worker;
    std::vector<float>* b = x->buf;
    // the block before: wait for it (at most about a block), take it
    if (W.state.load(std::memory_order_acquire) == 1) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(long(1e6 * n / x->sr));
        while (W.state.load(std::memory_order_acquire) == 1 && std::chrono::steady_clock::now() < until) {}
    }
    const int st = W.state.load(std::memory_order_acquire);
    if (st == 1) {                                     // still running: silence, this block is lost
        ++x->overruns;
        std::fill(outL, outL + n, 0.f);
        std::fill(outR, outR + n, 0.f);
        return w + 3;
    }
    // this block's input first (the outlets may share the inlets' buffers); the worker is idle
    for (int c = 0; c < 2 * x->pairs; ++c) std::copy(x->in[c], x->in[c] + n, b[c].data());
    if (st == 2) {
        std::copy(b[4].begin(), b[4].begin() + n, outL);
        std::copy(b[5].begin(), b[5].begin() + n, outR);
    } else {
        std::fill(outL, outL + n, 0.f);
        std::fill(outR, outR + n, 0.f);
    }
    W.state.store(0, std::memory_order_release);
    flush(x);                                          // what waited for the chip
    W.state.store(1, std::memory_order_release);
    return w + 3;
}

void dsp(t_epsfx* x, t_signal** sp) {
    x->sr = sp[0]->s_sr;
    x->n = sp[0]->s_n;
    const int ins = 2 * x->pairs;
    // a running block of the worker is finished first (the buffers change)
    if (x->worker) while (worker_busy(x)) {}
    if (x->worker) x->worker->state.store(0);
    for (int c = 0; c < 8; ++c) x->buf[c].assign(size_t(x->n), 0.f);
    for (int c = 0; c < ins; ++c) x->in[c] = sp[c]->s_vec;
    x->out[0] = sp[ins]->s_vec;
    x->out[1] = sp[ins + 1]->s_vec;
    dsp_add(perform, 2, x, static_cast<t_int>(x->n));
}

std::string resolve(t_epsfx* x, const std::string& p) {
    if (p.empty()) return p;
    if (p[0] == '/') return p;
    if (p[0] == '~') {
        const char* h = std::getenv("HOME");
        return std::string(h ? h : "") + p.substr(1);
    }
    return join(canvas_getdir(x->canvas)->s_name, p);
}

int find_source(t_epsfx* x, const std::string& name) {
    const std::string n = lower(name);
    for (size_t i = 0; i < x->sources->size(); ++i)
        if (lower(underscores((*x->sources)[i].name)) == n || lower((*x->sources)[i].name) == n) return int(i);
    return -1;
}

void message(t_epsfx* x, t_symbol* s, int argc, t_atom* argv) {
    const std::string w = s->s_name;
    const float f = argc > 0 && argv[0].a_type == A_FLOAT ? atom_getfloat(argv) : 0.f;
    const int v = int(f);
    Fx& F = *x->fx;
    if (w == "library") {
        if (argc < 1 || argv[0].a_type != A_SYMBOL) return;
        *x->lib = resolve(x, atom_getsymbol(argv)->s_name);
        scan(x, *x->lib);
        run(x, [x] {
            std::string e;
            x->fx->m.unload();
            if (!x->rom->empty() && !x->os->empty() && !x->fx->m.setSystem(*x->rom, *x->os, e))
                pd_error(x, "epsfx~: %s", e.c_str());
        });
        x->current = -1;
        x->infoPending = true;
        clock_delay(x->infoClock, 0);
    } else if (w == "list") {                        // source k name folder
        for (size_t i = 0; i < x->sources->size(); ++i) {
            const Source& S = (*x->sources)[i];
            t_atom a[3];
            SETFLOAT(&a[0], float(i + 1));
            SETSYMBOL(&a[1], gensym(underscores(S.name).c_str()));
            SETSYMBOL(&a[2], gensym(underscores(S.folder).c_str()));
            outlet_anything(x->info, gensym("source"), 3, a);
        }
    } else if (w == "load") {                        // load k (1..) or load <name>
        if (argc > 0 && argv[0].a_type == A_SYMBOL) {
            const int k = find_source(x, atom_getsymbol(argv)->s_name);
            if (k < 0) { pd_error(x, "epsfx~: no effect %s", atom_getsymbol(argv)->s_name); return; }
            load(x, k);
        } else {
            load(x, v - 1);
        }
    } else if (w == "rom") {                         // rom k: ROM effect k (1..)
        int k = -1;
        for (size_t i = 0; i < x->sources->size(); ++i)
            if ((*x->sources)[i].rom == v - 1) k = int(i);
        if (k < 0) { pd_error(x, "epsfx~: no ROM effect %d", v); return; }
        load(x, k);
    } else if (w == "step") {
        load(x, x->current + (argc > 0 ? v : 1));
    } else if (w == "unload") {
        run(x, [x] { x->fx->m.unload(); });
        x->current = -1;
        x->infoPending = true;
        clock_delay(x->infoClock, 0);
    } else if (w == "param" || w == "param127") {    // param k value / param127 k 0-127
        if (argc < 2) return;
        const int k = int(atom_getfloat(argv)), val = int(atom_getfloat(argv + 1));
        const bool scaled = w == "param127";
        run(x, [x, k, val, scaled] {
            eps::FxMachine& m = x->fx->m;
            if (k < 0 || k >= int(m.params().size())) return;
            const auto& p = m.params()[size_t(k)];
            const int value = scaled ? p.lo + int(std::lround(double(std::clamp(val, 0, 127)) * (p.hi - p.lo) / 127.0)) : val;
            m.setParam(k, value);
        });
        x->infoPending = true;
        clock_delay(x->infoClock, 0);
    } else if (w == "var") {                         // var n (0..) / var +1 -1 with "step"
        run(x, [x, v, argc, argv0 = argc > 1 ? int(atom_getfloat(argv + 1)) : 0] {
            eps::FxMachine& m = x->fx->m;
            for (size_t i = 0; i < m.params().size(); ++i) {
                const auto& p = m.params()[i];
                if (!p.variation) continue;
                int nv = v;
                if (argc > 1) nv = p.value + argv0;   // var step d
                const int cnt = p.hi - p.lo + 1;
                nv = p.lo + (((nv - p.lo) % cnt) + cnt) % cnt;
                m.setParam(int(i), nv);
            }
        });
        x->infoPending = true;
        clock_delay(x->infoClock, 0);
    } else if (w == "params") {
        x->infoPending = true;
        clock_delay(x->infoClock, 0);
    } else if (w == "mix") {
        x->mix = std::clamp(v, 0, 127);
    } else if (w == "bypass") {
        x->bypass = v != 0;
    } else if (w == "idle") {
        x->idleOn = v != 0;
    } else if (w == "thread") {
        const bool on = v != 0;
        if (on && !x->threaded) { x->threaded = true; start_worker(x); }
        else if (!on && x->threaded) { x->threaded = false; stop_worker(x); }
    } else if (w == "status") {
        t_atom a[5];
        SETFLOAT(&a[0], x->threaded ? 1 : 0);
        SETFLOAT(&a[1], x->idleOn ? 1 : 0);
        SETFLOAT(&a[2], F.asleep ? 1 : 0);
        SETFLOAT(&a[3], float(x->overruns));
        SETFLOAT(&a[4], float(std::thread::hardware_concurrency()));
        outlet_anything(x->info, gensym("status"), 5, a);
    } else if (w == "wheel" || w == "pedal" || w == "xctrl" || w == "pressure" || w == "sustain" || w == "bend" ||
               w == "volume") {
        // the effect's mod sources (0-127; bend 0-127, 64 the centre; sustain 0/1)
        const int slot = w == "bend" ? 4 : w == "wheel" ? 5 : w == "xctrl" ? 7 : w == "pedal" ? 8 : w == "volume" ? 9
                         : w == "sustain" ? 10 : 11;
        const int val = w == "sustain" ? (v ? 127 : 0) : std::clamp(v, 0, 127);
        x->mods[slot] = val;
        run(x, [x, slot, val] { x->fx->m.setMod(slot, val); });
    } else if (w == "write") {                       // write <file>: the effect as it is (EFE type 24)
        if (argc < 1 || argv[0].a_type != A_SYMBOL) return;
        const std::string path = resolve(x, atom_getsymbol(argv)->s_name);
        if (!F.m.loaded()) { pd_error(x, "epsfx~: no effect to write"); return; }
        const std::vector<uint8_t> blk = F.m.block();   // the 68000 side: the worker does not touch it
        std::string err;
        if (!eps::writeEfe(path, F.m.name(), 24, blk, err)) pd_error(x, "epsfx~: %s", err.c_str());
        else post("epsfx~: wrote %s", path.c_str());
    } else {
        pd_error(x, "epsfx~: unknown message %s", w.c_str());
    }
}

void* epsfx_new(t_symbol*, int argc, t_atom* argv) {
    t_epsfx* x = reinterpret_cast<t_epsfx*>(pd_new(epsfx_class));
    x->pairs = 1;
    std::string lib;
    for (int i = 0; i < argc; ++i) {
        if (argv[i].a_type == A_FLOAT) x->pairs = std::clamp(int(atom_getfloat(argv + i)), 1, 2);
        else if (argv[i].a_type == A_SYMBOL) lib = atom_getsymbol(argv + i)->s_name;
    }
    x->canvas = canvas_getcurrent();
    x->sr = 44100.f;
    x->n = 64;
    x->fx = new Fx();
    x->lib = new std::string();
    x->rom = new std::vector<uint8_t>();
    x->os = new std::vector<uint8_t>();
    x->sources = new std::vector<Source>();
    x->current = -1;
    x->mix = 127;
    x->bypass = false;
    x->idleOn = true;
    x->threaded = false;
    for (int& m : x->mods) m = -1;
    x->worker = nullptr;
    x->buf = new std::vector<float>[8];
    x->queue = new std::vector<std::function<void()>>();
    x->infoPending = false;
    x->idleShown = false;
    x->overruns = 0;
    for (int c = 1; c < 2 * x->pairs; ++c) inlet_new(&x->obj, &x->obj.ob_pd, &s_signal, &s_signal);
    outlet_new(&x->obj, &s_signal);
    outlet_new(&x->obj, &s_signal);
    x->info = outlet_new(&x->obj, nullptr);
    x->tickClock = clock_new(x, reinterpret_cast<t_method>(tick));
    x->infoClock = clock_new(x, reinterpret_cast<t_method>(info_tick));
    clock_delay(x->tickClock, 13);
    // on a machine with more than one core the chip gets one of its own
    if (std::thread::hardware_concurrency() > 1) { x->threaded = true; start_worker(x); }
    if (!lib.empty()) {
        *x->lib = resolve(x, lib);
        scan(x, *x->lib);
        std::string e;
        if (!x->rom->empty() && !x->os->empty() && !x->fx->m.setSystem(*x->rom, *x->os, e)) pd_error(x, "epsfx~: %s", e.c_str());
    }
    return x;
}

void epsfx_free(t_epsfx* x) {
    stop_worker(x);
    clock_free(x->tickClock);
    clock_free(x->infoClock);
    delete x->fx;
    delete x->lib;
    delete x->rom;
    delete x->os;
    delete x->sources;
    delete[] x->buf;
    delete x->queue;
}

}  // namespace

extern "C" {
__attribute__((visibility("default"))) void epsfx_tilde_setup(void) {
    epsfx_class = class_new(gensym("epsfx~"), reinterpret_cast<t_newmethod>(epsfx_new),
                            reinterpret_cast<t_method>(epsfx_free), sizeof(t_epsfx), CLASS_DEFAULT, A_GIMME, 0);
    CLASS_MAINSIGNALIN(epsfx_class, t_epsfx, f);
    class_addmethod(epsfx_class, reinterpret_cast<t_method>(dsp), gensym("dsp"), A_CANT, 0);
    class_addanything(epsfx_class, reinterpret_cast<t_method>(message));
}
}
