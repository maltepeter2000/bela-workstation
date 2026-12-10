// SPDX-License-Identifier: GPL-3.0-or-later
// rlfx.h: the Pd side shared by dep5~ and re3~, two effects whose firmware runs on Gearmulator's emulation of their
// hardware (third_party/gearmulator). One template, one Traits struct per effect (dep5~.cpp, re3~.cpp).
//
// What it does, in the manner of sverb~ (the controls, the protocol) and epsfx~ (the ROM from a folder, the worker):
//   - controls 0-127 by name (vrs23~ / skandrums protocol), val <control> <raw> in the unit's own steps
//   - the ROM is read from the library folder (default: the folder of the patch); the unit boots on a thread of
//     its own, the object passes the dry signal until it is ready
//   - thread 1 (default with more than one core): the emulation runs on a thread of its own, kLead blocks later
//     (a ring of kRing blocks): the audio thread only copies blocks. A block the worker has not finished when
//     it is due comes out silent and the delay grows by a block (up to the ring), so a slow block does not
//     cost the next ones (status: overruns). The worker is a normal thread: MIDI and the rest of the system
//     keep their time beside it (the Bela Gem: about 80 % of a core for one unit)
//   - idle 1 (default): with a silent input and an output that has stood still for a second the emulation sleeps,
//     the output holds its last value; the first input sample or a change of a control wakes it
#pragma once

#include "m_pd.h"
#include "g_canvas.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <pthread.h>
#include <time.h>
#endif

namespace rlfx {

// A control: index = the unit's parameter, raw range lo..hi (0-127 spread over it), defaults for send and insert.
struct Control {
    const char* name;
    const char* title;   // for the display
    int lo, hi;
    int sendDefault, insertDefault;
};

constexpr int kRing = 16;   // blocks the ring holds (64 at 44.1 kHz: 23 ms)
constexpr int kLead = 6;    // blocks the output starts behind the input (64: 8.7 ms)

struct Worker {
    std::thread th;
    std::atomic<bool> quit{false};
    int n = 64;
    std::vector<float> in[kRing][2], out[kRing][2];
    std::atomic<uint64_t> produced{0}, done{0};   // blocks given by the audio thread, blocks done
    std::atomic<uint64_t> workNs{0}, workMaxNs{0}, workBlocks{0};   // the time the blocks took (the console)
    std::mutex m;
    std::vector<std::function<void()>> cmds;   // what touches the unit: between two blocks
    std::atomic<bool> hasCmds{false};          // the worker locks m only then (no contention with Pd)
    std::function<void(const float*, const float*, float*, float*, int)> proc;
};

// A normal Linux thread. A thread made from Pd inherits its realtime policy (on the Bela SCHED_FIFO), and a
// realtime thread that computes without a pause is killed by the system's RLIMIT_RTTIME ("CPU time limit
// exceeded"): the emulation and the boot run as normal threads.
inline void normal_thread(const char* name = nullptr) {
#ifndef _WIN32
#ifdef __linux__
    if (name) pthread_setname_np(pthread_self(), name);   // ps -T, top -H show it
#endif
    sched_param sp{};
    sp.sched_priority = 0;
    pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
#endif
}

inline void worker_loop(Worker* w) {
    normal_thread("rlfx-worker");
    auto lastWork = std::chrono::steady_clock::now();
    while (!w->quit.load(std::memory_order_acquire)) {
        if (w->hasCmds.load(std::memory_order_acquire)) {
            std::vector<std::function<void()>> c;
            {
                std::lock_guard<std::mutex> l(w->m);
                c.swap(w->cmds);
                w->hasCmds.store(false, std::memory_order_release);
            }
            for (auto& f : c) f();
        }
        const uint64_t d = w->done.load(std::memory_order_relaxed);
        if (d < w->produced.load(std::memory_order_acquire)) {
            const int k = int(d % kRing);
            const auto t0 = std::chrono::steady_clock::now();
            w->proc(w->in[k][0].data(), w->in[k][1].data(), w->out[k][0].data(), w->out[k][1].data(), w->n);
            w->done.store(d + 1, std::memory_order_release);
            lastWork = std::chrono::steady_clock::now();
            const uint64_t ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(lastWork - t0).count());
            w->workNs.fetch_add(ns, std::memory_order_relaxed);
            w->workBlocks.fetch_add(1, std::memory_order_relaxed);
            if (ns > w->workMaxNs.load(std::memory_order_relaxed)) w->workMaxNs.store(ns, std::memory_order_relaxed);
            continue;
        }
        // waiting for the next block: while blocks come (the DSP runs), yield instead of sleeping. A sleep of
        // 100 us lasted several blocks on the Bela Gem (its timer), the worker fell behind with most blocks
        // (dep5test: 80 % of the blocks late, the core mostly idle)
        if (std::chrono::steady_clock::now() - lastWork < std::chrono::milliseconds(20)) {
            std::this_thread::yield();
            continue;
        }
#ifndef _WIN32
        timespec ts{0, 100000};
        nanosleep(&ts, nullptr);
#else
        std::this_thread::sleep_for(std::chrono::microseconds(100));
#endif
    }
}

inline bool verbose_load = false;   // load 1: the console line every 5 s, also without late blocks

inline std::string join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    return a.back() == '/' ? a + b : a + "/" + b;
}

template <class T>
struct Obj;

template <class T>
struct Proxy {
    t_pd pd;
    Obj<T>* owner;
};

template <class T>
struct Obj {
    using Unit = typename T::Unit;
    t_object obj;
    t_float f;
    t_outlet* info;
    t_canvas* canvas;
    Proxy<T> proxy;
    t_clock* poll;

    struct State {
        std::unique_ptr<Unit> unit;
        // boot
        std::thread boot;
        std::atomic<int> booting{0};          // 0 none, 1 running, 2 ready, 3 failed
        std::unique_ptr<Unit> booted;
        std::string bootErr, library;
        bool rebootPending = false;
        // controls as the patch has them (raw), and the mode of the defaults
        int raw[T::kControls] = {};
        bool insert = false;
        int memory = -1;                      // the last factory memory recalled (-1 none)
        // audio
        double sr = 44100;
        int n = 64;
        bool bypass = false, idleOn = true, threaded = false;
        int monoMode = -1;                    // -1 auto, 0 off, 1 on
        bool mono = false;
        Worker* worker = nullptr;
        std::vector<float> buf[6];            // 4 5: scratch (no worker)
        uint64_t consumed = 0;                // blocks of the ring the audio thread took
        std::mutex mx;                        // changed, showAll (the worker writes them)
        long overruns = 0;
        long overrunsShown = 0;               // the console: late blocks of the last seconds
        int polls = 0;
        // idle
        double quietIn = 0, stillOut = 0;
        bool asleep = false, asleepShown = false;
        float held[2] = {0, 0};
        // what the firmware changed (control, raw value), taken by the poll clock into raw[]
        std::vector<std::pair<int, int>> changed;
        bool showAll = false;                 // a recall: every control to the outlet (poll clock)
    };
    State* s;
};

// ---- helpers ------------------------------------------------------------------------------

template <class T> int to_raw(int c, double cc) {
    const Control& k = T::controls[c];
    cc = cc < 0 ? 0 : (cc > 127 ? 127 : cc);
    return k.lo + int(std::lround(cc * (k.hi - k.lo) / 127.0));
}
template <class T> double to_cc(int c, int raw) {
    const Control& k = T::controls[c];
    return k.hi > k.lo ? double(raw - k.lo) * 127.0 / double(k.hi - k.lo) : 0;
}
template <class T> int find_control(const char* name) {
    for (int i = 0; i < T::kControls; ++i)
        if (!std::strcmp(name, T::controls[i].name)) return i;
    return -1;
}

// Whatever touches the unit: at once without a worker, else on the worker between two blocks.
template <class T> void run(Obj<T>* x, std::function<void()> f) {
    x->s->asleep = false;                       // a change wakes the emulation
    if (x->s->worker) {
        std::lock_guard<std::mutex> l(x->s->worker->m);   // the worker holds it only to take the list
        x->s->worker->cmds.push_back(std::move(f));
        x->s->worker->hasCmds.store(true, std::memory_order_release);
    } else {
        f();
    }
}

template <class T> void display(Obj<T>* x, int c) {
    t_atom a[2];
    SETSYMBOL(a, gensym(T::controls[c].title));
    SETSYMBOL(a + 1, gensym(T::text(c, x->s->raw[c]).c_str()));
    outlet_anything(x->info, gensym("display"), 2, a);
}
template <class T> void report(Obj<T>* x, int c) {
    t_atom a[4];
    SETSYMBOL(a, gensym(T::controls[c].name));
    SETFLOAT(a + 1, t_float(to_cc<T>(c, x->s->raw[c])));
    SETFLOAT(a + 2, t_float(x->s->raw[c]));
    SETSYMBOL(a + 3, gensym(T::text(c, x->s->raw[c]).c_str()));
    outlet_anything(x->info, gensym("value"), 4, a);
}

// set a control in raw units: the mirror at once, the unit when it can take it
template <class T> void set_raw(Obj<T>* x, int c, int raw, bool show) {
    if (c < 0 || c >= T::kControls) return;
    const Control& k = T::controls[c];
    raw = std::clamp(raw, k.lo, k.hi);
    x->s->raw[c] = raw;
    if (c < T::kAnalogFirst) x->s->memory = -1;   // edited: the boot keeps these values, no factory memory
    if (x->s->unit) run(x, [x, c, raw] { if (x->s->unit) x->s->unit->set(c, raw); });
    if (show) display(x, c);
}

template <class T> void set_defaults(Obj<T>* x) {
    for (int c = 0; c < T::kControls; ++c)
        set_raw(x, c, x->s->insert ? T::controls[c].insertDefault : T::controls[c].sendDefault, false);
}

template <class T> void out_memory(Obj<T>* x) {
    t_atom a[2];
    SETFLOAT(a, t_float(x->s->memory + 1));
    SETSYMBOL(a + 1, gensym(x->s->memory >= 0 ? T::memoryName(x->s->memory).c_str() : "-"));
    outlet_anything(x->info, gensym("memory"), 2, a);
}

// A factory memory: the unit's own recall gives the values; the mirror takes them when the unit is there. Before,
// the recall waits for the boot (the controls it does not set stay).
template <class T> void recall(Obj<T>* x, int k) {
    auto& S = *x->s;
    k = ((k % T::kMemories) + T::kMemories) % T::kMemories;
    S.memory = k;
    if (S.unit) {
        run(x, [x, k] {
            auto& St = *x->s;
            if (!St.unit || !St.unit->recall(k)) return;
            std::lock_guard<std::mutex> l(St.mx);   // the values to the Pd thread (poll)
            for (int c = 0; c < T::kControls; ++c) St.changed.emplace_back(c, St.unit->get(c));
            St.showAll = true;
        });
        clock_delay(x->poll, 0);
    }
    out_memory(x);
}

// ---- boot -----------------------------------------------------------------------------------

template <class T> void start_boot(Obj<T>* x) {
    auto& S = *x->s;
    if (S.booting.load() == 1) { S.rebootPending = true; return; }
    if (S.boot.joinable()) S.boot.join();
    S.booted.reset();
    S.bootErr.clear();
    S.booting.store(1);
    const std::string lib = S.library;
    const float sr = float(S.sr);
    S.boot = std::thread([x, lib, sr] {
        normal_thread("rlfx-boot");
        std::string err;
        auto u = T::Unit::boot(lib, sr, err);
        x->s->bootErr = err;
        x->s->booted = std::move(u);
        x->s->booting.store(x->s->booted ? 2 : 3, std::memory_order_release);
    });
    post("%s: booting the firmware from %s ...", T::kName, lib.c_str());
    clock_delay(x->poll, 20);
}

template <class T> void install(Obj<T>* x) {
    auto& S = *x->s;
    if (S.boot.joinable()) S.boot.join();
    const int st = S.booting.exchange(0);
    if (st == 3) {
        pd_error(x, "%s: %s (the ROM of your unit goes into %s)", T::kName, S.bootErr.c_str(), S.library.c_str());
        t_atom a;
        SETFLOAT(&a, 0);
        outlet_anything(x->info, gensym("ready"), 1, &a);
    } else if (st == 2) {
        std::unique_ptr<typename T::Unit> u = std::move(S.booted);
        run(x, [x, up = u.release()] {
            auto& St = *x->s;
            St.unit.reset(up);
            St.unit->setRate(float(St.sr));
            if (St.memory >= 0) St.unit->recall(St.memory);
            for (int c = 0; c < T::kControls; ++c)
                if (St.memory < 0 || c >= T::kAnalogFirst) St.unit->set(c, St.raw[c]);
            if (St.memory >= 0) {
                std::lock_guard<std::mutex> l(St.mx);
                for (int c = 0; c < T::kControls; ++c) St.changed.emplace_back(c, St.unit->get(c));
                St.showAll = true;
            }
            St.quietIn = St.stillOut = 0;
            St.asleep = false;
        });
        post("%s: ready", T::kName);
        t_atom a;
        SETFLOAT(&a, 1);
        outlet_anything(x->info, gensym("ready"), 1, &a);
    }
    if (S.rebootPending) {
        S.rebootPending = false;
        start_boot(x);
    }
}

// ---- audio ----------------------------------------------------------------------------------

constexpr float kQuiet = 1.0f / 65536.f;

// One block (worker or audio thread). The unit runs at the Pd rate: it resamples itself, the direct signal
// is never resampled.
template <class T> void process(Obj<T>* x, const float* inL, const float* inR, float* outL, float* outR, int n) {
    auto& S = *x->s;
    if (S.bypass) {
        std::copy(inL, inL + n, outL);
        std::copy(inR, inR + n, outR);
        return;
    }
    if (!S.unit) {   // booting or no ROM: the direct share of the balance
        const float g = 1.f - float(S.raw[T::kBalance]) / 100.f;
        for (int i = 0; i < n; ++i) { outL[i] = inL[i] * g; outR[i] = inR[i] * g; }
        return;
    }
    bool silent = true;
    for (int i = 0; i < n && silent; ++i)
        if (std::fabs(inL[i]) >= kQuiet || std::fabs(inR[i]) >= kQuiet) silent = false;
    if (!silent || !S.idleOn) { S.quietIn = 0; S.asleep = false; }
    else S.quietIn += n;
    if (S.asleep) {
        std::fill(outL, outL + n, S.held[0]);
        std::fill(outR, outR + n, S.held[1]);
        return;
    }
    S.unit->process(inL, inR, outL, outR, n);
    // a still output: within a 16-bit step of where the block started (the analog stage settles on a DC value)
    bool still = true;
    for (int i = 0; i < n && still; ++i)
        if (std::fabs(outL[i] - S.held[0]) > kQuiet || std::fabs(outR[i] - S.held[1]) > kQuiet) still = false;
    S.held[0] = outL[n - 1];
    S.held[1] = outR[n - 1];
    S.stillOut = still ? S.stillOut + n : 0;
    if (S.idleOn && S.quietIn >= S.sr && S.stillOut >= S.sr) S.asleep = true;
    const auto ch = S.unit->takeChanged();
    if (!ch.empty()) {
        std::lock_guard<std::mutex> l(S.mx);
        for (int p : ch)
            if (p >= 0 && p < T::kControls) S.changed.emplace_back(p, S.unit->get(p));
    }
}

template <class T> void start_worker(Obj<T>* x) {
    auto& S = *x->s;
    if (S.worker) return;
    Worker* W = new Worker();
    W->n = S.n;
    for (auto& r : W->in) for (auto& v : r) v.assign(size_t(S.n), 0.f);
    for (auto& r : W->out) for (auto& v : r) v.assign(size_t(S.n), 0.f);
    W->proc = [x](const float* l, const float* r, float* ol, float* orr, int n) { process(x, l, r, ol, orr, n); };
    S.consumed = 0;
    S.worker = W;
    W->th = std::thread(worker_loop, W);
}
template <class T> void stop_worker(Obj<T>* x) {
    auto& S = *x->s;
    if (!S.worker) return;
    Worker* W = S.worker;
    W->quit.store(true, std::memory_order_release);
    if (W->th.joinable()) W->th.join();
    S.worker = nullptr;
    for (auto& f : W->cmds) f();                // what was still to do: now, on this thread
    delete W;
}

template <class T> t_int* perform(t_int* w) {
    Obj<T>* x = reinterpret_cast<Obj<T>*>(w[1]);
    auto& S = *x->s;
    const int n = int(w[2]);
    const float* inL = reinterpret_cast<float*>(w[3]);
    const float* inR = S.mono ? inL : reinterpret_cast<float*>(w[4]);
    float* outL = reinterpret_cast<float*>(w[5]);
    float* outR = reinterpret_cast<float*>(w[6]);
    Worker* W = S.worker;
    if (!W || W->n != n) {
        // inlets and outlets may share their buffers: through the scratch
        if (!W && int(S.buf[4].size()) >= n) {
            process(x, inL, inR, S.buf[4].data(), S.buf[5].data(), n);
            std::copy(S.buf[4].begin(), S.buf[4].begin() + n, outL);
            std::copy(S.buf[5].begin(), S.buf[5].begin() + n, outR);
        } else {
            std::fill(outL, outL + n, 0.f);
            std::fill(outR, outR + n, 0.f);
        }
        return w + 7;
    }
    const uint64_t p = W->produced.load(std::memory_order_relaxed);
    const uint64_t d = W->done.load(std::memory_order_acquire);
    // the input first (the outlets may share the inlets' buffers)
    const bool room = p - S.consumed < uint64_t(kRing);
    if (room) {
        const int k = int(p % kRing);
        std::copy(inL, inL + n, W->in[k][0].data());
        std::copy(inR, inR + n, W->in[k][1].data());
    }
    // the worker far ahead (it caught up after late blocks): back to kLead behind, the blocks between dropped
    if (d > S.consumed + uint64_t(kLead) + 1) S.consumed = d - uint64_t(kLead);
    // the output: the oldest block, kLead behind (until then the ring fills)
    if (p >= uint64_t(kLead) && S.consumed < d) {
        const int k = int(S.consumed % kRing);
        std::copy(W->out[k][0].begin(), W->out[k][0].begin() + n, outL);
        std::copy(W->out[k][1].begin(), W->out[k][1].begin() + n, outR);
        ++S.consumed;
    } else {
        if (p >= uint64_t(kLead)) ++S.overruns;   // late: silent, the delay grows by a block
        std::fill(outL, outL + n, 0.f);
        std::fill(outR, outR + n, 0.f);
    }
    if (room) W->produced.store(p + 1, std::memory_order_release);
    else ++S.overruns;                            // the ring is full: this input is lost
    return w + 7;
}

template <class T> bool right_connected(Obj<T>* x) {
    if (!x->canvas) return true;
    t_linetraverser t;
    linetraverser_start(&t, x->canvas);
    while (linetraverser_next(&t))
        if (t.tr_ob2 == &x->obj && t.tr_inno == 1) return true;
    return false;
}

template <class T> void dsp(Obj<T>* x, t_signal** sp) {
    auto& S = *x->s;
    const bool restart = S.worker != nullptr;
    stop_worker(x);                              // the ring for this block size
    S.sr = sp[0]->s_sr;
    S.n = sp[0]->s_n;
    for (auto& b : S.buf) b.assign(size_t(S.n), 0.f);
    S.mono = S.monoMode < 0 ? !right_connected(x) : S.monoMode == 1;
    if (S.unit) S.unit->setRate(float(S.sr));
    if (restart) start_worker(x);
    dsp_add(perform<T>, 6, x, t_int(S.n), sp[0]->s_vec, sp[1]->s_vec, sp[2]->s_vec, sp[3]->s_vec);
}

// ---- messages -------------------------------------------------------------------------------

template <class T> std::string resolve(Obj<T>* x, const std::string& p) {
    if (p.empty()) return canvas_getdir(x->canvas)->s_name;
    if (p[0] == '/') return p;
    if (p[0] == '~') {
        const char* h = std::getenv("HOME");
        return std::string(h ? h : "") + p.substr(1);
    }
    return join(canvas_getdir(x->canvas)->s_name, p);
}

template <class T> void print(Obj<T>* x) {
    auto& S = *x->s;
    post("%s: %s, %s, %s input, library %s", T::kName, S.unit ? "ready" : (S.booting.load() ? "booting" : "no ROM"),
         S.insert ? "insert" : "send", S.mono ? "mono" : "stereo", S.library.c_str());
    for (int c = 0; c < T::kControls; ++c)
        post("  %2d %-9s %5.1f  %4d  %s", c, T::controls[c].name, to_cc<T>(c, S.raw[c]), S.raw[c], T::text(c, S.raw[c]).c_str());
}

template <class T> void message(Obj<T>* x, t_symbol* s, int argc, t_atom* argv) {
    auto& S = *x->s;
    const char* m = s->s_name;
    const int c = find_control<T>(m);
    if (c >= 0) {
        if (argc > 0) set_raw(x, c, to_raw<T>(c, atom_getfloat(argv)), true);
        else report(x, c);
        return;
    }
    const std::string w = m;
    const int v = argc > 0 ? int(atom_getfloat(argv)) : 0;
    if (w == "val" && argc >= 2) {
        const int k = find_control<T>(atom_getsymbol(argv)->s_name);
        if (k < 0) { pd_error(x, "%s: val: no control %s", T::kName, atom_getsymbol(argv)->s_name); return; }
        set_raw(x, k, int(std::lround(atom_getfloat(argv + 1))), true);
    } else if (w == "ctl" && argc >= 2) {
        const int k = int(atom_getfloat(argv));
        if (k >= 0 && k < T::kControls) set_raw(x, k, to_raw<T>(k, atom_getfloat(argv + 1)), true);
    } else if (w == "params") {
        for (int k = 0; k < argc && k < T::kControls; ++k) set_raw(x, k, to_raw<T>(k, atom_getfloat(argv + k)), false);
    } else if (w == "get" && argc >= 1) {
        const int k = find_control<T>(atom_getsymbol(argv)->s_name);
        if (k >= 0) report(x, k);
    } else if (w == "dump") {   // raw values: lossless
        if (argc == 0) {
            t_atom a[T::kControls + 1];
            SETSYMBOL(a, gensym(T::kShort));
            for (int k = 0; k < T::kControls; ++k) SETFLOAT(a + 1 + k, t_float(S.raw[k]));
            outlet_anything(x->info, gensym("dump"), T::kControls + 1, a);
        } else if (argv[0].a_type == A_SYMBOL && atom_getsymbol(argv) == gensym(T::kShort)) {
            for (int k = 0; k + 1 < argc && k < T::kControls; ++k) set_raw(x, k, int(atom_getfloat(argv + 1 + k)), false);
        }
    } else if (w == "defaults" || w == "reset") {
        set_defaults(x);
    } else if (w == "send" || w == "insert") {
        S.insert = w == "insert";
        set_raw(x, T::kBalance, S.insert ? T::controls[T::kBalance].insertDefault : T::controls[T::kBalance].sendDefault, true);
    } else if (w == "memory" && argc >= 1) {
        recall(x, v - 1);
    } else if (w == "step") {
        recall(x, S.memory + (argc > 0 ? v : 1));
    } else if (w == "list") {
        for (int k = 0; k < T::kMemories; ++k) {
            t_atom a[2];
            SETFLOAT(a, t_float(k + 1));
            SETSYMBOL(a + 1, gensym(T::memoryName(k).c_str()));
            outlet_anything(x->info, gensym("entry"), 2, a);
        }
    } else if (w == "library") {
        S.library = resolve(x, argc > 0 && argv[0].a_type == A_SYMBOL ? atom_getsymbol(argv)->s_name : "");
        run(x, [x] { x->s->unit.reset(); });
        start_boot(x);
    } else if (w == "clear") {
        run(x, [x] { if (x->s->unit) x->s->unit->clear(); });
    } else if (w == "mono" && argc >= 1) {
        S.monoMode = argv[0].a_type == A_SYMBOL ? -1 : (v != 0 ? 1 : 0);
        canvas_update_dsp();
    } else if (w == "bypass") {
        S.bypass = v != 0;
    } else if (w == "idle") {
        S.idleOn = v != 0;
    } else if (w == "thread") {
        const bool on = v != 0;
        if (on && !S.threaded) { S.threaded = true; start_worker(x); }
        else if (!on && S.threaded) { S.threaded = false; stop_worker(x); }
    } else if (w == "load") {                  // load 1: the worker's time per block every 5 s to the console
        verbose_load = v != 0;
    } else if (w == "status") {
        t_atom a[6];
        SETFLOAT(a, S.unit ? 1 : 0);
        SETFLOAT(a + 1, S.threaded ? 1 : 0);
        SETFLOAT(a + 2, S.idleOn ? 1 : 0);
        SETFLOAT(a + 3, S.asleep ? 1 : 0);
        SETFLOAT(a + 4, t_float(S.overruns));
        SETFLOAT(a + 5, t_float(std::thread::hardware_concurrency()));
        outlet_anything(x->info, gensym("status"), 6, a);
    } else if (w == "print") {
        print(x);
    } else {
        pd_error(x, "%s: unknown message %s", T::kName, m);
    }
}

// the poll clock: the boot, what the firmware changed, asleep
template <class T> void poll(Obj<T>* x) {
    auto& S = *x->s;
    const int st = S.booting.load(std::memory_order_acquire);
    if (st >= 2) install(x);
    std::vector<std::pair<int, int>> c;
    bool all = false;
    {
        std::lock_guard<std::mutex> l(S.mx);
        c.swap(S.changed);
        std::swap(all, S.showAll);
    }
    if (!c.empty()) {
        bool shown[T::kControls] = {};
        for (const auto& [k, v] : c) {
            if (S.raw[k] == v) continue;
            S.raw[k] = v;
            shown[k] = true;
        }
        for (int k = 0; k < T::kControls; ++k) if (shown[k]) report(x, k);
    }
    if (all) {
        for (int k = 0; k < T::kControls; ++k) report(x, k);
    }
    if (++S.polls >= 100) {                   // about every 5 s: late blocks to the console, if any
        S.polls = 0;
        Worker* W = S.worker;
        if (S.overruns != S.overrunsShown || verbose_load) {
            // the time a block took on the worker, of the block's own time (above 100 %: too slow)
            const uint64_t b = W ? W->workBlocks.exchange(0) : 0;
            const double per = S.sr > 0 && S.n > 0 ? 1e9 * S.n / S.sr : 1.0;
            const double avg = b ? 100.0 * double(W->workNs.exchange(0)) / double(b) / per : 0.0;
            const double mx = W ? 100.0 * double(W->workMaxNs.exchange(0)) / per : 0.0;
            post("%s: %ld blocks late (last seconds), delay %d blocks, a block takes %.0f %% of its time (max %.0f %%)",
                 T::kName, S.overruns - S.overrunsShown, W ? int(W->produced.load() - S.consumed) : 0, avg, mx);
            S.overrunsShown = S.overruns;
        } else if (W) {
            W->workBlocks.store(0); W->workNs.store(0); W->workMaxNs.store(0);
        }
    }
    if (S.asleep != S.asleepShown) {
        S.asleepShown = S.asleep;
        t_atom a;
        SETFLOAT(&a, S.asleep ? 1 : 0);
        outlet_anything(x->info, gensym("asleep"), 1, &a);
    }
    clock_delay(x->poll, S.booting.load() == 1 ? 20 : 50);
}

template <class T> struct Class {
    static t_class* cls;
    static t_class* proxyCls;
};
template <class T> t_class* Class<T>::cls = nullptr;
template <class T> t_class* Class<T>::proxyCls = nullptr;

template <class T> void proxy_any(Proxy<T>* p, t_symbol* s, int argc, t_atom* argv) { message(p->owner, s, argc, argv); }

// [<name>~ <library> insert]: the library folder (default: the patch's folder) and the mode of the defaults
template <class T> void* obj_new(t_symbol*, int argc, t_atom* argv) {
    Obj<T>* x = reinterpret_cast<Obj<T>*>(pd_new(Class<T>::cls));
    x->s = new typename Obj<T>::State();
    x->canvas = canvas_getcurrent();
    std::string lib;
    for (int i = 0; i < argc; ++i) {
        if (argv[i].a_type != A_SYMBOL) continue;
        const std::string a = atom_getsymbol(argv + i)->s_name;
        if (a == "insert") x->s->insert = true;
        else if (a == "send") x->s->insert = false;
        else lib = a;
    }
    for (int c = 0; c < T::kControls; ++c)
        x->s->raw[c] = x->s->insert ? T::controls[c].insertDefault : T::controls[c].sendDefault;
    x->s->memory = 0;   // it starts with factory memory 1, as the unit's own sound
    inlet_new(&x->obj, &x->obj.ob_pd, &s_signal, &s_signal);
    x->proxy.pd = Class<T>::proxyCls;
    x->proxy.owner = x;
    inlet_new(&x->obj, &x->proxy.pd, nullptr, nullptr);
    outlet_new(&x->obj, &s_signal);
    outlet_new(&x->obj, &s_signal);
    x->info = outlet_new(&x->obj, nullptr);
    x->poll = clock_new(x, reinterpret_cast<t_method>(poll<T>));
    if (std::thread::hardware_concurrency() > 1) { x->s->threaded = true; start_worker(x); }
    x->s->library = resolve(x, lib);
    start_boot(x);
    return x;
}

template <class T> void obj_free(Obj<T>* x) {
    auto& S = *x->s;
    clock_free(x->poll);
    stop_worker(x);
    if (S.boot.joinable()) S.boot.join();   // a boot is not interrupted: wait for it
    delete x->s;
}

template <class T> void setup(const char* name) {
    Class<T>::cls = class_new(gensym(name), reinterpret_cast<t_newmethod>(obj_new<T>),
                              reinterpret_cast<t_method>(obj_free<T>), sizeof(Obj<T>), CLASS_DEFAULT, A_GIMME, 0);
    CLASS_MAINSIGNALIN(Class<T>::cls, Obj<T>, f);
    class_addmethod(Class<T>::cls, reinterpret_cast<t_method>(dsp<T>), gensym("dsp"), A_CANT, 0);
    class_addanything(Class<T>::cls, reinterpret_cast<t_method>(message<T>));
    Class<T>::proxyCls = class_new(gensym((std::string(name) + "-proxy").c_str()), nullptr, nullptr, sizeof(Proxy<T>),
                                   CLASS_PD, A_NULL);
    class_addanything(Class<T>::proxyCls, reinterpret_cast<t_method>(proxy_any<T>));
}

}  // namespace rlfx
