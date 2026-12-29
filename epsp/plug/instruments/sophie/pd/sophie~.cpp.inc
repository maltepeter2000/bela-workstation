// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Peter
//
// sophie~ -- metallic percussion for Pure Data and the native EPSP (plugin track), after
// digisophie (soejrd, MIT; a port of Sophie for Schwung by Matt Estela). The sound: sophie_core.h,
// the synthesis third_party/digisophie (unchanged, MIT).
//
//   inlet 1   float: a raw MIDI byte, as [midiin] gives them (notes, bend, CC 1 = FEEDBACK up,
//                    CC 120 / 123)
//             list:  note velocity (velocity 0: note off)
//             any:   a message, see below
//   outlet 1  signal, left      outlet 2  signal, right
//   outlet 3  info <name> <0-127> <text> for every change; preset <i> <name> (presets)
//
//   n <name> <0-127>    set a control (the names: model metal color fbk fold sweep transpose
//                       level decay sustain release vellevel voices)
//   ninfo <name>        report it as info        dump   every control as info
//   preset <i>          FUSE, BOOM, PIPE, SHARD (0-3)
//   presets             list them                init   the defaults
//   random <kind> [seed]  a sound by chance (kind: any word; seed: the same sound again)
//   bend <-1..1>        two semitones each way   mod <0..1>   the wheel: FEEDBACK up
//   stop                silence at once
#include <cstdlib>
#include <cstring>
#include <string>

#include "../../../../pdshim/m_pd.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
#include "sophie_core.h"

using sophie::kParamCount;
using sophie::kParams;

static t_class *sophie_class;

struct t_sophie {
    t_object obj;
    t_outlet *info;
    sophie::Synth *syn;
    int status, nd, d0;                       // the raw MIDI parser
};

extern "C" int sophie_preset_count(void) { return sophie::kPresetCount; }
extern "C" const char *sophie_preset_name(int i) {
    return i >= 0 && i < sophie::kPresetCount ? sophie::kPresets[i].name : "";
}

static int find_param(const char *s) {
    for (int p = 0; p < kParamCount; ++p)
        if (!std::strcmp(kParams[p].name, s)) return p;
    return -1;
}

static void report(t_sophie *x, int p) {
    t_atom a[3];
    SETSYMBOL(&a[0], gensym(kParams[p].name));
    SETFLOAT(&a[1], x->syn->get(p));
    SETSYMBOL(&a[2], gensym(sophie::text(p, x->syn->get(p)).c_str()));
    outlet_anything(x->info, gensym("info"), 3, a);
}

static void dump(t_sophie *x) { for (int p = 0; p < kParamCount; ++p) report(x, p); }

static void midi_message(t_sophie *x, int st, int a, int b) {
    const int t = st & 0xF0;
    if (t == 0x90) x->syn->noteOn(a, b);
    else if (t == 0x80) x->syn->noteOff(a);
    else if (t == 0xE0) x->syn->bend(((b << 7 | a) - 8192) / 8192.f * 2.f);
    else if (t == 0xB0 && a == 1) x->syn->wheel(b / 127.f);
    else if (t == 0xB0 && (a == 120 || a == 123)) x->syn->reset();
}

static void sophie_float(t_sophie *x, t_floatarg f) {   // raw MIDI bytes
    const int b = int(f) & 0xFF;
    if (b >= 0xF8) return;
    if (b & 0x80) {
        x->status = b < 0xF0 ? b : 0;
        x->nd = 0;
        return;
    }
    if (!x->status) return;
    const int t = x->status & 0xF0, need = (t == 0xC0 || t == 0xD0) ? 1 : 2;
    if (x->nd == 0 && need == 2) { x->d0 = b; x->nd = 1; return; }
    midi_message(x, x->status, need == 2 ? x->d0 : b, need == 2 ? b : 0);
    x->nd = 0;
}

static void sophie_list(t_sophie *x, t_symbol *, int ac, t_atom *av) {
    if (ac >= 2) x->syn->noteOn(int(atom_getfloat(av)), int(atom_getfloat(av + 1)));
}

static void sophie_anything(t_sophie *x, t_symbol *s, int ac, t_atom *av) {
    const std::string m = s->s_name;
    if (m == "n" && ac >= 2) {
        const int p = find_param(atom_getsymbol(av)->s_name);
        if (p < 0) return;
        x->syn->set(p, int(atom_getfloat(av + 1)));
        report(x, p);
    } else if (m == "ninfo" && ac >= 1) {
        const int p = find_param(atom_getsymbol(av)->s_name);
        if (p >= 0) report(x, p);
    } else if (m == "dump") {
        dump(x);
    } else if (m == "preset" && ac >= 1) {
        x->syn->preset(int(atom_getfloat(av)));
        dump(x);
    } else if (m == "presets") {
        for (int i = 0; i < sophie::kPresetCount; ++i) {
            t_atom a[2];
            SETFLOAT(&a[0], i);
            SETSYMBOL(&a[1], gensym(sophie::kPresets[i].name));
            outlet_anything(x->info, gensym("preset"), 2, a);
        }
    } else if (m == "init") {
        x->syn->init();
        dump(x);
    } else if (m == "random") {
        unsigned seed = ac >= 2 ? unsigned(atom_getfloat(av + 1)) : unsigned(std::rand());
        if (!seed) seed = unsigned(std::rand()) | 1u;
        for (int p = 0; p < kParamCount; ++p) {   // every control by chance, levels sensible
            seed = seed * 1103515245u + 12345u;
            int v = int((seed >> 16) % 128u);
            if (p == sophie::kLevel) v = 100;
            if (p == sophie::kVoices) continue;
            if (p == sophie::kTranspose) v = 64 + (v % 25) - 12;
            if (p == sophie::kSustain) v = v < 90 ? 0 : v;
            if (p == sophie::kDecay || p == sophie::kRelease) v = 60 + v % 60;
            x->syn->set(p, v);
        }
        dump(x);
    } else if (m == "bend" && ac >= 1) {
        x->syn->bend(atom_getfloat(av) * 2.f);
    } else if (m == "mod" && ac >= 1) {
        x->syn->wheel(atom_getfloat(av));
    } else if (m == "stop") {
        x->syn->reset();
    } else {
        const int p = find_param(m.c_str());           // <name> [<0-127>]
        if (p < 0) { pd_error(x, "sophie~: no method '%s'", m.c_str()); return; }
        if (ac >= 1) x->syn->set(p, int(atom_getfloat(av)));
        report(x, p);
    }
}

static t_int *sophie_perform(t_int *w) {
    t_sophie *x = reinterpret_cast<t_sophie *>(w[1]);
    t_sample *l = reinterpret_cast<t_sample *>(w[2]), *r = reinterpret_cast<t_sample *>(w[3]);
    const int n = int(w[4]);
    float bl[64], br[64];
    for (int o = 0; o < n; o += 64) {
        const int k = n - o < 64 ? n - o : 64;
        std::memset(bl, 0, sizeof bl);
        std::memset(br, 0, sizeof br);
        x->syn->process(bl, br, k);
        for (int i = 0; i < k; ++i) { l[o + i] = bl[i]; r[o + i] = br[i]; }
    }
    return w + 5;
}

static void sophie_dsp(t_sophie *x, t_signal **sp) {
    x->syn->setRate(sp[0]->s_sr);
    dsp_add(sophie_perform, 4, x, sp[0]->s_vec, sp[1]->s_vec, sp[0]->s_n);
}

static void *sophie_new(t_symbol *, int, t_atom *) {
    t_sophie *x = reinterpret_cast<t_sophie *>(pd_new(sophie_class));
    x->syn = new sophie::Synth();
    x->syn->setRate(sys_getsr() > 0 ? sys_getsr() : 44100);
    x->syn->init();
    x->syn->preset(0);
    x->status = x->nd = x->d0 = 0;
    outlet_new(&x->obj, &s_signal);
    outlet_new(&x->obj, &s_signal);
    x->info = outlet_new(&x->obj, nullptr);
    return x;
}

static void sophie_free(t_sophie *x) { delete x->syn; }

extern "C" __attribute__((visibility("default"))) void sophie_tilde_setup(void) {
    sophie_class = class_new(gensym("sophie~"), reinterpret_cast<t_newmethod>(sophie_new),
                                 reinterpret_cast<t_method>(sophie_free), sizeof(t_sophie),
                                 CLASS_DEFAULT, A_GIMME, 0);
    class_addfloat(sophie_class, reinterpret_cast<t_method>(sophie_float));
    class_addlist(sophie_class, reinterpret_cast<t_method>(sophie_list));
    class_addanything(sophie_class, reinterpret_cast<t_method>(sophie_anything));
    class_addmethod(sophie_class, reinterpret_cast<t_method>(sophie_dsp), gensym("dsp"), A_CANT, 0);
}
