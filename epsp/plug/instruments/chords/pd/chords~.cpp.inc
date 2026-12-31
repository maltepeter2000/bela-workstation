// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Peter
//
// chords~ -- one key plays a chord of four notes: Peter's ESP program CHORDS (after the chord
// model of Plaits) for Pure Data and the native EPSP (plugin track). lofichords~.cpp builds the
// same object as lofichords~ (LOFI CHORDS: coarse waves, DETUNE, WOBBLE, DUST). The sound:
// chords_core.h.
//
//   inlet 1   float: a raw MIDI byte, as [midiin] gives them (notes and note off, bend, CC 1
//                    wheel, 2 XCTRL, 4 pedal, 64 sustain, 120 / 123, channel pressure)
//             list:  note velocity (velocity 0: note off)
//             any:   a message, see below
//   outlet 1  signal, left      outlet 2  signal, right
//   outlet 3  info <name> <0-127> <text> for every change; preset <i> <name> (presets)
//
//   n <name> <0-127>    set a control (the names: chord inversion wave spread color level attack
//                       decay sustain release velocity transpose chordsrc chordmod invsrc invmod
//                       wavesrc wavemod; lofichords~: detune wobble dust instead of velocity
//                       transpose)
//   ninfo <name>        report it as info        dump   every control as info
//   preset <i>          the four variations of the ESP program (0-3)
//   presets             list them                init   the defaults
//   random <kind> [seed]  a sound by chance (kind: any word; seed: the same sound again)
//   bend <-1..1>        two semitones each way   mod <0..1>   the wheel
//   stop                silence at once
#include <cstdlib>
#include <cstring>
#include <string>

#include "../../../../pdshim/m_pd.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
#include "chords_core.h"

#ifndef CHORDS_LOFI
#define CHORDS_LOFI 0
#define CHORDS_NAME "chords~"
#define CHORDS_ID chords
#endif
#define CHORDS_CAT2(a, b) a##b
#define CHORDS_CAT(a, b) CHORDS_CAT2(a, b)
#define CH(x) CHORDS_CAT(CHORDS_ID, x)

using chords::kParamCount;

static t_class *CH(_class);

struct CH(_t) {
    t_object obj;
    t_outlet *info;
    chords::Synth *syn;
    int status, nd, d0;                       // the raw MIDI parser
};
typedef struct CH(_t) t_chords;

extern "C" int CH(_preset_count)(void) { return chords::kPresetCount; }
extern "C" const char *CH(_preset_name)(int i) {
    return i >= 0 && i < chords::kPresetCount ? chords::preset(CHORDS_LOFI, i).name : "";
}

static const chords::ParamDef *P = chords::params(CHORDS_LOFI);

static int find_param(const char *s) {
    for (int p = 0; p < kParamCount; ++p)
        if (P[p].label[0] && !std::strcmp(P[p].name, s)) return p;
    return -1;
}

static void report(t_chords *x, int p) {
    t_atom a[3];
    SETSYMBOL(&a[0], gensym(P[p].name));
    SETFLOAT(&a[1], x->syn->get(p));
    SETSYMBOL(&a[2], gensym(chords::text(CHORDS_LOFI, p, x->syn->get(p)).c_str()));
    outlet_anything(x->info, gensym("info"), 3, a);
}

static void dump(t_chords *x) {
    for (int p = 0; p < kParamCount; ++p)
        if (P[p].label[0]) report(x, p);
}

static void midi_message(t_chords *x, int st, int a, int b) {
    const int t = st & 0xF0;
    if (t == 0x90 && b > 0) x->syn->noteOn(a, b);
    else if (t == 0x80 || t == 0x90) x->syn->noteOff(a);
    else if (t == 0xE0) x->syn->bend(((b << 7 | a) - 8192) / 8192.f * 2.f);
    else if (t == 0xB0) x->syn->control(a, b);
    else if (t == 0xD0) x->syn->pressure(a);
}

static void chords_float(t_chords *x, t_floatarg f) {   // raw MIDI bytes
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

static void chords_list(t_chords *x, t_symbol *, int ac, t_atom *av) {
    if (ac >= 2) x->syn->noteOn(int(atom_getfloat(av)), int(atom_getfloat(av + 1)));
}

static void chords_anything(t_chords *x, t_symbol *s, int ac, t_atom *av) {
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
        for (int i = 0; i < chords::kPresetCount; ++i) {
            t_atom a[2];
            SETFLOAT(&a[0], i);
            SETSYMBOL(&a[1], gensym(chords::preset(CHORDS_LOFI, i).name));
            outlet_anything(x->info, gensym("preset"), 2, a);
        }
    } else if (m == "init") {
        x->syn->init();
        dump(x);
    } else if (m == "random") {
        unsigned seed = ac >= 2 ? unsigned(atom_getfloat(av + 1)) : unsigned(std::rand());
        if (!seed) seed = unsigned(std::rand()) | 1u;
        auto next = [&seed](int n) { seed = seed * 1103515245u + 12345u; return int((seed >> 16) % unsigned(n)); };
        x->syn->preset(next(chords::kPresetCount));   // a variation as the ground, then by chance
        x->syn->set(chords::kChord, next(128));
        x->syn->set(chords::kInversion, 30 + next(60));
        x->syn->set(chords::kWave, next(128));
        x->syn->set(chords::kSpread, 40 + next(88));
        x->syn->set(chords::kColor, next(128));
        x->syn->set(chords::kAttack, next(3) ? next(40) : 40 + next(60));
        x->syn->set(chords::kDecay, 60 + next(60));
        x->syn->set(chords::kSustain, next(3) ? next(128) : 0);
        x->syn->set(chords::kRelease, 40 + next(70));
        if (CHORDS_LOFI) {
            x->syn->set(chords::kDetune, next(90));
            x->syn->set(chords::kWobble, next(110));
        }
        dump(x);
    } else if (m == "bend" && ac >= 1) {
        x->syn->bend(atom_getfloat(av) * 2.f);
    } else if (m == "mod" && ac >= 1) {
        x->syn->control(1, int(atom_getfloat(av) * 127.f));
    } else if (m == "stop") {
        x->syn->reset();
    } else {
        const int p = find_param(m.c_str());           // <name> [<0-127>]
        if (p < 0) { pd_error(x, CHORDS_NAME ": no method '%s'", m.c_str()); return; }
        if (ac >= 1) x->syn->set(p, int(atom_getfloat(av)));
        report(x, p);
    }
}

static t_int *chords_perform(t_int *w) {
    t_chords *x = reinterpret_cast<t_chords *>(w[1]);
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

static void chords_dsp(t_chords *x, t_signal **sp) {
    x->syn->setRate(sp[0]->s_sr);
    dsp_add(chords_perform, 4, x, sp[0]->s_vec, sp[1]->s_vec, sp[0]->s_n);
}

static void *chords_new(t_symbol *, int, t_atom *) {
    t_chords *x = reinterpret_cast<t_chords *>(pd_new(CH(_class)));
    x->syn = new chords::Synth(CHORDS_LOFI);
    x->syn->setRate(sys_getsr() > 0 ? sys_getsr() : 44100);
    x->syn->init();
    x->syn->preset(0);
    x->status = x->nd = x->d0 = 0;
    outlet_new(&x->obj, &s_signal);
    outlet_new(&x->obj, &s_signal);
    x->info = outlet_new(&x->obj, nullptr);
    return x;
}

static void chords_free(t_chords *x) { delete x->syn; }

extern "C" __attribute__((visibility("default"))) void CH(_tilde_setup)(void) {
    CH(_class) = class_new(gensym(CHORDS_NAME), reinterpret_cast<t_newmethod>(chords_new),
                           reinterpret_cast<t_method>(chords_free), sizeof(t_chords), CLASS_DEFAULT, A_GIMME, 0);
    class_addfloat(CH(_class), reinterpret_cast<t_method>(chords_float));
    class_addlist(CH(_class), reinterpret_cast<t_method>(chords_list));
    class_addanything(CH(_class), reinterpret_cast<t_method>(chords_anything));
    class_addmethod(CH(_class), reinterpret_cast<t_method>(chords_dsp), gensym("dsp"), A_CANT, 0);
}
