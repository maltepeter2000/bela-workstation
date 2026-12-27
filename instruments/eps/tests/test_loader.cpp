// Checks eps_loader against the synthetic fixtures from make_fixtures.py.
#include "../pd/engine/eps_loader.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) { fprintf(stderr, "  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } \
    } while (0)

static long sum(const std::vector<int16_t> &v) {
    long s = 0;
    for (int16_t x : v) s += x;
    return s;
}

static void checkInstrument(const eps::Instrument &in) {
    CHECK(in.name == "TEST SYNTH");
    CHECK(in.instrumentId == eps::kIdEps16Plus);
    CHECK(in.keyLow == 24 && in.keyHigh == 108 && in.transpose == -2);
    CHECK(in.patches[0] == 1 && in.patches[1] == 3 && in.patches[2] == 2 && in.patches[3] == 4);
    CHECK(in.keyDownLayers == 7 && in.keyUpLayers == 2);
    CHECK(in.sizeBlocks == 99);
    CHECK(in.layers.size() == 3);
    if (in.layers.size() == 3) {
        const eps::Layer &a = in.layers[0], &b = in.layers[1];
        CHECK(a.index == 1 && a.name == "LAYER A" && a.velocityLow == 0 && a.velocityHigh == 127);
        CHECK(a.waveSampleForNote(21) == 1 && a.waveSampleForNote(59) == 1);
        CHECK(a.waveSampleForNote(60) == 2 && a.waveSampleForNote(108) == 2);
        CHECK(a.waveSampleForNote(20) == 0 && a.waveSampleForNote(109) == 0);
        CHECK(b.index == 2 && b.velocityLow == 64 && b.glideTime == 5);
        CHECK(b.waveSampleForNote(50) == 0 && b.waveSampleForNote(51) == 3 && b.waveSampleForNote(80) == 3);
        CHECK(b.waveSampleForNote(81) == 0);
    }
    CHECK(in.waveSamples.size() == 4);
    auto it1 = in.waveSamples.find(1), it2 = in.waveSamples.find(2), it3 = in.waveSamples.find(3);
    if (it1 == in.waveSamples.end() || it2 == in.waveSamples.end() || it3 == in.waveSamples.end()) {
        ++failures;
        return;
    }
    const eps::WaveSample &w1 = it1->second, &w2 = it2->second, &w3 = it3->second;
    CHECK(w1.name == "SAW LOW" && w1.rootNote == 48 && w1.sampleRate == 44100);
    CHECK(w1.pcm.size() == 1100);
    CHECK(w1.loopMode == 2 && w1.loopStart == 200 && w1.loopEnd == 1000 && w1.sampleEnd == 1099);
    CHECK(w1.keyLow == 21 && w1.keyHigh == 59);
    CHECK(w1.volume == 100 && w1.panEps == 4 && w1.panSigned == -30 && w1.fineTune == -5);
    CHECK(w1.pitchEnvAmount == -16 && w1.lfoPitchAmount == 8 && w1.pitchBendRange == 2);
    CHECK(w1.filterMode == 2 && w1.filterCutoff[0] == 80 && w1.filterCutoff[1] == 90);
    CHECK(w1.filterKeyAmount[0] == 10 && w1.filterEnvAmount[0] == 30 && w1.filterModSource[0] == 5);
    CHECK(w1.filterModAmount[0] == 40 && w1.ampModAmount == 50);
    CHECK(w1.crossfade[0] == 1 && w1.crossfade[3] == 4);
    CHECK(w1.lfoWaveform == 2 && w1.lfoSpeed == 33 && w1.lfoDepth == 64 && w1.lfoDelay == 20);
    CHECK(w1.lfoDepthModAmount == 0 && w1.lfoDepthModSource == 10 && w1.lfoMode == 1);
    // Envelope seed 3 (amp): see envelope() in make_fixtures.py
    CHECK(w1.ampEnv.type == 3 && w1.ampEnv.softLevel[0] == 69 && w1.ampEnv.hardLevel[0] == 73);
    CHECK(w1.ampEnv.time[1] == 31 && w1.ampEnv.softLevel[1] == 81 && w1.ampEnv.time[2] == 46);
    CHECK(w1.ampEnv.time[4] == 76 && w1.ampEnv.hardLevel[4] == 121);
    CHECK(w1.ampEnv.time[5] == 91 && w1.ampEnv.level5 == -20 && w1.ampEnv.time[6] == 3);
    CHECK(w1.pitchEnv.type == 1 && w1.filterEnv.time[6] == 2);
    CHECK(w2.sampleRate == 25000 && w2.loopMode == 2 && w2.loopStart == 64 && w2.loopEnd == 640 && w2.pcm.size() == 704);
    CHECK(w1.waveModAmount() == 0);
    auto it4 = in.waveSamples.find(4);
    CHECK(it4 != in.waveSamples.end());
    if (it4 != in.waveSamples.end()) {
        const eps::WaveSample &w4 = it4->second;
        CHECK(w4.waveModType() == 6 && w4.waveModTypeRaw() == 7 && w4.waveModSource() == 10 && w4.waveModAmount() == 127);
        CHECK(w4.waveModAmountDisplay() == 99 && w4.waveModRangeSamples() == 1024);
        CHECK(w4.loopStart == 0 && w4.loopEnd == 100 && w4.sampleEnd == 799 && w4.pcm.size() == 800);
    }
    CHECK(w3.copyOfWaveSample == 1 && w3.pcm.empty());
    const eps::WaveSample *owner = in.pcmOwner(w3);
    CHECK(owner == &w1);
}


// An HFE v1 image (MFM) of a raw image: `tracks` x `sides` x sectors of the given sizes
// (sector ids from 0), so decodeHfe can be tested (CRCs are not written: not checked).
static std::vector<uint8_t> makeHfe(const std::vector<uint8_t> &raw, int tracks, int sides,
                                    const std::vector<int> &sizes) {
    std::vector<std::vector<uint8_t>> trk;            // per track: interleaved side data
    size_t at = 0;
    for (int t = 0; t < tracks; ++t) {
        std::vector<uint8_t> side[2];
        for (int h = 0; h < sides; ++h) {
            std::vector<uint8_t> bits;
            int prev = 0;
            auto byte = [&](unsigned v) {
                for (int k = 7; k >= 0; --k) {
                    const int d = int(v >> k & 1);
                    bits.push_back(uint8_t(!d && !prev));
                    bits.push_back(uint8_t(d));
                    prev = d;
                }
            };
            auto sync = [&]() { for (int k = 15; k >= 0; --k) bits.push_back(uint8_t(0x4489 >> k & 1)); prev = 1; };
            for (int i = 0; i < 40; ++i) byte(0x4E);
            for (size_t r = 0; r < sizes.size(); ++r) {
                const int sz = sizes[r] == 1024 ? 3 : sizes[r] == 512 ? 2 : sizes[r] == 256 ? 1 : 0;
                for (int i = 0; i < 12; ++i) byte(0);
                sync(); sync(); sync();
                byte(0xFE); byte(unsigned(t)); byte(unsigned(h)); byte(unsigned(r)); byte(unsigned(sz));
                byte(0); byte(0);
                for (int i = 0; i < 22; ++i) byte(0x4E);
                for (int i = 0; i < 12; ++i) byte(0);
                sync(); sync(); sync();
                byte(0xFB);
                for (int j = 0; j < sizes[r]; ++j) byte(at < raw.size() ? raw[at++] : 0);
                byte(0); byte(0);
                for (int i = 0; i < 40; ++i) byte(0x4E);
            }
            while (bits.size() % 8) bits.push_back(0);
            for (size_t i = 0; i < bits.size(); i += 8) {
                uint8_t v = 0;
                for (int k = 0; k < 8; ++k) v |= uint8_t(bits[i + size_t(k)] << k);   // LSB first
                side[h].push_back(v);
            }
        }
        const size_t len = std::max(side[0].size(), side[1].size());
        std::vector<uint8_t> blk;
        for (size_t b = 0; b < len; b += 256)
            for (int h = 0; h < 2; ++h)
                for (size_t i = 0; i < 256; ++i) blk.push_back(b + i < side[h].size() ? side[h][b + i] : 0x4E);
        trk.push_back(blk);
    }
    std::vector<uint8_t> f(1024, 0xFF);
    std::memcpy(f.data(), "HXCPICFE", 8);
    f[8] = 0; f[9] = uint8_t(tracks); f[10] = uint8_t(sides); f[11] = 0;
    f[18] = 1; f[19] = 0;                                // track list in block 1
    for (int t = 0; t < tracks; ++t) {
        const size_t off = f.size() / 512, len = trk[size_t(t)].size();
        f[512 + 4 * t] = uint8_t(off); f[513 + 4 * t] = uint8_t(off >> 8);
        f[514 + 4 * t] = uint8_t(len); f[515 + 4 * t] = uint8_t(len >> 8);
        f.insert(f.end(), trk[size_t(t)].begin(), trk[size_t(t)].end());
        while (f.size() % 512) f.push_back(0);
    }
    return f;
}

int main(int argc, char **argv) {
    std::string dir = argc > 1 ? argv[1] : ".";
    long sineSum = 0, sawSum = 0;
    if (FILE *f = fopen((dir + "/expected.txt").c_str(), "r")) {
        char key[32];
        long v;
        while (fscanf(f, "%31s %ld", key, &v) == 2)
            { if (std::string(key) == "sine_sum") sineSum = v; if (std::string(key) == "saw_sum") sawSum = v; }
        fclose(f);
    }
    for (const char *name : {"test.efe", "test.img", "test.ede"}) {
        printf("%s\n", name);
        eps::Disk disk;
        std::string err;
        if (!disk.open(dir + "/" + name, err)) {
            fprintf(stderr, "  FAIL open: %s\n", err.c_str());
            ++failures;
            continue;
        }
        auto inst = disk.instruments();
        CHECK(inst.size() == 1);
        if (inst.empty()) continue;
        eps::Instrument in;
        if (!disk.loadInstrument(*inst[0], in, err)) {
            fprintf(stderr, "  FAIL load: %s\n", err.c_str());
            ++failures;
            continue;
        }
        checkInstrument(in);
        CHECK(sum(in.waveSamples[2].pcm) == sineSum);
        CHECK(sum(in.waveSamples[1].pcm) == sawSum);
        if (std::string(name) != "test.efe") {
            CHECK(disk.label() == "TESTDSK" && disk.osVersion() == "1.30");
            CHECK(disk.isStreaming() == (std::string(name) == "test.img"));
            CHECK(inst[0]->path == "00 03" && inst[0]->contiguousBlocks == 3);
        }
    }

    // Raw image loaded from memory instead of streamed from file
    {
        FILE *f = fopen((dir + "/test.img").c_str(), "rb");
        std::vector<uint8_t> d;
        if (f) {
            int ch;
            while ((ch = fgetc(f)) != EOF) d.push_back(uint8_t(ch));
            fclose(f);
        }
        eps::Disk disk;
        std::string err;
        CHECK(disk.openMemory(d, "test.img", err));
        CHECK(!disk.isStreaming());
        auto inst = disk.instruments();
        eps::Instrument in;
        CHECK(inst.size() == 1 && disk.loadInstrument(*inst[0], in, err));
        if (!in.layers.empty()) checkInstrument(in);
    }

    // Our filter fields (LP RES, resonance, its modulation, drive): kept through
    // buildInstrument/parseInstrument (trailer), never in encodeInstrument (the EPS file).
    {
        eps::Disk disk;
        std::string err;
        eps::Instrument in;
        CHECK(disk.open(dir + "/test.efe", err) && !disk.instruments().empty() &&
              disk.loadInstrument(*disk.instruments()[0], in, err));
        eps::WaveSample &w = in.waveSamples.begin()->second;
        w.filterMode = 4; w.resonance = 90; w.resEnvAmount = -40; w.resKeyAmount = 12;
        w.resModSource = 10; w.resModAmount = 77; w.drive = 64;
        std::vector<uint8_t> b, e;
        eps::Instrument back;
        CHECK(eps::buildInstrument(in, b, err) && eps::parseInstrument(b.data(), b.size(), "x", back, err));
        const eps::WaveSample &v = back.waveSamples.begin()->second;
        CHECK(v.filterMode == 4 && v.resonance == 90 && v.resEnvAmount == -40 && v.resKeyAmount == 12 &&
              v.resModSource == 10 && v.resModAmount == 77 && v.drive == 64);
        CHECK(eps::encodeInstrument(in, e, err) && e.size() >= 4 && std::memcmp(e.data() + e.size() - 4, "EPSX", 4) != 0);
        eps::Instrument plain;
        CHECK(eps::parseInstrument(e.data(), e.size(), "x", plain, err));
        CHECK(plain.waveSamples.begin()->second.filterMode == 3 && plain.waveSamples.begin()->second.drive == 0);
        eps::Instrument fromText = plain;
        eps::applyExtensionText(fromText, eps::extensionText(in));
        CHECK(eps::extensionText(fromText) == eps::extensionText(in));
    }

    // A Mirage disk (eps_mirage): sound 1 lower with one wavesample (pages 0-$0F, loop
    // $08-$0F, coarse 4 fine 0 -> unity about key 51.7), one program: an EPS instrument
    {
        std::vector<uint8_t> img(450560, 0);
        const size_t trk = 5632;
        img[32 * trk + 5120 + 511] = 0x02;                       // sound 1 lower
        uint8_t *par = img.data() + 2 * trk;
        for (int w = 0; w < 8; ++w) {
            uint8_t *b = par + 1 + 24 * w;
            b[8] = 1; b[9] = 4; b[10] = 0; b[11] = 63; b[12] = 100; b[13] = 198;
            b[14] = 60; b[15] = 0; b[16] = 0x0F; b[17] = 0x08; b[18] = 0x0F; b[19] = 0xFF;
        }
        uint8_t *pg = par + 481;
        pg[4] = 252; pg[6] = 98; pg[8] = 4;
        pg[12 + 1] = 31; pg[12 + 3] = 31; pg[22 + 1] = 31; pg[22 + 3] = 31; pg[22 + 4] = 10;
        for (int i = 0; i < 16 * 256; ++i) {                     // the samples: after the parameters
            const size_t pos = 1024 + size_t(i);
            const size_t sec = pos / 5120, off = pos % 5120;
            img[(2 + sec) * trk + off] = uint8_t(128 + int(100 * std::sin(i * 2 * M_PI / 64)));
            if (img[(2 + sec) * trk + off] == 0) img[(2 + sec) * trk + off] = 1;
        }
        eps::Disk disk;
        std::string err;
        CHECK(disk.openMemory(img, "x.img", err) && disk.format() == eps::ImageFormat::Mirage);
        auto l = disk.instruments();
        CHECK(l.size() == 1 && l[0]->name == "SOUND 1 LOWER");
        eps::Instrument in;
        CHECK(!l.empty() && disk.loadInstrument(*l[0], in, err));
        CHECK(in.layers.size() == 4 && in.patches[0] == 1 && in.patches[3] == 8);
        const eps::WaveSample &w = in.waveSamples.begin()->second;
        CHECK(w.filterMode == 4 && w.loopMode == 2 && w.sampleEnd == 0x0FFF && w.loopStart == 0x800);
        CHECK(w.rootNote == 52 && std::abs(w.fineTune) < 64);
        CHECK(in.layers[0].waveSampleForNote(60) == in.waveSamples.begin()->first);
        // the same disk as an HFE (Gotek): 80 tracks, one side, 5 x 1024 + 512
        std::vector<uint8_t> raw;                      // the sectors in disk order (= the image)
        raw = img;
        const auto hfe = makeHfe(raw, 80, 1, {1024, 1024, 1024, 1024, 1024, 512});
        std::vector<uint8_t> back;
        CHECK(eps::decodeHfe(hfe, back, err) && back == img);
        eps::Disk hd;
        CHECK(hd.openMemory(hfe, "x.hfe", err) && hd.format() == eps::ImageFormat::Mirage &&
              hd.instruments().size() == 1);
    }
    // an EPS floppy as an HFE (80 tracks, 2 sides, 10 x 512): the same instrument as the image
    if (FILE *f = fopen((dir + "/test.img").c_str(), "rb")) {
        std::vector<uint8_t> img(819200);
        const size_t got = fread(img.data(), 1, img.size(), f);
        fclose(f);
        img.resize(got);
        if (got == 819200) {
            const auto hfe = makeHfe(img, 80, 2, std::vector<int>(10, 512));
            std::vector<uint8_t> back;
            std::string err;
            CHECK(eps::decodeHfe(hfe, back, err) && back == img);
            eps::Disk hd;
            CHECK(hd.openMemory(hfe, "t.hfe", err) && hd.format() == eps::ImageFormat::Hfe && !hd.instruments().empty());
        }
    }

    // Robustness: truncated and garbage inputs must fail cleanly.
    {
        eps::Disk disk;
        std::string err;
        CHECK(!disk.openMemory(std::vector<uint8_t>(100, 0x55), "junk.img", err));
        std::vector<uint8_t> tiny(700, 0);
        eps::Instrument in;
        CHECK(!eps::parseInstrument(tiny.data(), 100, "x", in, err));
        // Offsets pointing past the end
        tiny[100] = 0xFF; tiny[103] = 0xFF;
        CHECK(!eps::parseInstrument(tiny.data(), tiny.size(), "x", in, err));
    }

    // The chain layer -> wavesamples, which the OS needs to edit an instrument.
    {
        eps::Instrument in;
        eps::newInstrument(in);
        in.layers = {eps::newLayer(1), eps::newLayer(2)};
        for (int i = 1; i <= 4; ++i) { in.waveSamples[i] = eps::newWaveSample(i); in.waveSamples[i].pcm.assign(64, int16_t(i)); }
        for (int k = 0; k < 88; ++k) {
            in.layers[0].keyMap[k] = uint8_t(k < 30 ? 1 : k < 60 ? 3 : 2);
            in.layers[1].keyMap[k] = 4;
        }
        std::vector<uint8_t> f, g;
        std::string err;
        CHECK(eps::buildInstrument(in, f, err));
        auto at = [&f](size_t o) { return size_t(f[o + 3] >> 4) << 20 | size_t(f[o]) << 12 | size_t(f[o + 2]) << 4; };
        auto links = [&](size_t field, int back, int next) { return f[at(field) + 6] == back && f[at(field) + 8] == next; };
        auto ws = [&](int i, int back, int next) { return links(132 + 4 * size_t(i), back, next); };
        CHECK(links(100, 2, 1) && ws(1, 0, 3) && ws(3, 1, 2) && ws(2, 3, 0));   // layer: last, first
        CHECK(links(104, 4, 4) && ws(4, 0, 0));
        // the order of the OS (the newest first) stays; a broken chain is repaired when the file is written again
        auto put = [&](size_t field, int back, int next) { f[at(field) + 6] = uint8_t(back); f[at(field) + 8] = uint8_t(next); };
        put(100, 1, 3); put(132 + 12, 0, 2); put(132 + 8, 3, 1); put(132 + 4, 2, 0);
        eps::Instrument back;
        CHECK(eps::parseInstrument(f.data(), f.size(), "X", back, err) && eps::encodeInstrument(back, g, err) && g == f);
        put(100, 1, 0);
        CHECK(eps::parseInstrument(f.data(), f.size(), "X", back, err) && eps::encodeInstrument(back, g, err));
        f = g;
        CHECK(links(100, 2, 1) && ws(1, 0, 3) && ws(3, 1, 2) && ws(2, 3, 0) && links(104, 4, 4));
    }

    printf(failures ? "%d FAILURE(S)\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
