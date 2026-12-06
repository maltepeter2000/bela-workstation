// Build: g++ -std=c++17 -O2 -I../pd/engine -I../third_party/musashi tests/fxanalyze.cpp ../pd/engine/eps_fx.cpp
//        ../pd/engine/es5510.cpp <musashi objects> (see the test target in pd/Makefile)
// fxanalyze ROM OS [effect.efe ...]: what the buses of each EPS-16 PLUS effect do.
// For the ROM effects and every effect file given (the ESP model of eps~, ROM and OS of the user)
// and measurements per input bus (FX1 = SER0, FX2 = SER2, DRY = SER3, AUX = SER1 as an input):
// level, direct part, decay time, discrete echoes, time variance (modulation), nonlinearity.
// Output: one TSV line per effect on stdout, details on stderr.
#include "../pd/engine/eps_fx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <vector>

static std::vector<uint8_t> loadFile(const char *f) {
    std::ifstream s(f, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(s)), {});
}

struct Source { std::string name, origin; std::vector<uint8_t> block; };

static const char *kBus[4] = {"FX1", "FX2", "DRY", "AUX"};

// one run: fresh load, input function per frame for one bus, output L/R
struct Run { std::vector<float> l, r; };

static bool runFx(const std::vector<uint8_t> &rom, const std::vector<uint8_t> &os, const Source &src, int bus,
                  double seconds, const std::function<float(int, double)> &in, Run &out, double &rate,
                  std::vector<eps::FxMachine::Param> *params = nullptr) {
    static eps::FxMachine *fx = nullptr;
    if (!fx) fx = new eps::FxMachine;
    std::string err;
    static bool sys = false;
    if (!sys) {
        if (!fx->setSystem(rom, os, err)) { fprintf(stderr, "system: %s\n", err.c_str()); return false; }
        sys = true;
    }
    if (!fx->load(src.block.data(), src.block.size(), err)) { fprintf(stderr, "%s: %s\n", src.name.c_str(), err.c_str()); return false; }
    if (params) *params = fx->params();
    rate = fx->rate();
    const int n = int(seconds * rate), tickEvery = std::max(1, int(rate / 77));
    for (int k = 0; k < 12; ++k) fx->tick();                  // settle (fade-in of the output)
    // let the fade-in finish: 0.3 s of silence
    const int pre = int(0.3 * rate);
    int16_t zero[6] = {};
    for (int f = 0; f < pre; ++f) { if (f % tickEvery == 0) fx->tick(); int16_t a, b; fx->frame(zero, a, b); }
    eps::ES5510 &esp = fx->esp();
    out.l.assign(n, 0); out.r.assign(n, 0);
    for (int f = 0; f < n; ++f) {
        if (f % tickEvery == 0) fx->tick();
        const float v = in(f, rate);
        const int16_t s = int16_t(std::clamp(v, -32767.f, 32767.f));
        int16_t x[6] = {};
        if (bus < 3) { x[2 * bus] = s; x[2 * bus + 1] = s; }
        else { esp.setSerial(2, s); esp.setSerial(3, s); }   // X: SER1 as an input (before the program writes it)
        int16_t l, r;
        if (bus == 3) {   // frame() would not set SER1: do it by hand
            esp.setSerial(0, 0); esp.setSerial(1, 0); esp.setSerial(4, 0); esp.setSerial(5, 0); esp.setSerial(6, 0); esp.setSerial(7, 0);
            esp.runFrame(); l = esp.serial(2); r = esp.serial(3);
        } else fx->frame(x, l, r);
        out.l[f] = l; out.r[f] = r;
    }
    return true;
}

struct Features {
    double gain = 0;      // output energy / input energy (dB)
    double direct = 0;    // share of the output energy in the first 3 ms
    double wet = -200;    // energy after 5 ms against the first 3 ms (dB)
    double t30 = 0;       // s until the 10 ms envelope is 30 dB below its peak
    int echoes = 0;       // separate peaks after 25 ms
    double variance = 0;  // 1 - correlation of the early response at two start times
    double nonlin = 0;    // relative difference x vs 8x/8
    double stereo = 0;    // 1 - correlation L/R
};

static double energy(const std::vector<float> &v, int a, int b) {
    double e = 0;
    for (int i = std::max(0, a); i < std::min<int>(b, int(v.size())); ++i) e += double(v[i]) * v[i];
    return e;
}
static double corr(const float *a, const float *b, int n) {
    double ab = 0, aa = 0, bb = 0;
    for (int i = 0; i < n; ++i) { ab += double(a[i]) * b[i]; aa += double(a[i]) * a[i]; bb += double(b[i]) * b[i]; }
    return aa > 0 && bb > 0 ? ab / std::sqrt(aa * bb) : (aa == bb ? 1 : 0);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "fxanalyze ROM OS [effect.efe ...]\n"); return 1; }
    const auto rom = loadFile(argv[1]), os = loadFile(argv[2]);
    std::vector<Source> srcs;
    for (const auto &e : eps::findRomEffects(rom)) {
        Source s; s.name = e.name; s.origin = "ROM";
        s.block.assign(rom.begin() + e.offset, rom.begin() + e.offset + e.size);
        srcs.push_back(s);
    }
    for (int i = 3; i < argc; ++i) {
        auto d = loadFile(argv[i]);
        if (d.size() < 0x200 + 0x80 || d[0] != 0x0d || d[0x32] != 24) continue;
        Source s; s.origin = argv[i];
        std::string n = argv[i];
        n = n.substr(n.rfind('/') + 1);
        if (n.find(".[") != std::string::npos) n.resize(n.find(".["));
        s.name = n;
        s.block.assign(d.begin() + 0x200, d.end());
        srcs.push_back(s);
    }
    printf("name\torigin\trate\treads\tparams");
    for (auto b : kBus) printf("\t%s_gain\t%s_direct\t%s_wet\t%s_t30\t%s_echoes\t%s_var\t%s_nonlin\t%s_stereo", b, b, b, b, b, b, b, b);
    printf("\n");
    for (const Source &s : srcs) {
        double rate = 0;
        Features F[4];
        std::vector<eps::FxMachine::Param> params;
        bool ok = true;
        for (int bus = 0; bus < 4 && ok; ++bus) {
            // 1. impulse response, 4 s
            Run imp;
            ok = runFx(rom, os, s, bus, 4.0, [](int f, double r) { return f == int(0.02 * r) ? 16000.f : 0.f; }, imp, rate,
                       bus == 0 ? &params : nullptr);
            if (!ok) break;
            const int t0 = int(0.02 * rate), n = int(imp.l.size());
            std::vector<float> m(n);
            for (int i = 0; i < n; ++i) m[i] = 0.5f * (imp.l[i] + imp.r[i]);
            const double ein = 16000.0 * 16000.0;
            const double eall = energy(imp.l, t0, n) + energy(imp.r, t0, n);
            Features &x = F[bus];
            x.gain = eall > 0 ? 10 * std::log10(eall / 2 / ein) : -200;
            x.direct = eall > 0 ? (energy(imp.l, t0, t0 + int(0.003 * rate)) + energy(imp.r, t0, t0 + int(0.003 * rate))) / eall : 0;
            const int d5 = t0 + int(0.005 * rate);
            const double edir = energy(imp.l, t0, t0 + int(0.003 * rate)) + energy(imp.r, t0, t0 + int(0.003 * rate));
            const double etail = energy(imp.l, d5, n) + energy(imp.r, d5, n);
            x.wet = etail > 0 ? 10 * std::log10(etail / std::max(edir, 1.0)) : -200;
            // 10 ms envelope of the tail (after 5 ms)
            const int w = std::max(1, int(0.01 * rate));
            std::vector<double> env;
            for (int a = d5; a + w <= n; a += w) env.push_back(energy(imp.l, a, a + w) + energy(imp.r, a, a + w));
            double peak = 0; size_t ip = 0;
            for (size_t i = 0; i < env.size(); ++i) if (env[i] > peak) { peak = env[i]; ip = i; }
            size_t last = ip;
            for (size_t i = ip; i < env.size(); ++i) if (env[i] > peak * 1e-3) last = i;
            x.t30 = peak > 1.0 ? (last + 1) * 0.01 : 0;
            // echoes: 10 ms windows that stand 6 dB over both neighbours and > -30 dB of the tail peak
            for (size_t i = 1; i + 1 < env.size(); ++i)
                if (env[i] > peak * 1e-3 && env[i] > 4 * env[i - 1] && env[i] > 4 * env[i + 1]) ++x.echoes;
            x.stereo = 1 - corr(imp.l.data() + t0, imp.r.data() + t0, std::min(n - t0, int(0.5 * rate)));
            if (x.gain < -60) continue;
            // 2. time variance: the same impulse 0.537 s later, early 80 ms compared
            Run late;
            runFx(rom, os, s, bus, 1.5, [](int f, double r) { return f == int(0.557 * r) ? 16000.f : 0.f; }, late, rate);
            const int t1 = int(0.557 * rate), k = int(0.08 * rate);
            x.variance = 1 - corr(imp.l.data() + t0, late.l.data() + t1, k);
            // 3. nonlinearity: noise burst at two levels
            Run lo, hi;
            auto noise = [](float amp) {
                return [amp](int f, double r) {
                    if (f >= int(0.3 * r)) return 0.f;
                    uint32_t v = uint32_t(f) * 2654435761u; v ^= v >> 15; v *= 2246822519u; v ^= v >> 13;
                    return amp * (float(v & 0xffff) / 32768.f - 1.f);
                };
            };
            runFx(rom, os, s, bus, 0.6, noise(1500), lo, rate);
            runFx(rom, os, s, bus, 0.6, noise(12000), hi, rate);
            double d = 0, e = 0;
            for (size_t i = 0; i < lo.l.size(); ++i) { const double a = hi.l[i] / 8.0 - lo.l[i]; d += a * a; e += double(lo.l[i]) * lo.l[i]; }
            x.nonlin = e > 0 ? std::sqrt(d / e) : 0;
        }
        if (!ok) continue;
        std::string rd = "-";   // the serial ports read: needs a trace in ES5510 (not built in)
        std::string ps;
        for (const auto &p : params) { ps += (ps.empty() ? "" : "|") + p.name; if (!p.items.empty() && p.name.find("BUS") != std::string::npos) { ps += "["; for (auto &it : p.items) ps += it + "/"; ps += "]"; } }
        printf("%s\t%s\t%.0f\t%s\t%s", s.name.c_str(), s.origin.c_str(), rate, rd.c_str(), ps.c_str());
        for (auto &x : F) printf("\t%.1f\t%.2f\t%.1f\t%.2f\t%d\t%.3f\t%.3f\t%.2f", x.gain, x.direct, x.wet, x.t30, x.echoes, x.variance, x.nonlin, x.stereo);
        printf("\n");
        fflush(stdout);
        fprintf(stderr, "%-14s %s\n", s.name.c_str(), rd.c_str());
    }
    return 0;
}
