// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Peter
//
// syncussion~ -- a drum synthesizer after the Pearl Syncussion SY-1 (1979), two channels, for Pure
// Data and the native EPSP (plugin track). The sound: syncussion_core.h.
//
//   inlet 1   float: a raw MIDI byte, as [midiin] gives them (notes, bend, CC 1 = WIDTH of both
//                    channels, CC 120 / 123)
//             list:  note velocity (velocity 0: nothing, the drums play out)
//             any:   a message, see below
//   outlet 1  signal, left      outlet 2  signal, right
//   outlet 3  info <name> <0-127> <text> for every change; preset <i> <name> (presets)
//
//   n <name> <0-127>    set a control (the names: keys mode1 mode2 tune1 tune2 decay1 decay2
//                       width1 width2 sweep1 sweep2 speed1 speed2 lfo lforate lfodepth1
//                       lfodepth2 spread level1 level2 volume)
//   ninfo <name>        report it as info        dump   every control as info
//   preset <i>          DISCO TOMS, KICK AND NOISE, THIN METAL, LASER (0-3)
//   presets             list them                init   the defaults
//   random <kind> [seed]  a sound by chance (kind: any word; seed: the same sound again)
//   bend <-1..1>        two semitones each way   mod <0..1>   the wheel: WIDTH of both
//   stop                silence at once
#include <cstdlib>
#include <cstring>
#include <string>

#include "../../../../pdshim/m_pd.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
#include "syncussion_core.h"

using syncussion::kParamCount;
using syncussion::kParams;

static t_class *syncussion_class;

struct t_syncussion {
    t_object obj;
    t_outlet *info;
    syncussion::Synth *syn;
    int status, nd, d0;                       // the raw MIDI parser
};

extern "C" int syncussion_preset_count(void) { return syncussion::kPresetCount; }
extern "C" const char *syncussion_preset_name(int i) {
    return i >= 0 && i < syncussion::kPresetCount ? syncussion::kPresets[i].name : "";
}

static int find_param(const char *s) {
    for (int p = 0; p < kParamCount; ++p)
        if (!std::strcmp(kParams[p].name, s)) return p;
    return -1;
}

static void report(t_syncussion *x, int p) {
    t_atom a[3];
    SETSYMBOL(&a[0], gensym(kParams[p].name));
    SETFLOAT(&a[1], x->syn->get(p));
    SETSYMBOL(&a[2], gensym(syncussion::text(p, x->syn->get(p)).c_str()));
    outlet_anything(x->info, gensym("info"), 3, a);
}

static void dump(t_syncussion *x) { for (int p = 0; p < kParamCount; ++p) report(x, p); }

static void midi_message(t_syncussion *x, int st, int a, int b) {
    const int t = st & 0xF0;
    if (t == 0x90 && b > 0) x->syn->noteOn(a, b);
    else if (t == 0xE0) x->syn->bend(((b << 7 | a) - 8192) / 8192.f * 2.f);
    else if (t == 0xB0 && a == 1) x->syn->wheel(b / 127.f);
    else if (t == 0xB0 && (a == 120 || a == 123)) x->syn->reset();
}

static void syncussion_float(t_syncussion *x, t_floatarg f) {   // raw MIDI bytes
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

static void syncussion_list(t_syncussion *x, t_symbol *, int ac, t_atom *av) {
    if (ac >= 2) x->syn->noteOn(int(atom_getfloat(av)), int(atom_getfloat(av + 1)));
}

static void syncussion_anything(t_syncussion *x, t_symbol *s, int ac, t_atom *av) {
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
        for (int i = 0; i < syncussion::kPresetCount; ++i) {
            t_atom a[2];
            SETFLOAT(&a[0], i);
            SETSYMBOL(&a[1], gensym(syncussion::kPresets[i].name));
            outlet_anything(x->info, gensym("preset"), 2, a);
        }
    } else if (m == "init") {
        x->syn->init();
        dump(x);
    } else if (m == "random") {
        unsigned seed = ac >= 2 ? unsigned(atom_getfloat(av + 1)) : unsigned(std::rand());
        if (!seed) seed = unsigned(std::rand()) | 1u;
        for (int p = 0; p < kParamCount; ++p) {   // a drum: every control by chance, levels sensible
            seed = seed * 1103515245u + 12345u;
            int v = int((seed >> 16) % 128u);
            if (p == syncussion::kLevel1 || p == syncussion::kLevel2) v = 60 + v % 40;
            if (p == syncussion::kVolume) v = 100;
            if (p == syncussion::kLfoDepth1 || p == syncussion::kLfoDepth2) v = v * v / 127 / 2;
            if (p == syncussion::kTune1 || p == syncussion::kTune2) v = 52 + v % 25;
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
        if (p < 0) { pd_error(x, "syncussion~: no method '%s'", m.c_str()); return; }
        if (ac >= 1) x->syn->set(p, int(atom_getfloat(av)));
        report(x, p);
    }
}

static t_int *syncussion_perform(t_int *w) {
    t_syncussion *x = reinterpret_cast<t_syncussion *>(w[1]);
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

static void syncussion_dsp(t_syncussion *x, t_signal **sp) {
    x->syn->setRate(sp[0]->s_sr);
    dsp_add(syncussion_perform, 4, x, sp[0]->s_vec, sp[1]->s_vec, sp[0]->s_n);
}

static void *syncussion_new(t_symbol *, int, t_atom *) {
    t_syncussion *x = reinterpret_cast<t_syncussion *>(pd_new(syncussion_class));
    x->syn = new syncussion::Synth();
    x->syn->setRate(sys_getsr() > 0 ? sys_getsr() : 44100);
    x->syn->init();
    x->syn->preset(0);
    x->status = x->nd = x->d0 = 0;
    outlet_new(&x->obj, &s_signal);
    outlet_new(&x->obj, &s_signal);
    x->info = outlet_new(&x->obj, nullptr);
    return x;
}

static void syncussion_free(t_syncussion *x) { delete x->syn; }

extern "C" __attribute__((visibility("default"))) void syncussion_tilde_setup(void) {
    syncussion_class = class_new(gensym("syncussion~"), reinterpret_cast<t_newmethod>(syncussion_new),
                                 reinterpret_cast<t_method>(syncussion_free), sizeof(t_syncussion),
                                 CLASS_DEFAULT, A_GIMME, 0);
    class_addfloat(syncussion_class, reinterpret_cast<t_method>(syncussion_float));
    class_addlist(syncussion_class, reinterpret_cast<t_method>(syncussion_list));
    class_addanything(syncussion_class, reinterpret_cast<t_method>(syncussion_anything));
    class_addmethod(syncussion_class, reinterpret_cast<t_method>(syncussion_dsp), gensym("dsp"), A_CANT, 0);
}
