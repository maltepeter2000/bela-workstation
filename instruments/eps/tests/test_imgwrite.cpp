// test_imgwrite — writing into images of every format (eps_imgwrite): raw, EDE, HFE, GKH.
// Each copy of a fixture gets a folder and a copy of its instrument; read back, the instruments
// load and the copy matches the original; the container keeps its format.
//   test_imgwrite <fixtures dir> <scratch dir>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "eps_fs.h"
#include "eps_imgwrite.h"
#include "eps_loader.h"

using namespace eps;

static int bad = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); ++bad; } } while (0)

static bool copyFile(const std::string &a, const std::string &b) {
    std::ifstream i(a, std::ios::binary);
    std::ofstream o(b, std::ios::binary | std::ios::trunc);
    o << i.rdbuf();
    return bool(i) && bool(o);
}

// HFE: every sector's ID and data CRC right (what a Gotek / floppy controller checks); n: data fields seen
static bool hfeCrcs(const std::string &path, int &n) {
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> h((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto le16 = [&](size_t o) { return unsigned(h[o] | h[o + 1] << 8); };
    auto crc16 = [](unsigned c, unsigned v) {
        c ^= v << 8;
        for (int k = 0; k < 8; ++k) c = (c & 0x8000 ? c << 1 ^ 0x1021 : c << 1) & 0xFFFF;
        return c;
    };
    n = 0;
    const unsigned tracks = h[9], sides = h[10];
    const size_t list = size_t(le16(18)) * 512;
    for (unsigned t = 0; t < tracks; ++t) {
        const size_t off = size_t(le16(list + 4 * t)) * 512, len = le16(list + 4 * t + 2);
        for (unsigned side = 0; side < sides; ++side) {
            std::vector<uint8_t> bits;
            for (size_t b = 0; b < len; b += 512)
                for (size_t i = 0; i < 256 && b + 256 * side + i < len; ++i)
                    for (int k = 0; k < 8; ++k) bits.push_back(uint8_t(h[off + b + 256 * side + i] >> k & 1));
            auto byteAt = [&](size_t pos) {
                unsigned v = 0;
                for (int k = 0; k < 8; ++k) v = v << 1 | bits[pos + 2 * size_t(k) + 1];
                return v;
            };
            unsigned w = 0;
            for (size_t i = 0; i + 16 * 520 < bits.size();) {
                w = (w << 1 | bits[i++]) & 0xFFFF;
                if (w != 0x4489) continue;
                while (true) {
                    unsigned w2 = 0;
                    for (int k = 0; k < 16; ++k) w2 = w2 << 1 | bits[i + size_t(k)];
                    if (w2 != 0x4489) break;
                    i += 16;
                }
                w = 0;
                const unsigned mark = byteAt(i);
                const size_t len2 = mark == 0xFE ? 4 : mark == 0xFB ? 512 : 0;
                if (!len2) continue;
                unsigned c = crc16(crc16(crc16(crc16(0xFFFF, 0xA1), 0xA1), 0xA1), mark);
                for (size_t j = 0; j < len2; ++j) c = crc16(c, byteAt(i + 16 * (1 + j)));
                const unsigned got = byteAt(i + 16 * (1 + len2)) << 8 | byteAt(i + 16 * (2 + len2));
                if (got != c) return false;
                // the clock bits stay MFM: no two ones in a row anywhere in the field
                for (size_t q = i; q + 1 < i + 16 * (len2 + 3); ++q) if (bits[q] && bits[q + 1]) return false;
                if (mark == 0xFB) ++n;
                i += 16 * (len2 + 3);
            }
        }
    }
    return true;
}

int main(int argc, char **argv) {
    if (argc < 3) { std::printf("usage: test_imgwrite <fixtures> <scratch>\n"); return 2; }
    const std::string fix = argv[1], tmp = argv[2];
    const char *const names[4] = {"test.img", "test.ede", "test.hfe", "test.gkh"};
    const ImageFormat formats[4] = {ImageFormat::Raw, ImageFormat::Ede, ImageFormat::Hfe, ImageFormat::Gkh};
    for (int k = 0; k < 4; ++k) {
        const std::string p = tmp + "/w-" + names[k];
        std::remove((p + ".bak").c_str());
        std::remove((p + ".undo").c_str());
        CHECK(copyFile(fix + "/" + names[k], p), "%s: cannot copy", names[k]);
        Disk before;
        std::string err;
        CHECK(before.open(p, err), "%s: %s", names[k], err.c_str());
        CHECK(before.format() == formats[k], "%s: format", names[k]);
        const auto insts = before.instruments();
        CHECK(!insts.empty(), "%s: no instrument", names[k]);
        if (insts.empty()) continue;
        Instrument orig;
        CHECK(before.loadInstrument(*insts[0], orig, err), "%s: load: %s", names[k], err.c_str());
        std::vector<uint8_t> data;
        CHECK(before.readFile(*insts[0], data, err), "%s: read: %s", names[k], err.c_str());
        CHECK(imageWritable(p), "%s: not writable", names[k]);
        {
            ImageEdit ed;
            CHECK(ed.open(p, err), "%s: open: %s", names[k], err.c_str());
            Volume &v = ed.volume();
            uint32_t root = 0;
            CHECK(v.dirOfPath("", false, root, err), "%s: root: %s", names[k], err.c_str());
            int slot = -1;
            bool exists = false;
            CHECK(v.makeDir(root, "NEW DIR", slot, err), "%s: makeDir: %s", names[k], err.c_str());
            CHECK(v.writeFile(root, "COPY", kInstrument, data, -1, slot, exists, err), "%s: write: %s", names[k], err.c_str());
            CHECK(ed.commit(err), "%s: commit: %s", names[k], err.c_str());
        }
        Disk after;
        CHECK(after.open(p, err), "%s: reopen: %s", names[k], err.c_str());
        CHECK(after.format() == formats[k], "%s: format after: %s", names[k], imageFormatName(after.format()));
        const auto l = after.instruments();
        CHECK(l.size() == insts.size() + 1, "%s: %zu instruments, want %zu", names[k], l.size(), insts.size() + 1);
        bool dir = false, copy = false;
        for (const DirEntry &e : after.files()) {
            dir = dir || (e.type == kSubdir && e.name == "NEW DIR");
            if (e.type == kInstrument && e.name == "COPY") {
                Instrument in;
                copy = after.loadInstrument(e, in, err) && in.waveSamples.size() == orig.waveSamples.size();
                std::vector<uint8_t> d2;
                CHECK(after.readFile(e, d2, err) && d2 == data, "%s: the copy's bytes differ", names[k]);
            }
        }
        CHECK(dir, "%s: no NEW DIR", names[k]);
        CHECK(copy, "%s: the copy does not load", names[k]);
        Instrument again;
        for (const DirEntry *e : l)
            if (e->name != "COPY") CHECK(after.loadInstrument(*e, again, err), "%s: %s: %s", names[k], e->name.c_str(), err.c_str());
        if (formats[k] != ImageFormat::Raw) {
            std::ifstream b(p + ".bak");
            CHECK(b.good(), "%s: no backup", names[k]);
        }
        if (formats[k] == ImageFormat::Hfe) {
            int n = 0;
            CHECK(hfeCrcs(p, n) && n == 1600, "%s: CRC or MFM wrong (%d sectors checked)", names[k], n);
        }
        std::printf("%s: written, %zu instruments\n", names[k], l.size());
    }
    std::printf(bad ? "test_imgwrite: %d failed\n" : "test_imgwrite: ok\n", bad);
    return bad ? 1 : 0;
}
