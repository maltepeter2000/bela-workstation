// eps_host_env — ENV TYPE and ENV SCALE of the LCXL3 surface (Peter, 2026-12-19 / 21): one
// encoder morphs an envelope through forms from simple to repeating, a second one sets the
// time of the form. Written into the EPS envelope parameters: the instrument stays an EPS one.
//
// TYPE: the forms below in this order, 8 steps between two of them (levels and times blended;
// turned fast a whole form per detent);
// the mode (normal / cycle / repeat) is the form's on the way to the next. Past the last one:
// EIGENE, the envelope as edited (not touched). SCALE: the form's times by 2^(s/6), -24..+24
// (1/16 .. 16 times); on EIGENE it scales the envelope's own times step by step.
#include "eps_host.h"
#include "eps_envtpl.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace eps {

namespace {

struct Form { const char *name; int hard[5]; int time[6]; int level5, mode; };
// hard levels L0-L4, times T1-T6 (0..99 panel), release level, mode 0 normal 1 cycle 2 repeat;
// soft levels are 3/4 of hard. Forms named like eps~'s own templates take those.
const std::vector<Form> &forms() {
    static const std::vector<Form> k = [] {
        std::vector<Form> v = {
            {"GATE", {0, 127, 127, 127, 127}, {0, 0, 0, 0, 2, 0}, -127, 0},
            {"SHORT BLIP", {0, 127, 0, 0, 0}, {0, 8, 0, 0, 2, 0}, -127, 0},
            {"DECAY", {0, 127, 60, 20, 0}, {0, 25, 35, 45, 10, 0}, -127, 0},
            {"PERCUSSION", {0, 127, 40, 10, 0}, {0, 12, 22, 30, 8, 0}, -127, 0},
            {"PLUCK FILTER", {}, {}, 0, 0},
            {"ATTACK/DECAY", {0, 127, 0, 0, 0}, {20, 40, 0, 0, 10, 0}, -127, 0},
            {"PIANO DECAY", {0, 127, 90, 60, 0}, {0, 20, 45, 60, 20, 0}, -127, 0},
            {"DOUBLE HIT", {}, {}, 0, 0},
            {"BRASS", {0, 127, 100, 100, 100}, {18, 15, 10, 0, 20, 0}, -127, 0},
            {"LONG RELEASE", {0, 127, 127, 127, 127}, {0, 0, 0, 0, 55, 0}, -127, 0},
            {"SWELL", {0, 127, 127, 127, 127}, {50, 0, 0, 0, 30, 0}, -127, 0},
            {"SWELL DIP", {}, {}, 0, 0},
            {"DELAY SWELL", {}, {}, 0, 0},
            {"REVERSE", {}, {}, 0, 0},
            {"PAD", {0, 127, 110, 110, 110}, {40, 30, 0, 0, 45, 0}, -127, 0},
            {"SLOW STRING", {0, 127, 115, 115, 115}, {55, 35, 0, 0, 50, 0}, -127, 0},
            {"LONG PAD", {0, 127, 120, 120, 120}, {70, 40, 0, 0, 65, 0}, -127, 0},
            {"REVERB", {0, 127, 60, 30, 0}, {0, 20, 50, 70, 60, 0}, -127, 0},
            {"STEP GATE", {}, {}, 0, 0},
            {"WOBBLE", {}, {}, 0, 0},
            {"REPEAT TRIANG", {0, 127, 0, 0, 0}, {30, 30, 0, 0, 10, 0}, -127, 2},
            {"REPEAT RAMP", {0, 127, 0, 0, 0}, {0, 40, 0, 0, 10, 0}, -127, 2},
            {"TW CYCLE", {}, {}, 0, 0},
        };
        for (Form &f : v)                            // eps~'s own templates of the same name
            for (const EnvTemplate &t : ownEnvTemplates())
                if (t.random < 0 && t.name == f.name) {
                    std::copy(t.env.hardLevel, t.env.hardLevel + 5, f.hard);
                    for (int i = 0; i < 6; ++i) f.time[i] = t.env.time[i + 1];
                    f.level5 = t.env.level5;
                    f.mode = t.env.mode;
                }
        return v;
    }();
    return k;
}
constexpr int kSteps = 8;                            // encoder steps between two forms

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

const char *const kH[5] = {"e_l0h", "e_l1h", "e_l2h", "e_l3h", "e_l4h"};
const char *const kS[5] = {"e_l0s", "e_l1s", "e_l2s", "e_l3s", "e_l4s"};
const char *const kT[6] = {"e_t1", "e_t2", "e_t3", "e_t4", "e_t5", "e_t6"};

}  // namespace

int Host::envFormCount() { return int(forms().size()); }

// Write position pos (0 .. (n-1)*kSteps) with scale s into envelope env (0-2).
void Host::envWrite(int env, int pos, int s) {
    const auto &F = forms();
    const int a = std::clamp(pos / kSteps, 0, int(F.size()) - 1), b = std::min(a + 1, int(F.size()) - 1);
    const double t = double(pos - a * kSteps) / kSteps;
    const double f = std::pow(2.0, s / 6.0);
    const int was = editor_.env;
    editor_.env = env;
    for (int i = 0; i < 5; ++i) {
        const int h = int(std::lround(F[a].hard[i] + (F[b].hard[i] - F[a].hard[i]) * t));
        set(kH[i], h);
        set(kS[i], h * 3 / 4);
    }
    for (int i = 0; i < 6; ++i)
        set(kT[i], scaleTime(int(std::lround(F[a].time[i] + (F[b].time[i] - F[a].time[i]) * t)), f));
    set("e_l5", F[a].level5);
    set("e_mode", t > 0.999 ? F[b].mode : F[a].mode);
    editor_.env = was;
}

std::string Host::envType(int env, int d, std::string &name) {
    const int end = (envFormCount() - 1) * kSteps + 1;   // = EIGENE
    int &p = envPos_[env];
    if (p < 0) p = end;
    // turned fast: a whole form per detent
    const int by = std::abs(d) >= 6 ? kSteps : std::abs(d) >= 3 ? 2 : 1;
    p = std::clamp(p + (d > 0 ? by : -by), 0, end);
    name = "ENV" + std::to_string(env + 1) + " TYPE";
    if (p == end) return "EIGENE";
    envWrite(env, p, envScale_[env]);
    const auto &F = forms();
    const int a = p / kSteps, r = p % kSteps;
    if (!r) return F[size_t(a)].name;
    return std::string(F[size_t(a)].name).substr(0, 8) + ">" + std::to_string(r * 100 / kSteps) + "%";
}

std::string Host::envScaleStep(int env, int d, std::string &name) {
    name = "ENV" + std::to_string(env + 1) + " SCALE";
    const int step = d > 0 ? 1 : -1;
    const int end = (envFormCount() - 1) * kSteps + 1;
    int &s = envScale_[env];
    s = std::clamp(s + step, -24, 24);
    if (envPos_[env] >= 0 && envPos_[env] < end) envWrite(env, envPos_[env], s);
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
