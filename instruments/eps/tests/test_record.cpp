// test_record: the wave recorder's engine (eps_record) and the instrument builder.
//   test_record <fixtures dir>
// New instrument, multisampling with the split points between root keys, replace,
// new layer, key ranges, the rebuilt file read back, and the sample rate conversion.
#include "../pd/engine/eps_loader.h"
#include "../pd/engine/eps_record.h"
#include "../pd/engine/eps_sampler.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace eps;

static int failures = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } \
    } while (0)

static std::vector<float> sine(double hz, double sr, double secs, float amp = 0.5f) {
    std::vector<float> v(size_t(sr * secs));
    for (size_t i = 0; i < v.size(); ++i) v[i] = amp * float(std::sin(2 * M_PI * hz * double(i) / sr));
    return v;
}

// Frequency from zero crossings (rising) of a 16-bit signal.
static double freqOf(const std::vector<int16_t> &x, double sr) {
    long first = -1, last = -1, n = 0;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0 && x[i] >= 0) {
            if (first < 0) first = long(i);
            last = long(i);
            ++n;
        }
    return n > 1 ? double(n - 1) * sr / double(last - first) : 0;
}

// Build the file, read it back.
static bool rebuild(const Instrument &in, Instrument &out) {
    std::vector<uint8_t> f;
    std::string err;
    if (!buildInstrument(in, f, err)) { std::printf("build: %s\n", err.c_str()); return false; }
    if (f.size() % 512) return false;
    // every block on 16 bytes (the OS ignores the low four bits: a layer elsewhere is silent)
    for (int i = 0; i < 8 + 128; ++i) {
        const uint8_t *p = f.data() + (i < 8 ? 100 + 4 * i : 132 + 4 * (i - 8));
        const uint32_t off = (uint32_t(p[3]) >> 4 & 15) << 20 | uint32_t(p[0]) << 12 | uint32_t(p[2]) << 4 | (p[3] & 15u);
        if (off % 16) { std::printf("block %d at %u, not on 16 bytes\n", i, off); return false; }
    }
    if (!parseInstrument(f.data(), f.size(), "", out, err)) { std::printf("parse: %s\n", err.c_str()); return false; }
    return true;
}

static int key(const Instrument &in, int layer, int note) { return in.layers[size_t(layer)].waveSampleForNote(note); }

int main(int argc, char **argv) {
    std::string err;
    // rate conversion: 1 kHz at 48 kHz -> 29.8 kHz keeps 1 kHz and the length
    {
        const int to = sampleRateOfIndex(kRecordRateIndex[1]);
        CHECK(to == 29762);
        const auto pcm = resampleRecording(sine(1000, 48000, 1.0), 48000, to);
        CHECK(std::labs(long(pcm.size()) - to) <= 1);
        CHECK(std::fabs(freqOf(pcm, to) - 1000.0) < 0.5);
        // a tone above the new Nyquist is filtered out
        const auto hi = resampleRecording(sine(17000, 48000, 0.5), 48000, sampleRateOfIndex(56));
        long peak = 0;
        for (size_t i = 100; i + 100 < hi.size(); ++i) peak = std::max(peak, std::labs(hi[i]));
        CHECK(peak < 100);
        // the input filter off: it folds back (17 kHz at 11.16 kHz -> 2 x 11.16 - 17 = 5.3 kHz)
        const int lo = sampleRateOfIndex(56);
        const auto al = resampleRecording(sine(17000, 48000, 0.5), 48000, lo, false);
        long apeak = 0;
        for (size_t i = 100; i + 100 < al.size(); ++i) apeak = std::max(apeak, std::labs(al[i]));
        CHECK(apeak > 8000);
        auto mag = [&](double hz) {                    // the strength of one frequency
            double re = 0, im = 0;
            for (size_t i = 0; i < al.size(); ++i) { re += al[i] * std::cos(2 * M_PI * hz * double(i) / lo); im += al[i] * std::sin(2 * M_PI * hz * double(i) / lo); }
            return std::sqrt(re * re + im * im) / double(al.size());
        };
        CHECK(mag(2.0 * lo - 17000.0) > 20.0 * mag(3000.0));
        CHECK(std::labs(long(al.size()) - lo / 2) <= 1);
    }
    // the classic's sampling input: 1 kHz keeps its pitch and level; a quiet tone keeps more
    // resolution than plain 13 bits (companded); 17 kHz at 11.2 kHz is damped by the input filter (corner 5.9 kHz)
    {
        const int to = sampleRateOfIndex(kRecordRateIndex[1]);
        const auto pcm = classicSampling(sine(1000, 48000, 1.0, 0.5f), 48000, to);
        CHECK(std::labs(long(pcm.size()) - to) <= 1);
        CHECK(std::fabs(freqOf(pcm, to) - 1000.0) < 0.5);
        long peak = 0;
        for (size_t i = 1000; i + 100 < pcm.size(); ++i) peak = std::max(peak, std::labs(pcm[i]));
        CHECK(peak > 15500 && peak < 17300);
        const auto quiet = classicSampling(sine(1000, 48000, 1.0, 0.002f), 48000, to);
        std::vector<int16_t> levels;
        for (size_t i = 1000; i < quiet.size(); ++i)
            if (std::find(levels.begin(), levels.end(), quiet[i]) == levels.end()) levels.push_back(quiet[i]);
        CHECK(levels.size() > 2 * 17);                 // plain 13 bits: about 2 x 0.002 x 4096 = 16 steps
        const int slow = sampleRateOfIndex(kRecordRateIndex[6]);
        const auto hi = classicSampling(sine(17000, 48000, 1.0, 0.5f), 48000, slow);
        long hp = 0;
        for (size_t i = 1000; i + 100 < hi.size(); ++i) hp = std::max(hp, std::labs(hi[i]));
        CHECK(hp < 2000);
    }
    // new instrument, then multisampling as on the EPS
    Instrument in;
    int layer = -1;
    auto rec = [&](RecordDest d, int l, int ws, int root, double hz) {
        const int idx = kRecordRateIndex[1];
        const auto pcm = resampleRecording(sine(hz, 44100, 0.25), 44100, sampleRateOfIndex(idx));
        return placeRecording(in, d, l, ws, pcm, idx, root, layer, err);
    };
    int w1 = rec(RecordDest::NewInstrument, 0, 0, 60, 261.6);
    CHECK(w1 == 1 && layer == 0 && in.layers.size() == 1 && in.name == "UNNAMED INST");
    CHECK(key(in, 0, 21) == 1 && key(in, 0, 108) == 1);
    CHECK(in.waveSamples[1].pcm.size() == size_t(29762 / 4) + 8);           // 8 zeros after it
    CHECK(in.waveSamples[1].sampleEnd == uint32_t(29762 / 4));
    int w2 = rec(RecordDest::NewWaveSample, 0, 0, 72, 523.3);
    CHECK(w2 == 2);
    CHECK(key(in, 0, 21) == 2 && key(in, 0, 108) == 2);   // A0 to C8, as the EPS
    int w3 = rec(RecordDest::NewWaveSample, 0, 0, 48, 130.8);
    CHECK(w3 == 3 && key(in, 0, 21) == 3 && key(in, 0, 108) == 3);
    // replace keeps keys and parameters
    in.waveSamples[2].filterCutoff[0] = 77;
    CHECK(rec(RecordDest::Replace, 0, 2, 74, 587.3) == 2);
    CHECK(in.waveSamples[2].filterCutoff[0] == 77 && in.waveSamples[2].rootNote == 74 && key(in, 0, 67) == 3);
    // new layer
    CHECK(rec(RecordDest::NewLayer, 0, 0, 60, 440) == 4 && layer == 1 && in.layers.size() == 2);
    CHECK((in.patches[0] & 2) && key(in, 1, 30) == 4);
    // key range: 1 gets 58..64 back, the neighbour keeps the rest
    setKeyRange(in, 0, 1, 58, 64);
    CHECK(key(in, 0, 57) == 3 && key(in, 0, 58) == 1 && key(in, 0, 64) == 1 && key(in, 0, 65) == 3);
    CHECK(in.waveSamples[1].keyLow == 58 && in.waveSamples[1].keyHigh == 64);

    // CHOP: four hits, cut at their starts, one key each from the root
    {
        const double sr = sampleRateOfIndex(kRecordRateIndex[1]);
        std::vector<int16_t> hits(size_t(sr * 2.0), 0);
        for (int h = 0; h < 4; ++h)
            for (size_t j = 0; j < size_t(sr * 0.2); ++j)
                hits[size_t(sr * 0.5 * h) + j + 100] = int16_t(20000.0 * std::exp(-double(j) / (sr * 0.05)) *
                                                              std::sin(double(j) * 0.3));
        const auto cuts = findChops(hits, sr, 5, 16);
        CHECK(cuts.size() == 4);
        CHECK(findChops(hits, sr, 5, 2).size() == 2);                       // the limit
        Instrument c;
        newInstrument(c);
        c.layers.push_back(newLayer(1));
        int count = 0;
        const int f = placeChop(c, 0, false, hits, kRecordRateIndex[1], 48, 5, 16, count, err);
        CHECK(f == 1 && count == 4 && c.waveSamples.size() == 4);
        CHECK(key(c, 0, 48) == 1 && key(c, 0, 49) == 2 && key(c, 0, 51) == 4 && key(c, 0, 52) == 0);
        CHECK(c.waveSamples[2].copyOfWaveSample == 1 && c.waveSamples[2].rootNote == 49);
        CHECK(c.waveSamples[2].sampleStart == c.waveSamples[1].sampleEnd && c.waveSamples[4].sampleEnd == hits.size());
        // REPLACE CHOP: the old pieces go, new ones come
        placeChop(c, 0, true, hits, kRecordRateIndex[1], 60, 5, 3, count, err);
        CHECK(count == 3 && c.waveSamples.size() == 3 && key(c, 0, 48) == 0 && key(c, 0, 62) != 0);
        Instrument back2;
        CHECK(rebuild(c, back2) && back2.waveSamples.size() == 3);
    }

    // the file: read back, what plays is the same
    Instrument back;
    CHECK(rebuild(in, back));
    CHECK(back.layers.size() == 2 && back.waveSamples.size() == 4);
    for (int n = 21; n <= 108; ++n) CHECK(key(back, 0, n) == key(in, 0, n));
    for (auto &kv : in.waveSamples) {
        const WaveSample &a = kv.second, &b = back.waveSamples[kv.first];
        CHECK(a.pcm == b.pcm && a.rootNote == b.rootNote && a.sampleRateIndex == b.sampleRateIndex);
        CHECK(a.sampleEnd == b.sampleEnd && a.keyLow == b.keyLow && a.keyHigh == b.keyHigh);
    }
    CHECK(std::fabs(freqOf(back.waveSamples[2].pcm, 29762) - 587.3) < 1.0);
    // it plays
    {
        Sampler::Settings st;
        st.sampleRate = 44100;
        Sampler s(st);
        CHECK(s.load(back, err));
        s.noteOn(74, 100);
        std::vector<float> l(4096), r(4096);
        float pk = 0;
        for (int b = 0; b < 4; ++b) {
            s.process(l.data(), r.data(), 4096);
            for (float v : l) pk = std::max(pk, std::fabs(v));
        }
        CHECK(pk > 0.01f);
    }
    // an instrument from the fixtures: a recording added, everything else stays
    if (argc > 1) {
        Disk d;
        if (d.open(std::string(argv[1]) + "/test.efe", err) && !d.instruments().empty()) {
            Instrument f;
            CHECK(d.loadInstrument(*d.instruments()[0], f, err));
            Instrument copy = f;
            in = f;
            const int n = rec(RecordDest::NewWaveSample, 0, 0, 84, 1046.5);
            CHECK(n > 0);
            Instrument b2;
            CHECK(rebuild(in, b2));
            for (auto &kv : copy.waveSamples) CHECK(b2.waveSamples[kv.first].pcm == kv.second.pcm);
            CHECK(b2.waveSamples.count(n) == 1);
        } else {
            std::printf("no fixture: %s\n", err.c_str());
            ++failures;
        }
    }
    {   // AUTO SAMPLE: two velocity layers of three keys, keys between the midpoints
        std::vector<AutoTake> t;
        const int notes[3] = {48, 60, 72}, lo[3] = {21, 55, 67}, hi[3] = {54, 66, 108};
        for (int l = 0; l < 2; ++l)
            for (int i = 0; i < 3; ++i) {
                AutoTake a;
                a.layer = l; a.root = notes[i]; a.lo = lo[i]; a.hi = hi[i];
                a.pcm.assign(1000, int16_t(100 * (i + 1)));
                t.push_back(a);
            }
        Instrument a, b;
        std::string e;
        CHECK(buildAutoSample(a, t, {{0, 63}, {64, 127}}, 14, "AUTO TEST", e));
        CHECK(a.layers.size() == 2 && a.waveSamples.size() == 6 && a.name == "AUTO TEST");
        CHECK(a.layers[0].velocityHigh == 63 && a.layers[1].velocityLow == 64 && a.patches[0] == 3);
        CHECK(key(a, 0, 21) == 1 && key(a, 0, 54) == 1 && key(a, 0, 55) == 2 && key(a, 0, 108) == 3);
        CHECK(key(a, 1, 60) == 5 && a.waveSamples[5].rootNote == 60 && a.waveSamples[5].loopMode == 0);
        CHECK(rebuild(a, b) && b.layers.size() == 2 && b.waveSamples.size() == 6);
        {   // a loop in the held part of a steady tone (220 Hz at 29762 Hz), LOOP UNTIL RELEASE
            AutoTake lt;
            lt.layer = 0; lt.root = 57; lt.loop = true;
            const double r = sampleRateOfIndex(14);
            const size_t N = size_t(r * 1.0);
            lt.sustain = uint32_t(r * 0.8);
            lt.pcm.resize(N);
            for (size_t i = 0; i < N; ++i)
                lt.pcm[i] = int16_t(12000.0 * std::sin(2.0 * M_PI * 220.0 * double(i) / r) * (i > lt.sustain ? 0.5 : 1.0));
            Instrument c;
            CHECK(buildAutoSample(c, {lt}, {{0, 127}}, 14, "LOOP", e));
            const WaveSample &w = c.waveSamples.begin()->second;
            CHECK(w.loopMode == 4 && w.loopEnd > w.loopStart && w.loopEnd <= lt.sustain);
            CHECK(w.loopEnd - w.loopStart >= uint32_t(0.05 * r));
            const int jump = std::abs(int(w.pcm[w.loopEnd]) - int(w.pcm[w.loopStart]));
            CHECK(jump < 1500);
            AutoTake quiet = lt;                         // silence: no loop
            std::fill(quiet.pcm.begin(), quiet.pcm.end(), int16_t(0));
            Instrument q;
            CHECK(buildAutoSample(q, {quiet}, {{0, 127}}, 14, "Q", e) && q.waveSamples.begin()->second.loopMode == 0);
        }
        std::vector<AutoTake> big(1);
        big[0].pcm.assign(size_t(kSampleMemoryWords), 1);
        CHECK(!buildAutoSample(a, big, {{0, 127}}, 14, "X", e) && e == "memory full");
    }
    std::printf("test_record: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
