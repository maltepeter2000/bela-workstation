// esp_fuzz: random ES5510 programs, run frame by frame; prints a fingerprint of the chip's
// state after every 16 frames (and with the delay RAM at the end of each program). Two builds
// of the core (before / after a change, interpreter / compiled code) must print the same.
//
//   esp_fuzz [programs] [frames] [seed]      default 400 200 1
//   ESP_FUZZ_CACHE=<dir>: each program compiled (es5510_compile) and run as native code; the
//   output must be the interpreter's. A line "compiled k/n" at the end (frames run compiled).
#include "../pd/engine/es5510.h"
#include "../pd/engine/es5510_compile.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
uint64_t rng = 88172645463325252ULL;
uint64_t next() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; }
int below(int n) { return int(next() % uint64_t(n)); }

void put(eps::ES5510 &e, int at, uint64_t ins, int32_t gpr) {
    for (int k = 0; k < 3; ++k) e.hostWrite(k, uint8_t(gpr >> (16 - 8 * k)));
    for (int k = 0; k < 6; ++k) e.hostWrite(3 + k, uint8_t(ins >> (40 - 8 * k)));
    e.hostWrite(0xe0, uint8_t(at));
}
void reg(eps::ES5510 &e, int r, int32_t v) {
    for (int k = 0; k < 3; ++k) e.hostWrite(k, uint8_t(v >> (16 - 8 * k)));
    e.hostWrite(0xa0, uint8_t(r));
}

// A register number the way effects use them: mostly GPRs, some serial ports, DIL, MAC,
// constants, sometimes anything.
uint8_t anyReg() {
    const int k = below(100);
    if (k < 60) return uint8_t(below(0xc0));
    if (k < 72) return uint8_t(234 + below(8));
    if (k < 78) return 244;
    if (k < 84) return uint8_t(242 + below(2));
    if (k < 90) return uint8_t(252 + below(4));
    if (k < 94) return uint8_t(250 + below(2));
    return uint8_t(below(256));
}

uint64_t anyInstruction() {
    uint64_t d = anyReg(), c = anyReg(), b = anyReg(), a = anyReg();
    uint64_t op = uint64_t(below(15));                 // END only where placed
    uint64_t sel = uint64_t(below(16));
    uint64_t skip = below(8) == 0, acc = below(3) == 0;
    uint64_t ram = uint64_t(below(8));
    return d << 40 | c << 32 | b << 24 | a << 16 | op << 12 | sel << 8 | skip << 7 | acc << 6 | ram << 3;
}
}  // namespace

int main(int argc, char **argv) {
    const int programs = argc > 1 ? atoi(argv[1]) : 400;
    const int frames = argc > 2 ? atoi(argv[2]) : 200;
    rng ^= uint64_t(argc > 3 ? atoll(argv[3]) : 1) * 0x9E3779B97F4A7C15ULL;
    const char *cache = std::getenv("ESP_FUZZ_CACHE");
    eps::EspCompiler *cc = cache && *cache ? new eps::EspCompiler(cache) : nullptr;
    long ran = 0, compiled = 0;
    for (int p = 0; p < programs; ++p) {
        eps::ES5510 e;
        e.setDramWords(1 << 16);
        e.setHalt(true);
        e.hostWrite(0x1f, 0);
        const int len = 2 + below(158);                     // END at len - 1
        for (int i = 0; i < 160; ++i) {
            const uint64_t ins = i == len - 1 ? (uint64_t(0xff) << 40 | uint64_t(0xff) << 32 | uint64_t(0xff) << 24 |
                                                  uint64_t(0xff) << 16 | uint64_t(15) << 12)
                                              : anyInstruction();
            put(e, i, ins, int32_t(next() & 0xffffff));
        }
        reg(e, 0xf4, (1 << (4 + below(8))) - 1);           // MEMSIZ
        reg(e, 0xf5, int32_t(next() & 0xffffff));          // DLENGTH
        reg(e, 0xf6, int32_t(next() & 0xffffff));          // ABASE
        reg(e, 0xf7, int32_t(next() & 0xffffff));          // BBASE
        reg(e, 0xf9, below(2) ? 0xffffff : 0);              // SIGREG
        e.setHalt(false);
        if (cc) {
            std::string err;
            if (!cc->compile(e.program(), err)) fprintf(stderr, "program %d: %s\n", p, err.c_str());
            cc->install(e);
        }
        for (int f = 0; f < frames; ++f) {
            for (int k = 0; k < 8; k += 2) e.setSerial(k, int16_t(next()));
            if (below(50) == 0) reg(e, below(0xc0), int32_t(next() & 0xffffff));   // a parameter changes
            e.runFrame();
            ++ran;
            if (e.usingCompiled()) ++compiled;
            if (f % 16 == 15) printf("%d %d %016llx\n", p, f, (unsigned long long)e.fingerprint(false));
        }
        printf("%d end %016llx\n", p, (unsigned long long)e.fingerprint(true));
    }
    if (cc) fprintf(stderr, "compiled %ld/%ld\n", compiled, ran);
    delete cc;
    return 0;
}
