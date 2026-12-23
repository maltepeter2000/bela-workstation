// test_random: the random voices (txshared.h), EVOLVING and STAB above all: algorithm, AM on the
// modulators, slow modulator envelopes; STAB's carriers on different ratios, a quick decay.
#include "txshared.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

int main() {
    uint8_t vc[93], ac[23];
    const char *kinds[] = {"pluck", "bass", "lead", "brass", "pad", "strings", "total", "evolving", "stab"};
    for (const char *k : kinds)
        for (unsigned s = 1; s < 40; ++s) CHECK(random_voice(k, s, vc, ac), "%s: unknown", k);
    for (unsigned s = 1; s < 200; ++s) {
        random_voice("evolving", s, vc, ac);
        const int alg = vc[52];
        CHECK(alg <= 4, "evolving: algorithm %d", alg + 1);
        CHECK(vc[57] >= 25 && vc[61] >= 2 && vc[59] == 2, "evolving: LFO AM %d sens %d wave %d", vc[57], vc[61], vc[59]);
        for (int op = 1; op <= 4; ++op) {
            const uint8_t *o = vc + (4 - op) * 13;
            const bool car = is_carrier(alg, op);
            CHECK((o[8] != 0) == !car, "evolving: AM on op %d (carrier %d)", op, car);
            if (!car) CHECK(o[0] <= 8 && o[1] <= 4, "evolving: modulator %d not slow (AR %d D1R %d)", op, o[0], o[1]);
        }
    }
    for (unsigned s = 1; s < 200; ++s) {
        random_voice("stab", s, vc, ac);
        const int alg = vc[52];
        CHECK(alg >= 4 && alg <= 6, "stab: algorithm %d", alg + 1);
        int seen = 0, cars = 0;
        for (int op = 1; op <= 4; ++op) {
            const uint8_t *o = vc + (4 - op) * 13;
            if (!is_carrier(alg, op)) continue;
            ++cars;
            CHECK(o[0] == 31 && o[1] >= 11 && o[4] <= 4, "stab: carrier %d not short", op);
            const int bit = o[11] == 4 ? 1 : o[11] == 8 ? 2 : o[11] == 10 ? 4 : o[11] == 13 ? 8 : o[11] == 16 ? 16 : 0;
            CHECK(bit && !(seen & bit), "stab: carrier %d ratio %d twice or odd", op, o[11]);
            seen |= bit;
        }
        CHECK(cars >= 2 && cars <= 3, "stab: %d carriers", cars);
    }
    std::printf(fails ? "test_random: %d failed\n" : "test_random: ok\n", fails);
    return fails ? 1 : 0;
}
