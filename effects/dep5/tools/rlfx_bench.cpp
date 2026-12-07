// SPDX-License-Identifier: GPL-3.0-or-later
// rlfx_bench: how much of one core dep5~ and re3~ take, without Pd. Run it on the Bela Gem with the ROMs:
//
//   ./rlfx-bench <rom folder> [seconds]      (make bench-gem in effects/dep5: ../../build/bela-gem/rlfx-bench)
//
// For each unit whose ROM is in the folder: the boot time, then <seconds> (default 10) of audio at 44.1 kHz in
// blocks of 64: noise bursts every 2 s (a send of a clap, as in the help patches) through the effect. The share of
// one core is what the worker thread of the Pd object needs on its own core.
#include "dep5_unit.h"
#include "re3_unit.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

double secs(Clock::time_point a) { return std::chrono::duration<double>(Clock::now() - a).count(); }

template <class U> void bench(const char* name, const std::string& dir, double seconds) {
    const float sr = 44100.f;
    const int n = 64;
    std::string err;
    auto t0 = Clock::now();
    auto u = U::boot(dir, sr, err);
    if (!u) {
        std::printf("%s: %s\n", name, err.c_str());
        return;
    }
    std::printf("%s: boot %.2f s\n", name, secs(t0));
    std::vector<float> l(n), r(n), ol(n), orr(n);
    uint32_t seed = 1;
    const long blocks = long(seconds * sr / n);
    double worst = 0;
    t0 = Clock::now();
    for (long b = 0; b < blocks; ++b) {
        const long pos = b * n % long(2 * sr);
        for (int i = 0; i < n; ++i) {
            seed = seed * 1664525u + 1013904223u;
            const float env = pos + i < 4410 ? 0.5f * (1.f - float(pos + i) / 4410.f) : 0.f;
            l[i] = r[i] = env * (float(int32_t(seed)) / 2147483648.f);
        }
        const auto tb = Clock::now();
        u->process(l.data(), r.data(), ol.data(), orr.data(), n);
        const double s = secs(tb);
        if (s > worst) worst = s;
    }
    const double total = secs(t0);
    std::printf("%s: %.1f s of audio in %.2f s = %.0f %% of a core; worst block %.0f %% of its time\n", name, seconds,
                total, 100.0 * total / seconds, 100.0 * worst / (n / sr));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: %s <rom folder> [seconds]\n", argv[0]);
        return 1;
    }
    const double seconds = argc > 2 ? std::atof(argv[2]) : 10.0;
    bench<dep5::Unit>("dep5", argv[1], seconds);
    bench<re3::Unit>("re3", argv[1], seconds);
    return 0;
}
