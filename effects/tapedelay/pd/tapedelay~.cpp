// SPDX-License-Identifier: MIT
// tapedelay~ -- Airwindows TapeDelay2 (Chris Johnson, MIT, see ../LICENSE-airwindows and
// tapedelay2_core.h) as a Pd object, for the effect sends of bela-workstation: a tape echo that
// changes its time by the speed of a full tape loop (turning time wobbles like a tape deck), the
// regeneration through a band-pass (freq, reso) inside the loop, flutter that follows the level.
// By default a send effect (mix 127, wet only); [tapedelay~ insert] starts with mix 64 (as the
// plugin's 0.5: dry and wet both at full level, the echo only adds).
//
//   inlet 1   signal: left (or mono); any: a message, see below
//   inlet 2   signal: right (not connected: the left alone)
//   inlet 3   any: a message (the same set as inlet 1)
//   outlet 1  signal, left
//   outlet 2  signal, right
//   outlet 3  messages: value <control> <v> <text> (answer to get), dump tapedelay ... (answer to
//             dump), display <title> <text> on every change
//
// Controls, all 0 .. 127 (the plugin's 0 .. 1):
//   time      the tape speed as a delay: 0 = 77 ms (the fastest loop) .. 127 = 2 s     default 43 (about 350 ms)
//             (the plugin's Time runs the other way: Time = 1 - time / 127; 44.1 kHz, longer at 48 kHz)
//   regen     the feedback (the plugin squares it)                                   default 64
//   freq      the band-pass in the loop and at the output                            default 64
//   reso      its resonance                                                          default 0
//   flutter   the wobble, following the level of the input                           default 0
//   mix       the plugin's Dry/Wet: 0 dry only, 64 dry and wet both full, 127 wet only   default 127 (send), 64 (insert)
//
// Messages: <control> <v>, get <control>, dump (-> dump tapedelay t r f q fl m; the same restores),
// defaults / reset, send / insert, clear (empties the tape), print.

#include "m_pd.h"
#include "g_canvas.h"

#include "tapedelay2_core.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

enum { kTime, kRegen, kFreq, kReso, kFlutter, kMix, kControls };

struct Control {
    const char* name;
    const char* title;
    int send_default, insert_default;
};
const Control kTable[kControls] = {
    {"time", "Delay Time", 43, 43},  {"regen", "Regen", 64, 64},   {"freq", "Tone Freq", 64, 64},
    {"reso", "Tone Reso", 0, 0},     {"flutter", "Flutter", 0, 0}, {"mix", "Dry/Wet", 127, 64},
};

int find_control(t_symbol* s) {
    for (int i = 0; i < kControls; ++i)
        if (!std::strcmp(s->s_name, kTable[i].name)) return i;
    return -1;
}

t_class* tapedelay_class = nullptr;
t_class* tapedelay_proxy_class = nullptr;

struct t_tapedelay;
struct t_proxy {
    t_pd pd;
    t_tapedelay* owner;
};

struct t_tapedelay {
    t_object obj;
    t_float f;
    t_canvas* canvas;
    t_outlet* out;
    t_proxy proxy;
    TapeDelay2Core* core;
    std::vector<float>* tmp;   // copies of the inputs (Pd may hand in the output buffers)
    bool insert;
    bool mono;
    int v[kControls];
};

void apply(t_tapedelay* x) {
    TapeDelay2Core& c = *x->core;
    c.A = 1.0f - x->v[kTime] / 127.0f;
    c.B = x->v[kRegen] / 127.0f;
    c.C = x->v[kFreq] / 127.0f;
    c.D = x->v[kReso] / 127.0f;
    c.E = x->v[kFlutter] / 127.0f;
    c.F = x->v[kMix] / 127.0f;
}

void text_of(t_tapedelay* x, int i, char* buf, size_t n) {
    const TapeDelay2Core& c = *x->core;
    const int v = x->v[i];
    switch (i) {
        case kTime: snprintf(buf, n, "%.0f ms", c.delayMs()); break;
        case kRegen: snprintf(buf, n, "%.0f %%", 100.0 * (v / 127.0) * (v / 127.0)); break;
        case kFreq: {
            double ce = std::floor(c.sampleRate / 44100.0);
            ce = ce < 1 ? 1 : (ce > 4 ? 4 : ce);
            const double hz = (std::pow(v / 127.0, 3) * 0.4 + 0.0001) * c.sampleRate / ce;
            if (hz >= 1000) snprintf(buf, n, "%.1f kHz", hz / 1000);
            else snprintf(buf, n, "%.0f Hz", hz);
            break;
        }
        case kMix:
            if (v == 0) snprintf(buf, n, "dry");
            else if (v == 127) snprintf(buf, n, "wet");
            else if (v == 64) snprintf(buf, n, "dry+wet");
            else snprintf(buf, n, "%d", v);
            break;
        default: snprintf(buf, n, "%d", v);
    }
}

void display(t_tapedelay* x, int i) {
    char buf[48];
    text_of(x, i, buf, sizeof buf);
    t_atom a[2];
    SETSYMBOL(a, gensym(kTable[i].title));
    SETSYMBOL(a + 1, gensym(buf));
    outlet_anything(x->out, gensym("display"), 2, a);
}

void set_value(t_tapedelay* x, int i, int v, bool show = true) {
    if (i < 0 || i >= kControls) return;
    x->v[i] = v < 0 ? 0 : (v > 127 ? 127 : v);
    apply(x);
    if (show) display(x, i);
}

void set_defaults(t_tapedelay* x) {
    for (int i = 0; i < kControls; ++i)
        x->v[i] = x->insert ? kTable[i].insert_default : kTable[i].send_default;
    apply(x);
}

void report(t_tapedelay* x, int i) {
    char buf[48];
    text_of(x, i, buf, sizeof buf);
    t_atom a[3];
    SETSYMBOL(a, gensym(kTable[i].name));
    SETFLOAT(a + 1, x->v[i]);
    SETSYMBOL(a + 2, gensym(buf));
    outlet_anything(x->out, gensym("value"), 3, a);
}

void dump(t_tapedelay* x) {
    t_atom a[kControls + 1];
    SETSYMBOL(a, gensym("tapedelay"));
    for (int i = 0; i < kControls; ++i) SETFLOAT(a + 1 + i, x->v[i]);
    outlet_anything(x->out, gensym("dump"), kControls + 1, a);
}

void command(t_tapedelay* x, t_symbol* s, int argc, t_atom* argv) {
    const int i = find_control(s);
    if (i >= 0) {
        if (argc > 0) set_value(x, i, int(std::lround(atom_getfloat(argv))));
        else report(x, i);
        return;
    }
    const char* m = s->s_name;
    if (!std::strcmp(m, "get") && argc >= 1) {
        const int k = find_control(atom_getsymbol(argv));
        if (k >= 0) report(x, k);
    } else if (!std::strcmp(m, "dump")) {
        if (argc == 0) dump(x);
        else if (atom_getsymbol(argv) == gensym("tapedelay"))
            for (int k = 0; k + 1 < argc && k < kControls; ++k)
                set_value(x, k, int(std::lround(atom_getfloat(argv + 1 + k))), false);
    } else if (!std::strcmp(m, "defaults") || !std::strcmp(m, "reset")) {
        set_defaults(x);
    } else if (!std::strcmp(m, "send") || !std::strcmp(m, "insert")) {
        x->insert = m[0] == 'i';
        set_value(x, kMix, x->insert ? 64 : 127, false);
    } else if (!std::strcmp(m, "clear")) {
        x->core->reset();
    } else if (!std::strcmp(m, "print")) {
        for (int k = 0; k < kControls; ++k) {
            char buf[48];
            text_of(x, k, buf, sizeof buf);
            post("tapedelay~: %-8s %3d  %s", kTable[k].name, x->v[k], buf);
        }
    } else {
        pd_error(x, "tapedelay~: unknown message %s", m);
    }
}

void proxy_anything(t_proxy* p, t_symbol* s, int argc, t_atom* argv) { command(p->owner, s, argc, argv); }

bool right_connected(t_tapedelay* x) {
    if (!x->canvas) return true;
    t_linetraverser t;
    linetraverser_start(&t, x->canvas);
    while (linetraverser_next(&t))
        if (t.tr_ob2 == &x->obj && t.tr_inno == 1) return true;
    return false;
}

t_int* tapedelay_perform(t_int* w) {
    t_tapedelay* x = reinterpret_cast<t_tapedelay*>(w[1]);
    const t_sample* inl = reinterpret_cast<t_sample*>(w[2]);
    const t_sample* inr = x->mono ? inl : reinterpret_cast<t_sample*>(w[3]);
    t_sample* outl = reinterpret_cast<t_sample*>(w[4]);
    t_sample* outr = reinterpret_cast<t_sample*>(w[5]);
    const int n = int(w[6]);
    float* l = x->tmp->data();
    float* r = l + n;
    for (int i = 0; i < n; ++i) { l[i] = inl[i]; r[i] = inr[i]; }
    x->core->process(l, r, outl, outr, n);
    return w + 7;
}

void tapedelay_dsp(t_tapedelay* x, t_signal** sp) {
    x->core->sampleRate = sp[0]->s_sr;
    x->tmp->assign(size_t(2 * sp[0]->s_n), 0.f);
    x->mono = !right_connected(x);
    dsp_add(tapedelay_perform, 6, x, sp[0]->s_vec, sp[1]->s_vec, sp[2]->s_vec, sp[3]->s_vec, t_int(sp[0]->s_n));
}

void* tapedelay_new(t_symbol*, int argc, t_atom* argv) {
    t_tapedelay* x = reinterpret_cast<t_tapedelay*>(pd_new(tapedelay_class));
    x->f = 0;
    x->canvas = canvas_getcurrent();
    x->core = new TapeDelay2Core();
    x->core->sampleRate = sys_getsr() > 0 ? sys_getsr() : 44100.0;
    x->tmp = new std::vector<float>();
    x->insert = false;
    x->mono = false;
    for (int i = 0; i < argc; ++i)
        if (argv[i].a_type == A_SYMBOL) {
            t_symbol* s = argv[i].a_w.w_symbol;
            if (s == gensym("insert")) x->insert = true;
            else if (s == gensym("send")) x->insert = false;
            else pd_error(x, "tapedelay~: unknown argument %s (send, insert)", s->s_name);
        }
    set_defaults(x);
    inlet_new(&x->obj, &x->obj.ob_pd, &s_signal, &s_signal);
    x->proxy.pd = tapedelay_proxy_class;
    x->proxy.owner = x;
    inlet_new(&x->obj, &x->proxy.pd, nullptr, nullptr);
    outlet_new(&x->obj, &s_signal);
    outlet_new(&x->obj, &s_signal);
    x->out = outlet_new(&x->obj, nullptr);
    return x;
}

void tapedelay_free(t_tapedelay* x) {
    delete x->core;
    delete x->tmp;
}

}  // namespace

extern "C" {
#if defined(_WIN32)
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
void tapedelay_tilde_setup(void) {
    tapedelay_class = class_new(gensym("tapedelay~"), reinterpret_cast<t_newmethod>(tapedelay_new),
                                reinterpret_cast<t_method>(tapedelay_free), sizeof(t_tapedelay), CLASS_DEFAULT,
                                A_GIMME, 0);
    CLASS_MAINSIGNALIN(tapedelay_class, t_tapedelay, f);
    class_addanything(tapedelay_class, reinterpret_cast<t_method>(command));
    class_addmethod(tapedelay_class, reinterpret_cast<t_method>(tapedelay_dsp), gensym("dsp"), A_CANT, 0);
    tapedelay_proxy_class = class_new(gensym("tapedelay~ messages"), nullptr, nullptr, sizeof(t_proxy),
                                      CLASS_PD | CLASS_NOINLET, A_NULL);
    class_addanything(tapedelay_proxy_class, reinterpret_cast<t_method>(proxy_anything));
}
}
