// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Peter
//
// d50rev~ -- the reverb of d50~ (instruments/d50, after Michi71's PicoFace D-50: the 32 panel types of
// the D-50 on the Boss reverb core of the MT-32, munt's BReverbModel) as a Pd object, for the effect
// sends of bela-workstation. By default a send effect: balance 100 (wet only). [d50rev~ insert]
// starts with balance 50 to use it in line.
//
// The reverb runs as in the D-50 at 32 kHz on a mono send (the chip folds its input to mono and
// builds the stereo field from its taps): the input (L+R)/2 is resampled to 32 kHz, the wet stereo
// back to the host rate (64-tap Kaiser-windowed sinc, as d50~); the dry part stays at the host rate.
//
//   inlet 1   signal: left (or mono); any: a message, see below
//   inlet 2   signal: right (not connected: the left alone)
//   inlet 3   any: a message (the same set as inlet 1)
//   outlet 1  signal, left
//   outlet 2  signal, right
//   outlet 3  messages: value <control> <v> <text> (answer to get), dump d50rev type balance level
//             (answer to dump), display <title> <text> on every change
//
// Controls (the values in their own steps, as the D-50 panel):
//   type      1 .. 32     the reverb type (1 Small Hall .. 32 Space)    default 1
//   balance   0 .. 100    the D-50's reverb balance: below 50 the wet rises, above 50 the dry falls;
//                         100 = wet only                                default 100 (send), 50 (insert)
//   level     0 .. 127    output level, 100 = unity                     default 100
//
// Messages:
//   <control> <v>         set a control (type, balance, level)
//   get <control>         -> value <control> <v> <text>
//   dump                  -> dump d50rev type balance level;   dump d50rev t b l restores it
//   defaults / reset      the defaults of the mode (send or insert)
//   send / insert         balance 100 / 50
//   clear                 empties the reverb
//   print                 the controls to the Pd window
//
// The gated types follow the input (the reverb opens while there is signal, as in d50~); the
// reverse types start again whenever the input comes back after 100 ms of silence (the D-50
// restarts them with the note).

#include "../../../../pdshim/m_pd.h"
#include "../../../../pdshim/g_canvas.h"

#include "../../../instruments/d50/pd/engine/d5_engine/d5_effects.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>

namespace {

constexpr float kRate = 32000.0f;   // the reverb's own rate (its geometry and damping are 32 kHz)

const char* const kTypeNames[32] = {
    "Small Hall", "Medium Hall", "Large Hall", "Chapel", "Box", "Small Metal Room", "Small Room",
    "Medium Room", "Medium Large Room", "Large Room", "Single Delay 102", "Cross Delay 180",
    "Cross Delay 224", "Cross Delay 148", "Short Gate", "Long Gate", "Bright Hall", "Large Cave",
    "Steel Pan", "Delay 248", "Delay 338", "Cross Delay 157", "Cross Delay 252", "Cross Delay 274",
    "Gate Reverb", "Reverse Gate 360", "Reverse Gate 480", "Slap Back Short", "Slap Back Mid",
    "Slap Back Long", "Twisted Space", "Space"};

// ---- resampling: a 64-tap Kaiser-windowed sinc, 256 phases, linear between them ----------------
constexpr int kTaps = 64;
constexpr int kPhases = 256;

double bessel_i0(double x) {
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 40; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < 1e-12 * sum) break;
    }
    return sum;
}

// Push one input sample at a time; the outputs at the other rate come out through a callback.
// Output time t (in input samples) uses the inputs j = floor(t) - kTaps/2 + 1 .. floor(t) + kTaps/2.
template <int Ch>
class Resampler {
public:
    void configure(double in_rate, double out_rate) {
        step_ = in_rate / out_rate;
        const double lower = out_rate < in_rate ? out_rate / in_rate : 1.0;
        const double fc = lower * (0.5 - 0.034);   // cycles per input sample, the window's band below Nyquist
        const double beta = 7.0, i0b = bessel_i0(beta), pi = 3.14159265358979323846;
        kernel_.assign(size_t(kPhases + 1) * kTaps, 0.f);
        for (int p = 0; p <= kPhases; ++p) {
            double sum = 0.0;
            float* k = &kernel_[size_t(p) * kTaps];
            for (int i = 0; i < kTaps; ++i) {
                const double d = double(p) / kPhases + kTaps / 2 - 1 - i;   // t - j
                const double w = d / (kTaps / 2);
                const double win = w > -1.0 && w < 1.0 ? bessel_i0(beta * std::sqrt(1.0 - w * w)) / i0b : 0.0;
                const double s = std::fabs(d) < 1e-9 ? 2.0 * fc : std::sin(2.0 * pi * fc * d) / (pi * d);
                k[i] = float(s * win);
                sum += s * win;
            }
            for (int i = 0; i < kTaps; ++i) k[i] = float(k[i] / sum);
        }
        clear();
    }
    void clear() {
        std::memset(h_, 0, sizeof h_);
        w_ = 0;
        count_ = 0;
        next_ = 0.0;
    }
    template <typename Out>
    void push(const float* x, Out&& out) {
        for (int c = 0; c < Ch; ++c) h_[c][w_] = h_[c][w_ + kTaps] = x[c];
        w_ = (w_ + 1) % kTaps;
        ++count_;
        // an output at t needs the inputs up to floor(t) + kTaps/2
        while (next_ + kTaps / 2 <= double(count_ - 1)) {
            const long base = long(std::floor(next_));
            const double pf = (next_ - double(base)) * kPhases;
            const int p = int(pf);
            const float f = float(pf - p);
            const float* k0 = &kernel_[size_t(p) * kTaps];
            const float* k1 = k0 + kTaps;
            // input j = base - kTaps/2 + 1 + i sits m = count_-1-j samples back from the newest
            const long m0 = (count_ - 1) - (base - kTaps / 2 + 1);   // for i = 0
            float y[Ch];
            for (int c = 0; c < Ch; ++c) {
                const float* hp = h_[c] + w_ + kTaps - 1;   // the newest
                float s = 0.f;
                for (int i = 0; i < kTaps; ++i) {
                    const float k = k0[i] + f * (k1[i] - k0[i]);
                    s += k * hp[-(m0 - i)];
                }
                y[c] = s;
            }
            out(y);
            next_ += step_;
        }
    }

private:
    std::vector<float> kernel_;
    float h_[Ch][2 * kTaps] = {};
    int w_ = 0;
    long count_ = 0;
    double next_ = 0.0, step_ = 1.0;
};

// ---- the object ------------------------------------------------------------------------------
enum { kType, kBalance, kLevel, kControls };

struct Control {
    const char* name;
    const char* title;
    int lo, hi, send_default, insert_default;
};
const Control kTable[kControls] = {
    {"type", "Reverb Type", 1, 32, 1, 1},
    {"balance", "Reverb Balance", 0, 100, 100, 50},
    {"level", "Reverb Level", 0, 127, 100, 100},
};

int find_control(t_symbol* s) {
    for (int i = 0; i < kControls; ++i)
        if (!std::strcmp(s->s_name, kTable[i].name)) return i;
    return -1;
}

t_class* d50rev_class = nullptr;
t_class* d50rev_proxy_class = nullptr;

struct t_d50rev;
struct t_proxy {
    t_pd pd;
    t_d50rev* owner;
};

struct State {
    d5::Reverb rev;
    Resampler<1> down;              // host -> 32 kHz, the send
    Resampler<2> up;                // 32 kHz -> host, the wet
    std::deque<float> send32;       // the send at 32 kHz, waiting for the reverb
    std::deque<float> wetL, wetR;   // the wet at the host rate, waiting for the outlets
    float follow = 0.f;             // the send's level (reverse types: restart after silence)
    int quiet = 0;                  // 32 kHz samples under the threshold
};

struct t_d50rev {
    t_object obj;
    t_float f;
    t_canvas* canvas;
    t_outlet* out;
    t_proxy proxy;
    State* s;
    std::vector<float>* tmp;        // copies of the inputs (Pd may hand in the output buffers)
    double sr;
    bool insert;
    bool mono;
    int v[kControls];
};

void configure_reverb(t_d50rev* x) {
    d5::ReverbSpec spec;
    spec.type = x->v[kType] - 1;
    spec.balance = 1.0f;                       // wet only here: the balance is mixed at the host rate
    x->s->rev.configure(spec, kRate);
}

void text_of(t_d50rev* x, int i, char* buf, size_t n) {
    const int v = x->v[i];
    if (i == kType) snprintf(buf, n, "%02d %s", v, kTypeNames[v - 1]);
    else snprintf(buf, n, "%d", v);
}

void display(t_d50rev* x, int i) {
    char buf[48];
    text_of(x, i, buf, sizeof buf);
    t_atom a[2];
    SETSYMBOL(a, gensym(kTable[i].title));
    SETSYMBOL(a + 1, gensym(buf));
    outlet_anything(x->out, gensym("display"), 2, a);
}

void set_value(t_d50rev* x, int i, int v, bool show = true) {
    if (i < 0 || i >= kControls) return;
    const Control& c = kTable[i];
    v = v < c.lo ? c.lo : (v > c.hi ? c.hi : v);
    const bool changed = x->v[i] != v;
    x->v[i] = v;
    if (i == kType && changed) configure_reverb(x);
    if (show) display(x, i);
}

void set_defaults(t_d50rev* x) {
    for (int i = 0; i < kControls; ++i)
        set_value(x, i, x->insert ? kTable[i].insert_default : kTable[i].send_default, false);
}

void report(t_d50rev* x, int i) {
    char buf[48];
    text_of(x, i, buf, sizeof buf);
    t_atom a[3];
    SETSYMBOL(a, gensym(kTable[i].name));
    SETFLOAT(a + 1, x->v[i]);
    SETSYMBOL(a + 2, gensym(buf));
    outlet_anything(x->out, gensym("value"), 3, a);
}

void dump(t_d50rev* x) {
    t_atom a[kControls + 1];
    SETSYMBOL(a, gensym("d50rev"));
    for (int i = 0; i < kControls; ++i) SETFLOAT(a + 1 + i, x->v[i]);
    outlet_anything(x->out, gensym("dump"), kControls + 1, a);
}

void clear(t_d50rev* x) {
    configure_reverb(x);   // binds and empties the lines
    x->s->rev = d5::Reverb();
    configure_reverb(x);
}

void command(t_d50rev* x, t_symbol* s, int argc, t_atom* argv) {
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
        else if (atom_getsymbol(argv) == gensym("d50rev"))
            for (int k = 0; k + 1 < argc && k < kControls; ++k)
                set_value(x, k, int(std::lround(atom_getfloat(argv + 1 + k))), false);
    } else if (!std::strcmp(m, "defaults") || !std::strcmp(m, "reset")) {
        set_defaults(x);
    } else if (!std::strcmp(m, "send") || !std::strcmp(m, "insert")) {
        x->insert = m[0] == 'i';
        set_value(x, kBalance, x->insert ? 50 : 100, false);
    } else if (!std::strcmp(m, "clear")) {
        clear(x);
    } else if (!std::strcmp(m, "print")) {
        for (int k = 0; k < kControls; ++k) {
            char buf[48];
            text_of(x, k, buf, sizeof buf);
            post("d50rev~: %-8s %s", kTable[k].name, buf);
        }
    } else {
        pd_error(x, "d50rev~: unknown message %s", m);
    }
}

void proxy_anything(t_proxy* p, t_symbol* s, int argc, t_atom* argv) { command(p->owner, s, argc, argv); }

// ---- DSP --------------------------------------------------------------------------------------
bool right_connected(t_d50rev* x) {
    if (!x->canvas) return true;
    t_linetraverser t;
    linetraverser_start(&t, x->canvas);
    while (linetraverser_next(&t))
        if (t.tr_ob2 == &x->obj && t.tr_inno == 1) return true;
    return false;
}

t_int* d50rev_perform(t_int* w) {
    t_d50rev* x = reinterpret_cast<t_d50rev*>(w[1]);
    const t_sample* inl = reinterpret_cast<t_sample*>(w[2]);
    const t_sample* inr = x->mono ? inl : reinterpret_cast<t_sample*>(w[3]);
    t_sample* outl = reinterpret_cast<t_sample*>(w[4]);
    t_sample* outr = reinterpret_cast<t_sample*>(w[5]);
    const int n = int(w[6]);
    State& S = *x->s;
    float* l = x->tmp->data();
    float* r = l + n;
    for (int i = 0; i < n; ++i) { l[i] = inl[i]; r[i] = inr[i]; }

    // the send down to 32 kHz
    for (int i = 0; i < n; ++i) {
        const float m = 0.5f * (l[i] + r[i]);
        S.down.push(&m, [&](const float* y) { S.send32.push_back(y[0]); });
    }
    // the reverb at 32 kHz, up to the host rate until this block is full
    const bool reverse = x->v[kType] == 26 || x->v[kType] == 27;
    while (int(S.wetL.size()) < n) {
        float in = 0.f;
        if (!S.send32.empty()) { in = S.send32.front(); S.send32.pop_front(); }
        if (reverse) {
            const float a = std::fabs(in);
            S.follow = a > S.follow ? a : S.follow * 0.99896f;
            if (S.follow > 1e-4f) {
                if (S.quiet > int(0.1f * kRate)) S.rev.note_activity();   // back after silence: again
                S.quiet = 0;
            } else {
                ++S.quiet;
            }
        }
        float wl, wr;
        S.rev.process(in, 0.f, 0.f, wl, wr);
        const float y[2] = {wl, wr};
        S.up.push(y, [&](const float* o) { S.wetL.push_back(o[0]); S.wetR.push_back(o[1]); });
    }
    // the D-50's balance: below 50 the wet rises, above 50 the dry falls; then the level
    const float b = x->v[kBalance] / 100.f;
    const float dry = b > 0.5f ? 2.f * (1.f - b) : 1.f;
    const float wet = b < 0.5f ? 2.f * b : 1.f;
    const float g = x->v[kLevel] / 100.f;
    for (int i = 0; i < n; ++i) {
        outl[i] = g * (dry * l[i] + wet * S.wetL.front());
        outr[i] = g * (dry * r[i] + wet * S.wetR.front());
        S.wetL.pop_front();
        S.wetR.pop_front();
    }
    while (S.send32.size() > 256) S.send32.pop_front();   // never more than a few samples wait
    return w + 7;
}

void d50rev_dsp(t_d50rev* x, t_signal** sp) {
    const double sr = sp[0]->s_sr;
    const int n = sp[0]->s_n;
    if (sr != x->sr) {
        x->sr = sr;
        x->s->down.configure(sr, kRate);
        x->s->up.configure(kRate, sr);
        x->s->send32.clear();
        x->s->wetL.clear();
        x->s->wetR.clear();
    }
    x->tmp->assign(size_t(2 * n), 0.f);
    x->mono = !right_connected(x);
    dsp_add(d50rev_perform, 6, x, sp[0]->s_vec, sp[1]->s_vec, sp[2]->s_vec, sp[3]->s_vec, t_int(n));
}

// ---- lifetime -----------------------------------------------------------------------------------
void* d50rev_new(t_symbol*, int argc, t_atom* argv) {
    t_d50rev* x = reinterpret_cast<t_d50rev*>(pd_new(d50rev_class));
    x->f = 0;
    x->canvas = canvas_getcurrent();
    x->s = new State();
    x->tmp = new std::vector<float>();
    x->sr = 0;
    x->insert = false;
    x->mono = false;
    for (int i = 0; i < kControls; ++i) x->v[i] = kTable[i].send_default;
    for (int i = 0; i < argc; ++i)
        if (argv[i].a_type == A_SYMBOL) {
            t_symbol* s = argv[i].a_w.w_symbol;
            if (s == gensym("insert")) x->insert = true;
            else if (s == gensym("send")) x->insert = false;
            else pd_error(x, "d50rev~: unknown argument %s (send, insert)", s->s_name);
        }
    set_defaults(x);
    configure_reverb(x);
    inlet_new(&x->obj, &x->obj.ob_pd, &s_signal, &s_signal);
    x->proxy.pd = d50rev_proxy_class;
    x->proxy.owner = x;
    inlet_new(&x->obj, &x->proxy.pd, nullptr, nullptr);
    outlet_new(&x->obj, &s_signal);
    outlet_new(&x->obj, &s_signal);
    x->out = outlet_new(&x->obj, nullptr);
    return x;
}

void d50rev_free(t_d50rev* x) {
    delete x->s;
    delete x->tmp;
}

}  // namespace

extern "C" {
#if defined(_WIN32)
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
void d50rev_tilde_setup(void) {
    d50rev_class = class_new(gensym("d50rev~"), reinterpret_cast<t_newmethod>(d50rev_new),
                             reinterpret_cast<t_method>(d50rev_free), sizeof(t_d50rev), CLASS_DEFAULT,
                             A_GIMME, 0);
    CLASS_MAINSIGNALIN(d50rev_class, t_d50rev, f);
    class_addanything(d50rev_class, reinterpret_cast<t_method>(command));
    class_addmethod(d50rev_class, reinterpret_cast<t_method>(d50rev_dsp), gensym("dsp"), A_CANT, 0);
    d50rev_proxy_class = class_new(gensym("d50rev~ messages"), nullptr, nullptr, sizeof(t_proxy),
                                   CLASS_PD | CLASS_NOINLET, A_NULL);
    class_addanything(d50rev_proxy_class, reinterpret_cast<t_method>(proxy_anything));
}
}
