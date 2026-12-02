// eps_envtpl: reading a template table (a made-up ROM with the layout of the EPS's), the own
// templates and the random ones.
#include "../pd/engine/eps_envtpl.h"

#include <cstdio>
#include <cstring>

using namespace eps;

static int failures = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } \
    } while (0)

static void put32(std::vector<uint8_t> &r, size_t at, uint32_t v) {
    for (int i = 0; i < 4; ++i) r[at + size_t(i)] = uint8_t(v >> (24 - 8 * i));
}

int main(int argc, char **argv) {
    // made-up ROM: names of 13 characters, CURRENT VALUE ... SAVED, two bytes, the pointers
    // (base 0xC00000), each template 22 bytes starting with its number
    std::vector<uint8_t> rom(0x20000, 0xff);
    const char *names[] = {"CURRENT VALUE", "ONE", "TWO", "SAVED"};
    size_t p = 0x1000;
    for (const char *n : names) {
        char b[14];
        std::snprintf(b, sizeof b, "%-13s", n);
        std::memcpy(&rom[p], b, 13);
        p += 13;
    }
    rom[p] = 0xff; rom[p + 1] = 0xff;
    const size_t table = p + 2, data = 0x2000;
    for (int k = 0; k < 2; ++k) {
        put32(rom, table + 4 * size_t(k), 0xC00000u + uint32_t(data + 22 * size_t(k)));
        uint8_t *t = &rom[data + 22 * size_t(k)];
        const uint8_t v[22] = {uint8_t(k + 1), 10, 20, 30, 40, 50, 31, 41, 51, 32, 42, 52, 33, 43, 53, 15, 1, uint8_t(-30), 25, 7, 64, uint8_t(k * 2)};
        std::memcpy(t, v, 22);
    }
    const std::vector<EnvTemplate> t = romEnvTemplates(rom);
    CHECK(t.size() == 2);
    if (t.size() == 2) {
        CHECK(t[0].name == "ONE" && t[1].name == "TWO");
        const Envelope &e = t[1].env;
        CHECK(e.type == 2 && e.softLevel[0] == 10 && e.hardLevel[0] == 20);
        CHECK(e.time[1] == 30 && e.softLevel[1] == 40 && e.hardLevel[1] == 50);
        CHECK(e.time[4] == 33 && e.softLevel[4] == 43 && e.hardLevel[4] == 53);
        CHECK(e.time[5] == 15 && e.velocitySwitch == 1 && e.level5 == -30 && e.time[6] == 25);
        CHECK(e.time1VelSens == 7 && e.kbTimeScaling == 64 && e.mode == 2);
    }
    CHECK(romEnvTemplates(std::vector<uint8_t>(1000, 0)).empty());

    // a real ROM, if given (local check only): 14 templates, FULL ON first
    if (argc > 1) {
        FILE *f = std::fopen(argv[1], "rb");
        if (f) {
            std::vector<uint8_t> r(0x20000);
            const size_t got = std::fread(r.data(), 1, r.size(), f);
            std::fclose(f);
            r.resize(got);
            const auto rt = romEnvTemplates(r);
            std::printf("ROM: %zu templates\n", rt.size());
            for (const auto &x : rt) std::printf("  %s mode %d\n", x.name.c_str(), x.env.mode);
            CHECK(rt.size() == 14 && rt[0].name == "FULL ON");
        }
    }

    // own ones: 8 shapes and 4 random kinds
    const auto &own = ownEnvTemplates();
    CHECK(own.size() == 12);
    for (const auto &o : own) {
        const Envelope e = envFromTemplate(o, 1);
        for (int i = 0; i <= 4; ++i) CHECK(e.softLevel[i] >= 0 && e.softLevel[i] <= 127 && e.hardLevel[i] >= 0 && e.hardLevel[i] <= 127);
        for (int i = 1; i <= 6; ++i) CHECK(e.time[i] >= 0 && e.time[i] <= 99);
        CHECK(e.mode >= 0 && e.mode <= 2);
    }
    // random: the same seed the same envelope, another seed another one; REPEAT and DRIFT repeat
    for (int k = 0; k < 4; ++k) {
        const Envelope a = randomEnvelope(k, 5), b = randomEnvelope(k, 5), c = randomEnvelope(k, 6);
        CHECK(std::memcmp(a.hardLevel, b.hardLevel, sizeof a.hardLevel) == 0 && std::memcmp(a.time, b.time, sizeof a.time) == 0);
        CHECK(std::memcmp(a.hardLevel, c.hardLevel, sizeof a.hardLevel) != 0 || std::memcmp(a.time, c.time, sizeof a.time) != 0);
        CHECK(a.mode == (k >= 2 ? 2 : 0));
        for (int i = 0; i <= 4; ++i) CHECK(a.softLevel[i] <= a.hardLevel[i]);
    }
    std::printf(failures ? "test_envtpl: FAILED\n" : "test_envtpl: ok\n");
    return failures ? 1 : 0;
}
