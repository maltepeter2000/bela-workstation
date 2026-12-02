#include "eps_envtpl.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>

namespace eps {

namespace {

// A template as the ROM stores it: 22 bytes in the order of an envelope in an instrument file
// (there one byte per 16-bit word): type, level 0 soft / hard, 4 x (time, level soft / hard),
// time 5, velocity switch, release level (signed), time 6, attack velocity, keyboard scaling, mode.
Envelope decode22(const uint8_t *b) {
    Envelope e;
    int k = 0;
    e.type = b[k++];
    e.softLevel[0] = b[k++];
    e.hardLevel[0] = b[k++];
    for (int i = 1; i <= 4; ++i) {
        e.time[i] = b[k++];
        e.softLevel[i] = b[k++];
        e.hardLevel[i] = b[k++];
    }
    e.time[5] = b[k++];
    e.velocitySwitch = b[k++];
    e.level5 = int(int8_t(b[k++]));
    e.time[6] = b[k++];
    e.time1VelSens = b[k++];
    e.kbTimeScaling = b[k++];
    e.mode = b[k++];
    return e;
}

uint32_t be32(const uint8_t *p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

std::string trim(std::string s) {
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

// soft levels, hard levels (L0-L4), times T1-T6, release level, mode (0 normal, 1 cycle,
// 2 repeat), attack velocity
Envelope mk(std::initializer_list<int> soft, std::initializer_list<int> hard, std::initializer_list<int> times,
            int level5, int mode, int attackVel = 0) {
    Envelope e;
    int i = 0;
    for (int v : soft) e.softLevel[i++] = v;
    i = 0;
    for (int v : hard) e.hardLevel[i++] = v;
    i = 1;
    for (int v : times) e.time[i++] = v;
    e.level5 = level5;
    e.mode = mode;
    e.velocitySwitch = 1;
    e.time1VelSens = attackVel;
    return e;
}

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u + 0x9e3779b9u) { if (!s) s = 1; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int in(int lo, int hi) { return lo + int(next() % uint32_t(hi - lo + 1)); }
};

} // namespace

std::vector<EnvTemplate> romEnvTemplates(const std::vector<uint8_t> &rom) {
    std::vector<EnvTemplate> out;
    static const char kFirst[] = "CURRENT VALUE";
    const size_t W = 13;                                  // names of 13 characters
    auto it = std::search(rom.begin(), rom.end(), kFirst, kFirst + W);
    if (it == rom.end()) return out;
    size_t p = size_t(it - rom.begin()) + W;
    std::vector<std::string> names;
    while (p + W <= rom.size()) {
        std::string n(reinterpret_cast<const char *>(&rom[p]), W);
        bool text = true;
        for (char ch : n) if (ch < 32 || ch > 126) text = false;
        if (!text) break;
        n = trim(n);
        p += W;
        if (n == "SAVED") break;
        names.push_back(n);
        if (names.size() > 32) return out;
    }
    if (names.empty()) return out;
    // the table of pointers to the templates (big-endian longs) shortly after the names; the
    // ROM's base address follows from the first one, every template starts with its number
    for (size_t q = p; q + 4 * names.size() <= rom.size() && q < p + 64; q += 2) {
        const uint32_t base = be32(&rom[q]) & ~uint32_t(rom.size() - 1);
        bool ok = true;
        for (size_t k = 0; k < names.size() && ok; ++k) {
            const uint32_t a = be32(&rom[q + 4 * k]);
            ok = a >= base && a - base + 22 <= rom.size() && rom[a - base] == k + 1;
        }
        if (!ok) continue;
        for (size_t k = 0; k < names.size(); ++k) {
            EnvTemplate t;
            t.name = names[k];
            t.env = decode22(&rom[be32(&rom[q + 4 * k]) - base]);
            out.push_back(t);
        }
        return out;
    }
    return out;
}

const std::vector<EnvTemplate> &ownEnvTemplates() {
    static const std::vector<EnvTemplate> kOwn = [] {
        std::vector<EnvTemplate> v;
        auto add = [&](const char *n, Envelope e) { EnvTemplate t; t.name = n; t.env = e; v.push_back(t); };
        // closes within 150-300 ms, harder notes open further (a filter / transwave pluck)
        add("PLUCK FILTER", mk({0, 75, 12, 4, 0}, {0, 127, 25, 8, 0}, {0, 14, 22, 30, 5, 0}, -127, 0));
        // two attacks
        add("DOUBLE HIT", mk({0, 100, 15, 90, 50}, {0, 127, 20, 115, 65}, {0, 12, 4, 25, 20, 0}, -127, 0));
        // up slowly, a dip, up again
        add("SWELL DIP", mk({0, 95, 40, 85, 70}, {0, 120, 50, 110, 90}, {55, 20, 45, 50, 50, 30}, -127, 0));
        // silent for about a second, then up
        add("DELAY SWELL", mk({0, 0, 100, 90, 90}, {0, 0, 127, 110, 110}, {45, 55, 30, 30, 50, 30}, -127, 0));
        // up over 4 s, then cut (once through, whatever the key does)
        add("REVERSE", mk({0, 110, 0, 0, 0}, {0, 127, 0, 0, 0}, {62, 0, 0, 0, 0, 0}, -127, 1));
        // on, off, repeating while the key is held (about 4 per second)
        add("STEP GATE", mk({100, 100, 100, 0, 0}, {127, 127, 127, 0, 0}, {0, 18, 0, 18, 3, 0}, -127, 2));
        // a triangle, the second half slower and lower, repeating
        add("WOBBLE", mk({0, 100, 0, 70, 0}, {0, 127, 0, 90, 0}, {15, 15, 25, 25, 20, 0}, -127, 2));
        // up, down, up, down, repeating (the transwave demo TW MORPH LP)
        add("TW CYCLE", mk({0, 127, 15, 95, 35}, {0, 127, 15, 95, 35}, {10, 35, 28, 45, 45, 30}, -35, 2));
        static const char *const kRnd[4] = {"RND SOFT", "RND FAST", "RND REPEAT", "RND DRIFT"};
        for (int k = 0; k < 4; ++k) {
            EnvTemplate t;
            t.name = kRnd[k];
            t.random = k;
            v.push_back(t);
        }
        return v;
    }();
    return kOwn;
}

Envelope randomEnvelope(int kind, uint32_t seed) {
    Rng r(seed);
    Envelope e;
    // times and levels by kind: {time lo, hi}, {level lo, hi}
    int tlo = 30, thi = 65, llo = 20, lhi = 127, mode = 0;
    switch (kind) {
        case 1: tlo = 0; thi = 25; llo = 0; lhi = 127; break;          // FAST
        case 2: tlo = 5; thi = 30; llo = 0; lhi = 127; mode = 2; break;  // REPEAT
        case 3: tlo = 45; thi = 70; llo = 40; lhi = 110; mode = 2; break; // DRIFT
        default: break;                                                 // SOFT
    }
    for (int i = 0; i <= 4; ++i) {
        e.hardLevel[i] = r.in(llo, lhi);
        e.softLevel[i] = e.hardLevel[i] * r.in(60, 100) / 100;          // softer when played soft
    }
    if (kind == 0 || kind == 1) e.softLevel[0] = e.hardLevel[0] = r.in(0, 3) ? 0 : e.hardLevel[0];   // mostly from 0
    for (int i = 1; i <= 4; ++i) e.time[i] = r.in(tlo, thi);
    e.time[5] = kind == 1 ? r.in(0, 20) : r.in(20, 55);
    e.time[6] = r.in(0, 30);
    e.level5 = -127;
    e.mode = mode;
    e.velocitySwitch = 1;
    return e;
}

Envelope envFromTemplate(const EnvTemplate &t, uint32_t seed) {
    return t.random >= 0 ? randomEnvelope(t.random, seed) : t.env;
}

} // namespace eps
