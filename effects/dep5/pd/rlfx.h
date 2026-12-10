// SPDX-License-Identifier: GPL-3.0-or-later
// rlfx.h: the Pd side shared by dep5~ and re3~, two effects whose firmware runs on Gearmulator's emulation of their
// hardware (third_party/gearmulator). One template, one Traits struct per effect (dep5~.cpp, re3~.cpp).
//
// What it does, in the manner of sverb~ (the controls, the protocol) and epsfx~ (the ROM from a folder, the worker):
//   - controls 0-127 by name (vrs23~ / skandrums protocol), val <control> <raw> in the unit's own steps
//   - the ROM is read from the library folder (default: the folder of the patch); the unit boots on a thread of
//     its own, the object passes the dry signal until it is ready
//   - thread 1 (default with more than one core): the emulation runs on a core of its own, one block later; the
//     audio thread only copies blocks, a block the worker did not finish in time comes out silent (status: overruns)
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

struct Worker {
    std::thread th;
    std::atomic<int> state{0};   // 0 idle, 1 a block to do, 2 done
    std::atomic<bool> quit{false};
    std::function<void()> job;
};

inline void worker_loop(Worker* w) {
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
        timespec ts{0, 100000};
        nanosleep(&ts, nullptr);
#else
        std::this_thread::sleep_for(std::chrono::microseconds(100));
#endif
    }
}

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
        std::vector<float> buf[6];            // worker: in L R, out L R; 4 5: scratch
        std::vector<std::function<void()>> queue;
        long overruns = 0;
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

template <class T> bool worker_busy(Obj<T>* x) {
    return x->s->worker && x->s->worker->state.load(std::memory_order_acquire) == 1;
}
// Whatever touches the unit: at once, or, while the worker runs a block, when it is done (next DSP tick).
template <class T> void flush(Obj<T>* x) {
    auto& S = *x->s;
    if (worker_busy(x) || S.queue.empty()) return;
    std::vector<std::function<void()>> q;
    q.swap(S.queue);
    for (auto& f : q) f();
}
template <class T> void run(Obj<T>* x, std::function<void()> f) {
    x->s->asleep = false;                       // a change wakes the emulation
    if (!worker_busy(x)) {
        flush(x);
        f();
    } else {
        x->s->queue.push_back(std::move(f));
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
            for (int c = 0; c < T::kControls; ++c) St.raw[c] = St.unit->get(c);   // runs on the Pd thread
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
                for (int c = 0; c < T::kControls; ++c) St.raw[c] = St.unit->get(c);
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
    for (int p : S.unit->takeChanged())
        if (p >= 0 && p < T::kControls) S.changed.emplace_back(p, S.unit->get(p));
}

template <class T> void start_worker(Obj<T>* x) {
    auto& S = *x->s;
    if (S.worker) return;
    S.worker = new Worker();
    S.worker->job = [x] {
        auto& St = *x->s;
        process(x, St.buf[0].data(), St.buf[1].data(), St.buf[2].data(), St.buf[3].data(), St.n);
    };
    S.worker->th = std::thread(worker_loop, S.worker);
}
template <class T> void stop_worker(Obj<T>* x) {
    auto& S = *x->s;
    if (!S.worker) return;
    S.worker->quit.store(true, std::memory_order_release);
    if (S.worker->th.joinable()) S.worker->th.join();
    delete S.worker;
    S.worker = nullptr;
    flush(x);
}

template <class T> t_int* perform(t_int* w) {
    Obj<T>* x = reinterpret_cast<Obj<T>*>(w[1]);
    auto& S = *x->s;
    const int n = int(w[2]);
    const float* inL = reinterpret_cast<float*>(w[3]);
    const float* inR = S.mono ? inL : reinterpret_cast<float*>(w[4]);
    float* outL = reinterpret_cast<float*>(w[5]);
    float* outR = reinterpret_cast<float*>(w[6]);
    if (!S.threaded || !S.worker || int(S.buf[0].size()) < n) {
        flush(x);
        // inlets and outlets may share their buffers: through the scratch
        if (int(S.buf[4].size()) >= n) {
            process(x, inL, inR, S.buf[4].data(), S.buf[5].data(), n);
            std::copy(S.buf[4].begin(), S.buf[4].begin() + n, outL);
            std::copy(S.buf[5].begin(), S.buf[5].begin() + n, outR);
        }
        return w + 7;
    }
    Worker& W = *S.worker;
    if (W.state.load(std::memory_order_acquire) == 1) {   // the block before: wait a little (a fifth of a block),
        // never the whole block: that spin left the audio thread no time for the rest (underruns on the Bela)
        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(long(0.2e6 * n / S.sr));
        while (W.state.load(std::memory_order_acquire) == 1 && std::chrono::steady_clock::now() < until) {}
    }
    const int st = W.state.load(std::memory_order_acquire);
    if (st == 1) {
        ++S.overruns;
        std::fill(outL, outL + n, 0.f);
        std::fill(outR, outR + n, 0.f);
        return w + 7;
    }
    std::copy(inL, inL + n, S.buf[0].data());
    std::copy(inR, inR + n, S.buf[1].data());
    if (st == 2) {
        std::copy(S.buf[2].begin(), S.buf[2].begin() + n, outL);
        std::copy(S.buf[3].begin(), S.buf[3].begin() + n, outR);
    } else {
        std::fill(outL, outL + n, 0.f);
        std::fill(outR, outR + n, 0.f);
    }
    W.state.store(0, std::memory_order_release);
    flush(x);
    W.state.store(1, std::memory_order_release);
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
    if (S.worker) while (worker_busy(x)) {}
    if (S.worker) S.worker->state.store(0);
    flush(x);
    S.sr = sp[0]->s_sr;
    S.n = sp[0]->s_n;
    for (auto& b : S.buf) b.assign(size_t(S.n), 0.f);
    S.mono = S.monoMode < 0 ? !right_connected(x) : S.monoMode == 1;
    if (S.unit) S.unit->setRate(float(S.sr));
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
    if (!S.changed.empty() && !worker_busy(x)) {
        std::vector<std::pair<int, int>> c;
        c.swap(S.changed);
        bool shown[T::kControls] = {};
        for (const auto& [k, v] : c) {
            if (S.raw[k] == v) continue;
            S.raw[k] = v;
            shown[k] = true;
        }
        for (int k = 0; k < T::kControls; ++k) if (shown[k]) report(x, k);
    }
    if (S.showAll && !worker_busy(x)) {
        S.showAll = false;
        for (int k = 0; k < T::kControls; ++k) report(x, k);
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
