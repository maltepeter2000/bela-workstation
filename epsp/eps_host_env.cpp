// eps_host_env — ENV TYPE and ENV SCALE of the LCXL3 surface: one encoder morphs an envelope
// through forms, a second one sets the time of the form. Written into the EPS envelope
// parameters: the instrument stays an EPS one.
//
// TYPE (Peter, 2026-12-22: as poly800's env1-3, plus complex forms): a position 0..127 on a line
// of forms, each parameter blended between two neighbours (levels soft and hard, times, the
// release level); around every form a short plateau, so the form itself is easy to find. 0 is
// a plain gate (alone, no blend), then the simple forms from a short pluck to a long pad, then
// the complex ones from eps~'s templates (two hits, dips, delays, reverse, repeating). The mode
// (normal / cycle / repeat) changes half way. One detent is one step; below 0: EIGENE, the
// envelope as edited (not touched). SCALE: the form's times by 2^(s/6), -24..+24 (1/16 .. 16
// times); on EIGENE it scales the envelope's own times step by step.
#include "eps_host.h"
#include "eps_envtpl.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace eps {

namespace {

struct Form { int pos; const char *name; int hard[5]; int soft[5]; int time[6]; int level5, mode; };
// hard / soft levels L0-L4 (soft {-1}: 3/4 of hard), times T1-T6 (0..99 panel), release level,
// mode 0 normal 1 cycle 2 repeat. Forms named like eps~'s own templates take those.
const std::vector<Form> &forms() {
    static const std::vector<Form> k = [] {
        std::vector<Form> v = {
            {0, "GATE", {0, 127, 127, 127, 127}, {-1}, {0, 0, 0, 0, 2, 0}, -127, 0},
            {1, "SHORT PLUCK", {0, 127, 0, 0, 0}, {-1}, {0, 6, 0, 0, 4, 0}, -127, 0},
            {12, "PLUCK", {0, 127, 0, 0, 0}, {-1}, {0, 30, 0, 0, 20, 0}, -127, 0},
            {22, "PLUCK FILTER", {}, {}, {}, 0, 0},
            {32, "PIANO", {0, 127, 90, 60, 0}, {-1}, {0, 20, 45, 60, 25, 0}, -127, 0},
            {42, "LONG RELEASE", {0, 127, 100, 100, 100}, {-1}, {3, 30, 0, 0, 55, 0}, -127, 0},
            {52, "SWELL", {0, 127, 127, 127, 127}, {-1}, {50, 0, 0, 0, 30, 0}, -127, 0},
            {60, "PAD", {0, 127, 110, 110, 110}, {-1}, {40, 30, 0, 0, 45, 0}, -127, 0},
            {68, "LONG PAD", {0, 127, 120, 120, 120}, {-1}, {70, 40, 0, 0, 65, 0}, -127, 0},
            {76, "DOUBLE HIT", {}, {}, {}, 0, 0},
            {84, "SWELL DIP", {}, {}, {}, 0, 0},
            {92, "DELAY SWELL", {}, {}, {}, 0, 0},
            {99, "REVERSE", {}, {}, {}, 0, 0},
            {106, "STEP GATE", {}, {}, {}, 0, 0},
            {113, "WOBBLE", {}, {}, {}, 0, 0},
            {120, "TW CYCLE", {}, {}, {}, 0, 0},
            {127, "REPEAT RAMP", {0, 127, 0, 0, 0}, {-1}, {0, 40, 0, 0, 10, 0}, -127, 2},
        };
        for (Form &f : v) {
            bool found = false;
            for (const EnvTemplate &t : ownEnvTemplates())
                if (t.random < 0 && t.name == f.name) {
                    std::copy(t.env.hardLevel, t.env.hardLevel + 5, f.hard);
                    std::copy(t.env.softLevel, t.env.softLevel + 5, f.soft);
                    for (int i = 0; i < 6; ++i) f.time[i] = t.env.time[i + 1];
                    f.level5 = t.env.level5;
                    f.mode = t.env.mode;
                    found = true;
                }
            if (!found && f.soft[0] < 0)
                for (int i = 0; i < 5; ++i) f.soft[i] = f.hard[i] * 3 / 4;
        }
        return v;
    }();
    return k;
}
constexpr double kPlateau = 1.5;                     // positions either side of a form

// a panel time (0..99) scaled by f: the panel value whose time is nearest
int scaleTime(int v, double f) {
    if (v <= 0 && f >= 1.0) return v;
    const double s = envelopeSeconds(v) * f;
    int best = 0;
    double bd = 1e30;
    for (int p = 0; p <= 99; ++p) {
        const double d = std::fabs(std::log((envelopeSeconds(p) + 1e-4) / (s + 1e-4)));
        if (d < bd) { bd = d; best = p; }
    }
    return best;
}

// the two forms around position pos and how far between them (0..1), as poly800's morph
void between(int pos, int &a, int &b, double &t) {
    const auto &F = forms();
    if (pos <= 0) { a = b = 0; t = 0; return; }      // the gate alone
    a = 1;
    while (a + 1 < int(F.size()) - 1 && pos > F[size_t(a + 1)].pos) ++a;
    b = std::min(a + 1, int(F.size()) - 1);
    const double x0 = F[size_t(a)].pos, x1 = F[size_t(b)].pos;
    const double lo = a == 1 ? x0 : x0 + kPlateau, hi = b == int(F.size()) - 1 ? x1 : x1 - kPlateau;
    t = pos <= lo ? 0.0 : pos >= hi ? 1.0 : (pos - lo) / (hi - lo);
}

const char *const kH[5] = {"e_l0h", "e_l1h", "e_l2h", "e_l3h", "e_l4h"};
const char *const kS[5] = {"e_l0s", "e_l1s", "e_l2s", "e_l3s", "e_l4s"};
const char *const kT[6] = {"e_t1", "e_t2", "e_t3", "e_t4", "e_t5", "e_t6"};

}  // namespace

int Host::envFormCount() { return int(forms().size()); }

// Write position pos (0..127) with scale s into envelope env (0-2).
void Host::envWrite(int env, int pos, int s) {
    const auto &F = forms();
    int a, b;
    double t;
    between(pos, a, b, t);
    const Form &A = F[size_t(a)], &B = F[size_t(b)];
    const double f = std::pow(2.0, s / 6.0);
    auto mix = [t](int x, int y) { return int(std::lround(x + (y - x) * t)); };
    const int was = editor_.env;
    editor_.env = env;
    for (int i = 0; i < 5; ++i) {
        set(kH[i], mix(A.hard[i], B.hard[i]));
        set(kS[i], mix(A.soft[i], B.soft[i]));
    }
    for (int i = 0; i < 6; ++i) set(kT[i], scaleTime(mix(A.time[i], B.time[i]), f));
    set("e_l5", mix(A.level5, B.level5));
    set("e_mode", t >= 0.5 ? B.mode : A.mode);
    editor_.env = was;
}

std::string Host::envType(int env, int d, std::string &name) {
    int &p = envPos_[env];                           // -1: EIGENE
    const int by = std::abs(d) >= 3 ? 2 : 1;         // (tamed) one detent one step; turned fast two
    p = std::clamp(p + (d > 0 ? by : -by), -1, 127);
    name = "ENV" + std::to_string(env + 1) + " TYPE";
    if (p < 0) return "EIGENE";
    envWrite(env, p, envScale_[env]);
    int a, b;
    double t;
    between(p, a, b, t);
    const auto &F = forms();
    if (t <= 0.0) return F[size_t(a)].name;
    if (t >= 1.0) return F[size_t(b)].name;
    return std::string(F[size_t(a)].name).substr(0, 7) + ">" + std::string(F[size_t(b)].name).substr(0, 7);
}

std::string Host::envScaleStep(int env, int d, std::string &name) {
    name = "ENV" + std::to_string(env + 1) + " SCALE";
    const int step = d > 0 ? 1 : -1;
    int &s = envScale_[env];
    s = std::clamp(s + step, -24, 24);
    if (envPos_[env] >= 0) envWrite(env, envPos_[env], s);
    else {                                           // EIGENE: its own times, one step
        const int was = editor_.env;
        editor_.env = env;
        const double f = std::pow(2.0, step / 6.0);
        for (const char *t : kT) set(t, scaleTime(get(t), f));
        editor_.env = was;
    }
    char b[16];
    std::snprintf(b, sizeof b, "X %.2f", std::pow(2.0, s / 6.0));
    return b;
}

}  // namespace eps
