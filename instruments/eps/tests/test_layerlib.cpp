// test_layerlib: single layers between instruments (eps_layerlib.h): a transwave layer found,
// alone as an instrument (written and read back), added to and put in place of a layer of
// another instrument (wavesamples with their data, a copy's samples from its owner, the pitch
// table), the limits (8 layers, the memory), the same layer recognised by its hash.
#include <cmath>
#include <cstdio>

#include "eps_layerlib.h"
#include "eps_record.h"

using namespace eps;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

// a wavesample of n samples, a sine of `cyc` cycles per 256
static WaveSample ws(int idx, int n, int cyc, bool transwave) {
    WaveSample w = newWaveSample(idx);
    w.pcm.resize(size_t(n));
    for (int i = 0; i < n; ++i) w.pcm[size_t(i)] = int16_t(10000 * std::sin(2 * M_PI * cyc * i / 256.0));
    w.sampleEnd = w.loopEnd = uint32_t(n - 1);
    w.loopStart = 0;
    w.rawEnd = w.rawLoopEnd = uint32_t(n - 1) << 9;
    w.loopMode = 2;
    if (transwave) { w.waveModRaw[0] = 3; w.waveModRaw[1] = 64; w.waveModRaw[2] = 9; w.waveModRaw[3] = 7; }
    return w;
}

// two layers: 1 a plain wave (WS 1), 2 a transwave in two key zones (WS 2, WS 3 a copy of 2)
static Instrument source() {
    Instrument in;
    newInstrument(in);
    in.name = "SRC INST";
    in.layers.push_back(newLayer(1));
    in.layers.push_back(newLayer(2));
    in.layers[1].name = "GLASS TW";
    in.waveSamples[1] = ws(1, 2048, 1, false);
    in.waveSamples[2] = ws(2, 4096, 3, true);
    WaveSample c = ws(3, 0, 1, true);
    c.copyOfWaveSample = 2;
    c.copyOfLayer = 2;
    c.sampleStart = 256;
    c.sampleEnd = 4095;
    c.loopStart = 256;
    c.loopEnd = 511;
    c.rawStart = c.rawLoopStart = 256u << 9;
    c.rawEnd = 4095u << 9;
    c.rawLoopEnd = 511u << 9;
    in.waveSamples[3] = c;
    for (int k = 0; k < 88; ++k) {
        in.layers[0].keyMap[k] = 1;
        in.layers[1].keyMap[k] = k < 44 ? 2 : 3;
    }
    in.pitchTables[2].used = true;
    in.pitchTables[2].standard();
    in.pitchTables[2].set(40, 61.5);
    in.layers[1].pitchTable = 4;                     // table 3
    updateKeyRanges(in, 0);
    updateKeyRanges(in, 1);
    return in;
}

int main() {
    const Instrument src = source();
    CHECK(!layerIsTranswave(src, 0));
    CHECK(layerIsTranswave(src, 1));
    CHECK(layerWords(src, 1) == 2 * (4096 + 144));   // the copy brings its owner's data

    {   // alone: one layer, its data, written and read back
        Instrument one, back;
        std::string err;
        std::vector<uint8_t> file, data;
        CHECK(layerAlone(src, 1, "GLASS TW", one, err));
        CHECK(one.layers.size() == 1 && one.waveSamples.size() == 2 && one.name == "GLASS TW");
        CHECK(buildInstrument(one, file, err));
        CHECK(parseInstrument(file.data(), file.size(), one.name, back, err));
        CHECK(encodeInstrument(back, data, err));
        CHECK(back.layers.size() == 1 && layerIsTranswave(back, 0));
        CHECK(back.layers[0].name == "GLASS TW");
        CHECK(layerHash(back, 0) == layerHash(src, 1));
        const int lo = back.layers[0].keyMap[0], hi = back.layers[0].keyMap[87];
        CHECK(lo && hi && lo != hi);
        const WaveSample *h = back.pcmOwner(back.waveSamples.at(hi));
        CHECK(h && h->pcm.size() >= 4096 && back.waveSamples.at(hi).loopStart == 256);
        CHECK(back.layers[0].pitchTable >= 2 && back.pitchTables[back.layers[0].pitchTable - 2].used);
        if (back.layers[0].pitchTable >= 2)
            CHECK(std::fabs(back.pitchTables[back.layers[0].pitchTable - 2].note(40) - 61.5) < 0.02);
        if (!err.empty()) std::printf("  (%s)\n", err.c_str());
    }
    {   // ADD and REPLACE into another instrument
        Instrument dst = source();
        int sl = -1, sw = -1;
        std::string err;
        CHECK(importLayer(dst, src, 1, -1, sl, sw, err));
        CHECK(dst.layers.size() == 3 && sl == 2 && dst.waveSamples.size() == 5);
        CHECK(dst.keyDownLayers & 4);
        CHECK(layerHash(dst, 2) == layerHash(src, 1));
        CHECK(dst.layers[2].pitchTable == 4);            // the same table already there
        // REPLACE layer 1 (the plain wave) by the transwave: its WS goes, two come
        CHECK(importLayer(dst, src, 1, 0, sl, sw, err));
        CHECK(dst.layers.size() == 3 && sl == 0 && dst.waveSamples.size() == 6);
        CHECK(layerIsTranswave(dst, 0));
        // REPLACE a layer whose wavesamples another layer plays (or copies): refused
        Instrument c = source();
        c.layers[0].keyMap[0] = 3;                       // layer 1 plays layer 2's WS 3
        CHECK(!importLayer(c, src, 0, 1, sl, sw, err) && err == "WS IN OTHER LAYER");
        Instrument c2 = source();
        c2.waveSamples[1].copyOfWaveSample = 2;          // layer 1's WS a copy of layer 2's WS 2
        c2.waveSamples[1].copyOfLayer = 2;
        CHECK(!importLayer(c2, src, 0, 1, sl, sw, err) && err == "WS HAS COPIES");
        std::vector<uint8_t> file;
        Instrument back;
        CHECK(buildInstrument(dst, file, err) && parseInstrument(file.data(), file.size(), dst.name, back, err));
        CHECK(back.layers.size() == 3 && layerHash(back, 2) == layerHash(src, 1));
    }
    {   // limits
        Instrument dst = source();
        int sl, sw;
        std::string err;
        for (int i = 0; i < 6; ++i) CHECK(importLayer(dst, src, 0, -1, sl, sw, err));
        CHECK(dst.layers.size() == 8);
        CHECK(!importLayer(dst, src, 0, -1, sl, sw, err) && err == "8 LAYERS");
        Instrument big = source();
        big.waveSamples[1].pcm.resize(size_t(kSampleMemoryWords - 3000));
        CHECK(!importLayer(big, src, 1, -1, sl, sw, err) && err == "MEMORY FULL");
    }
    {   // the hash: the sound, not the names
        Instrument a = source(), b = source();
        b.layers[1].name = "OTHER";
        b.name = "OTHER INST";
        CHECK(layerHash(a, 1) == layerHash(b, 1));
        b.waveSamples[2].pcm[100] ^= 1;
        CHECK(layerHash(a, 1) != layerHash(b, 1));
        CHECK(layerHash(a, 0) != layerHash(a, 1));
        // the data alone: another root key, loop and modulation, a detune is the same wave
        Instrument c = source();
        c.waveSamples[2].rootNote = 48; c.waveSamples[2].fineTune = 3; c.waveSamples[2].loopStart = 512;
        c.waveSamples[2].waveModRaw[0] = 10; c.layers[1].velocityHigh = 100;
        CHECK(layerHash(a, 1) != layerHash(c, 1) && layerDataHash(a, 1) == layerDataHash(c, 1));
        CHECK(layerDataHash(a, 0) != layerDataHash(a, 1) && layerDataHash(a, 1) != layerDataHash(b, 1));
    }
    std::printf(fails ? "test_layerlib: %d failed\n" : "test_layerlib: ok\n", fails);
    return fails ? 1 : 0;
}
