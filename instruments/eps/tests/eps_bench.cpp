// eps_bench: what the parts of eps cost, measured on the machine it runs on (Mac, Bela Gem).
// Step 0 of the native restructuring (project doc eps-native-plan.md): the numbers decide
// what goes on which core and what is worth optimising.
//
//   eps_bench [--image IMG --file NAME] [--rom ROM --os OS] [--fx K|all]
//             [--voices 1,4,8,16,20] [--block 64] [--sr 44100] [--seconds 5]
//
//   voices   eps::Sampler with N held notes of the instrument (--image/--file), per block
//   fx       eps::FxMachine with ROM effect K (--rom/--os; "all" = every ROM effect):
//            the ESP frames for one block at the effect's rate, and the 68000 real-time
//            routine (tick, 77 Hz) on its own
//
// Every line: microseconds per block (mean, 99th percentile, max) and the share of one core
// (mean / block period). Single-threaded, no Pd, no audio device: the engine alone.
#include "../pd/engine/eps_fx.h"
#include "../pd/engine/eps_loader.h"
#include "../pd/engine/eps_sampler.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;

struct Args {
    std::string image, file, rom, os, fx;
    std::vector<int> voices{1, 4, 8, 16, 20};
    int block = 64;
    float sr = 44100.f;
    double seconds = 5;
};

static std::vector<uint8_t> readFile(const std::string &p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static std::vector<int> intList(const char *s) {
    std::vector<int> v;
    for (const char *p = s; *p;) {
        v.push_back(atoi(p));
        while (*p && *p != ',') ++p;
        if (*p) ++p;
    }
    return v;
}

// Times (us) per block -> one result line.
static void report(const char *what, std::vector<double> &t, int block, float sr) {
    if (t.empty()) return;
    std::sort(t.begin(), t.end());
    double sum = 0;
    for (double x : t) sum += x;
    const double mean = sum / double(t.size());
    const double p99 = t[size_t(double(t.size() - 1) * 0.99)];
    const double period = 1e6 * block / sr;
    printf("%-34s %8.1f us  p99 %8.1f  max %8.1f   %5.1f %% of a core\n", what, mean, p99, t.back(),
           100.0 * mean / period);
}

static void benchVoices(const Args &a) {
    eps::Disk disk;
    std::string err;
    if (!disk.open(a.image, err)) { fprintf(stderr, "image: %s\n", err.c_str()); return; }
    const eps::DirEntry *target = nullptr;
    for (const auto &e : disk.files())
        if (e.path == a.file || e.name == a.file) target = &e;
    if (!target) { fprintf(stderr, "no file %s in the image\n", a.file.c_str()); return; }
    eps::Instrument inst;
    if (!disk.loadInstrument(*target, inst, err)) { fprintf(stderr, "%s\n", err.c_str()); return; }

    printf("\nvoices: %s, block %d at %.0f Hz (period %.1f us)\n", a.file.c_str(), a.block, a.sr,
           1e6 * a.block / a.sr);
    const int blocks = int(a.seconds * a.sr / a.block);
    std::vector<float> l(size_t(a.block)), r(size_t(a.block));
    for (int n : a.voices) {
        eps::Sampler::Settings set;
        set.sampleRate = a.sr;
        set.maxVoices = std::max(n, 20);
        eps::Sampler s(set);
        if (!s.load(inst, err)) { fprintf(stderr, "%s\n", err.c_str()); return; }
        for (int i = 0; i < n; ++i) s.noteOn(36 + (i * 7) % 48, 100);
        std::vector<double> t;
        t.reserve(size_t(blocks));
        int minActive = n;
        for (int b = 0; b < blocks; ++b) {
            if (b % 200 == 199) {                     // keep them sounding: retrigger
                for (int i = 0; i < n; ++i) s.noteOff(36 + (i * 7) % 48);
                for (int i = 0; i < n; ++i) s.noteOn(36 + (i * 7) % 48, 100);
            }
            auto t0 = Clock::now();
            s.process(l.data(), r.data(), a.block);
            t.push_back(std::chrono::duration<double, std::micro>(Clock::now() - t0).count());
            minActive = std::min(minActive, s.activeVoiceCount());
        }
        char what[64];
        snprintf(what, sizeof what, "  %2d voices (at least %d sounding)", n, minActive);
        report(what, t, a.block, a.sr);
    }
}

static void benchFx(const Args &a) {
    const auto rom = readFile(a.rom), os = readFile(a.os);
    eps::FxMachine m;
    std::string err;
    if (!m.setSystem(rom, os, err)) { fprintf(stderr, "ROM/OS: %s\n", err.c_str()); return; }
    const auto effects = eps::findRomEffects(rom);
    printf("\neffects (ROM, %zu found), block %d at %.0f Hz\n", effects.size(), a.block, a.sr);
    std::vector<size_t> which;
    if (a.fx == "all") for (size_t k = 0; k < effects.size(); ++k) which.push_back(k);
    else which.push_back(size_t(std::max(1, atoi(a.fx.c_str())) - 1));
    const int blocks = int(a.seconds * a.sr / a.block);
    for (size_t k : which) {
        if (k >= effects.size()) continue;
        const auto &e = effects[k];
        if (!m.load(rom.data() + e.offset, e.size, err)) {
            printf("  %2zu %-16s not loaded: %s\n", k + 1, e.name.c_str(), err.c_str());
            continue;
        }
        const double perBlock = m.rate() * a.block / a.sr;    // ESP frames per host block
        double acc = 0;
        int16_t in[6] = {}, ol = 0, orr = 0;
        uint32_t noise = 1;
        std::vector<double> t;
        t.reserve(size_t(blocks));
        for (int b = 0; b < blocks; ++b) {
            acc += perBlock;
            const int frames = int(acc);
            acc -= frames;
            auto t0 = Clock::now();
            for (int f = 0; f < frames; ++f) {
                noise = noise * 1664525u + 1013904223u;            // a signal, not silence
                in[0] = in[1] = int16_t(noise >> 20) - 2048;
                m.frame(in, ol, orr);
            }
            t.push_back(std::chrono::duration<double, std::micro>(Clock::now() - t0).count());
        }
        char what[64];
        snprintf(what, sizeof what, "  %2zu %-16s %3.0fk ESP", k + 1, e.name.c_str(), m.rate() / 1000);
        report(what, t, a.block, a.sr);
        // the 68000 real-time routine, 77 times a second: cost per call, then per block
        std::vector<double> tick;
        for (int i = 0; i < 400; ++i) {
            auto t0 = Clock::now();
            m.tick();
            tick.push_back(std::chrono::duration<double, std::micro>(Clock::now() - t0).count());
        }
        std::sort(tick.begin(), tick.end());
        double sum = 0;
        for (double x : tick) sum += x;
        const double perCall = sum / double(tick.size());
        printf("  %-32s %8.1f us per call (max %.1f), %5.2f %% of a core at 77 Hz\n", "     68000 tick",
               perCall, tick.back(), perCall * 77.0 / 1e4);
    }
}

int main(int argc, char **argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        std::string k = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : "";
        if (k == "--image") a.image = v, ++i;
        else if (k == "--file") a.file = v, ++i;
        else if (k == "--rom") a.rom = v, ++i;
        else if (k == "--os") a.os = v, ++i;
        else if (k == "--fx") a.fx = v, ++i;
        else if (k == "--voices") a.voices = intList(v), ++i;
        else if (k == "--block") a.block = atoi(v), ++i;
        else if (k == "--sr") a.sr = float(atof(v)), ++i;
        else if (k == "--seconds") a.seconds = atof(v), ++i;
        else {
            fprintf(stderr,
                    "usage: eps_bench [--image IMG --file NAME] [--rom ROM --os OS] [--fx K|all]\n"
                    "                 [--voices 1,4,8,16,20] [--block 64] [--sr 44100] [--seconds 5]\n");
            return 2;
        }
    }
    if (a.image.empty() && a.rom.empty()) {
        fprintf(stderr, "nothing to measure: give --image/--file and/or --rom/--os\n");
        return 2;
    }
    if (!a.image.empty()) benchVoices(a);
    if (!a.rom.empty()) {
        if (a.fx.empty()) a.fx = "all";
        benchFx(a);
    }
    return 0;
}
