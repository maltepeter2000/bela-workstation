// test_wave: the wavesample commands (eps_wave).
#include "../pd/engine/eps_loader.h"
#include "../pd/engine/eps_record.h"
#include "../pd/engine/eps_wave.h"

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

static double freqOf(const std::vector<int16_t> &x, long a, long b, double sr) {
    long first = -1, last = -1, n = 0;
    for (long i = a + 1; i < b; ++i)
        if (x[size_t(i - 1)] < 0 && x[size_t(i)] >= 0) { if (first < 0) first = i; last = i; ++n; }
    return n > 1 ? double(n - 1) * sr / double(last - first) : 0;
}

// An instrument with one wavesample: 0.5 s of a 440 Hz sine at 29.8 kHz, looped.
static Instrument make() {
    Instrument in;
    int layer = 0;
    std::string err;
    const int sr = sampleRateOfIndex(21);
    std::vector<int16_t> pcm(size_t(sr / 2));
    for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = int16_t(lround(8000 * std::sin(2 * M_PI * 440 * double(i) / sr)));
    placeRecording(in, RecordDest::NewInstrument, 0, 0, pcm, 21, 69, layer, err);
    WaveSample &w = in.waveSamples[1];
    w.loopMode = 2;
    w.rawLoopStart = 5000u << 9;
    w.rawLoopEnd = 12345u << 9;
    return in;
}

static bool reparse(const Instrument &in) {
    std::vector<uint8_t> f;
    std::string err;
    Instrument b;
    return buildInstrument(in, f, err) && parseInstrument(f.data(), f.size(), "", b, err) &&
           b.waveSamples.size() == in.waveSamples.size();
}

int main() {
    std::string err;
    int sel = 0;
    WaveArgs a;
    const int sr = sampleRateOfIndex(21);
    {   // truncate
        Instrument in = make();
        WaveSample &w = in.waveSamples[1];
        w.rawStart = 1000u << 9;
        w.rawEnd = 13000u << 9;
        CHECK(waveCommand(in, 0, 1, WaveCmd::Truncate, a, sel, err));
        CHECK(w.pcm.size() == 12000 + 8 && w.sampleStart == 0 && w.sampleEnd == 12000);
        CHECK(w.loopStart == 4000 && (w.rawLoopEnd >> 9) == 11345);
        CHECK(!waveCommand(in, 0, 1, WaveCmd::Truncate, a, sel, err) && err == "NOTHING TO TRUNCATE");
        CHECK(reparse(in));
    }
    {   // cross fade: at loop end the data is where loop start is
        Instrument in = make();
        const std::vector<int16_t> old = in.waveSamples[1].pcm;
        CHECK(waveCommand(in, 0, 1, WaveCmd::CrossFade, a, sel, err));
        const auto &d = in.waveSamples[1].pcm;
        CHECK(d[12345] == old[5000] && d[12344] != old[12344] && d[5000] == old[5000]);
        CHECK(d[12345 - 3672] == old[12345 - 3672]);          // 50 % of 7345, before the zone
        a.zone = 99;
        Instrument in2 = make();
        CHECK(!waveCommand(in2, 0, 1, WaveCmd::EnsembleXFade, a, sel, err) && err == "INCREMENT LOOPSTART");
        CHECK(waveCommand(in2, 0, 1, WaveCmd::ReverseXFade, a, sel, err));
        a.zone = 50;
        Instrument in3 = make();
        a.zone = 10;
        CHECK(waveCommand(in3, 0, 1, WaveCmd::BowtieXFade, a, sel, err));
        a.zone = 50;
        CHECK(std::abs(in3.waveSamples[1].pcm[12344] - in3.waveSamples[1].pcm[5000]) < 400);
    }
    {   // convert sample rate: same pitch, fewer samples
        Instrument in = make();
        a.rate = 4;                                   // 14.9 kHz
        CHECK(waveCommand(in, 0, 1, WaveCmd::ConvertRate, a, sel, err));
        const WaveSample &w = in.waveSamples[1];
        const int to = sampleRateOfIndex(42);
        CHECK(w.sampleRateIndex == 42 && std::labs(long(w.sampleEnd) - to / 2) <= 2);
        CHECK(std::fabs(freqOf(w.pcm, 100, long(w.sampleEnd) - 100, to) - 440.0) < 0.5);
        CHECK(std::labs(long(w.loopStart) - 5000L * to / sr) <= 1);
        CHECK(reparse(in));
        a.rate = 1;
    }
    {   // amp and data commands
        Instrument in = make();
        auto &d = in.waveSamples[1].pcm;
        CHECK(waveCommand(in, 0, 1, WaveCmd::Normalize, a, sel, err));
        int pk = 0;
        for (int16_t v : d) pk = std::max(pk, std::abs(int(v)));
        CHECK(pk >= 32766);
        a.range = WaveRange::StartToLoop;
        CHECK(waveCommand(in, 0, 1, WaveCmd::FadeIn, a, sel, err) && d[0] == 0);
        a.range = WaveRange::Loop;
        const std::vector<int16_t> before = d;
        CHECK(waveCommand(in, 0, 1, WaveCmd::Reverse, a, sel, err) && d[5000] == before[12344]);
        CHECK(waveCommand(in, 0, 1, WaveCmd::Reverse, a, sel, err) && d == before);
        CHECK(waveCommand(in, 0, 1, WaveCmd::Invert, a, sel, err) && d[6000] == -before[6000]);
        a.scaleStart = a.scaleEnd = 50;
        CHECK(waveCommand(in, 0, 1, WaveCmd::Scale, a, sel, err) && std::abs(d[6000] + before[6000] / 2) <= 1);
        CHECK(waveCommand(in, 0, 1, WaveCmd::Smooth, a, sel, err));
        CHECK(waveCommand(in, 0, 1, WaveCmd::Clear, a, sel, err) && d[6000] == 0 && d[4999] == before[4999]);
        a.range = WaveRange::Sample;
    }
    {   // new, copy, delete
        Instrument in = make();
        CHECK(waveCommand(in, 0, 1, WaveCmd::NewWs, a, sel, err) && sel == 2);
        CHECK(in.layers[0].waveSampleForNote(60) == 2 && in.layers[0].waveSampleForNote(65) == 1);
        a.toLayer = 0;
        CHECK(waveCommand(in, 0, 1, WaveCmd::CopyWs, a, sel, err) && sel == 3);
        CHECK(in.waveSamples[3].copyOfWaveSample == 1 && in.waveSamples[3].pcm.empty());
        CHECK(in.layers[0].waveSampleForNote(70) == 3);
        CHECK(!waveCommand(in, 0, 1, WaveCmd::DeleteWs, a, sel, err) && err == "WS HAS COPIES");
        CHECK(!waveCommand(in, 0, 1, WaveCmd::Truncate, a, sel, err) && err == "WS HAS COPIES");
        a.withData = true;
        CHECK(waveCommand(in, 0, 3, WaveCmd::CopyWs, a, sel, err) && sel == 4 && in.waveSamples[4].pcm == in.waveSamples[1].pcm);
        CHECK(waveCommand(in, 0, 3, WaveCmd::DeleteWs, a, sel, err) && !in.waveSamples.count(3));
        CHECK(reparse(in));
    }
    {   // layers: new, copy, delete; copy parameters
        Instrument in = make();
        a = WaveArgs();
        in.patches[0] = 1; in.patches[1] = 1; in.patches[2] = 0; in.patches[3] = 1;
        in.keyDownLayers = 0xFF;
        int sl = -1;
        CHECK(waveCommand(in, 0, 1, WaveCmd::NewLayer, a, sel, err, &sl) && sl == 1 && in.layers.size() == 2);
        CHECK(sel == 2 && in.layers[1].waveSampleForNote(60) == 2 && in.patches[0] == 3 && in.patches[1] == 1);
        CHECK(waveCommand(in, 0, 1, WaveCmd::CopyLayer, a, sel, err, &sl) && sl == 2 && in.layers.size() == 3);
        CHECK(sel == 3 && in.waveSamples[3].copyOfWaveSample == 1 && in.layers[2].waveSampleForNote(60) == 3);
        CHECK(in.patches[0] == 7 && in.patches[1] == 5 && in.patches[3] == 5);   // where layer 1 is
        CHECK(!waveCommand(in, 0, 1, WaveCmd::DeleteLayer, a, sel, err, &sl) && err == "WS HAS COPIES");
        CHECK(waveCommand(in, 1, 2, WaveCmd::DeleteLayer, a, sel, err, &sl) && sl == 0 && in.layers.size() == 2);
        CHECK(!in.waveSamples.count(2) && in.patches[0] == 3 && in.patches[1] == 3 && in.patches[3] == 3);
        CHECK(in.layers[1].waveSampleForNote(60) == 3 && in.keyDownLayers == 0xFF);
        // copy parameters: cutoff, envelope; the target keeps its data, root, loop
        in.waveSamples[1].filterCutoff[0] = 33;
        in.waveSamples[1].ampEnv.time[1] = 44;
        CHECK(waveCommand(in, 0, 1, WaveCmd::NewWs, a, sel, err) && sel == 2);
        const auto pcm = in.waveSamples[2].pcm;
        const int root = in.waveSamples[2].rootNote;
        a.toWs = 2;
        CHECK(waveCommand(in, 0, 1, WaveCmd::CopyParams, a, sel, err) && sel == 2);
        CHECK(in.waveSamples[2].filterCutoff[0] == 33 && in.waveSamples[2].ampEnv.time[1] == 44);
        CHECK(in.waveSamples[2].pcm == pcm && in.waveSamples[2].rootNote == root && in.waveSamples[2].index == 2);
        a.toWs = 1;
        CHECK(!waveCommand(in, 0, 1, WaveCmd::CopyParams, a, sel, err) && err == "SAME WAVESAMPLE");
        a.withData = true;
        CHECK(waveCommand(in, 0, 1, WaveCmd::CopyLayer, a, sel, err, &sl));
        CHECK(!in.waveSamples[sel].copyOfWaveSample && in.waveSamples[sel].pcm == in.waveSamples[in.layers[0].keyMap[0]].pcm);
        CHECK(reparse(in));
        for (int k = 0; k < 6; ++k) waveCommand(in, 0, 1, WaveCmd::NewLayer, a, sel, err);
        CHECK(in.layers.size() == 8 && !waveCommand(in, 0, 1, WaveCmd::NewLayer, a, sel, err) && err == "8 LAYERS");
    }
    {   // more wave commands
        Instrument in = make();
        a = WaveArgs();
        WaveSample &w1 = in.waveSamples[1];
        const long ls = long(w1.rawLoopStart >> 9), le = long(w1.rawLoopEnd >> 9), n0 = long(w1.pcm.size());
        const std::vector<int16_t> old = w1.pcm;
        const long F = (le - ls) * a.zone / 100;
        CHECK(waveCommand(in, 0, 1, WaveCmd::LoopLonger, a, sel, err));
        // the loop, then itself reversed, overlapping over F: 2L - F
        CHECK(long(in.waveSamples[1].rawLoopEnd >> 9) == le + (le - ls) - F && long(in.waveSamples[1].pcm.size()) == n0 + (le - ls) - F);
        CHECK(in.waveSamples[1].pcm[size_t(le + 10)] == old[size_t(le - 1 - F - 10)]);
        CHECK(in.waveSamples[1].pcm[size_t(ls + 10)] == old[size_t(ls + 10)]);
        in = make();
        CHECK(waveCommand(in, 0, 1, WaveCmd::SynthLoop, a, sel, err));
        CHECK(reparse(in));
        in = make();
        a.zone = 10;
        CHECK(waveCommand(in, 0, 1, WaveCmd::BidirXFade, a, sel, err) && in.waveSamples[1].loopMode == 3);
        in = make();
        const long le0 = long(in.waveSamples[1].rawLoopEnd >> 9);
        in.waveSamples[1].rawLoopEnd = uint32_t(le0 + 37) << 9;          // off the best place
        a.zone = 20;
        CHECK(autoLoopSnap(in, 1, true, 600));
        {   // the jump back: level and slope as at loop start
            const auto &d = in.waveSamples[1].pcm;
            const long e = long(in.waveSamples[1].rawLoopEnd >> 9), s = 5000;
            CHECK(std::abs(d[size_t(e)] - d[size_t(s)]) < 300);
            CHECK((d[size_t(e + 1)] - d[size_t(e)]) * (d[size_t(s + 1)] - d[size_t(s)]) > 0);
            CHECK(std::labs(e - (le0 + 37)) < 600);
        }
        // a second wavesample: copy, mix, merge, splice
        in = make();
        CHECK(waveCommand(in, 0, 1, WaveCmd::NewWs, a, sel, err) && sel == 2);
        a.toWs = 2;
        a.range = WaveRange::Sample;
        CHECK(!waveCommand(in, 0, 1, WaveCmd::Merge, a, sel, err) && err == "PITCH DIFFERENCE");
        CHECK(waveCommand(in, 0, 1, WaveCmd::CopyData, a, sel, err) && sel == 2);
        CHECK(in.waveSamples[2].pcm[100] == in.waveSamples[1].pcm[size_t((in.waveSamples[1].rawStart >> 9) + 100)]);
        CHECK(waveCommand(in, 0, 1, WaveCmd::AddData, a, sel, err));
        a.clipPrevent = true;
        CHECK(waveCommand(in, 0, 1, WaveCmd::AddData, a, sel, err));
        a.clipPrevent = false;
        CHECK(waveCommand(in, 0, 1, WaveCmd::Replicate, a, sel, err));
        CHECK(!waveCommand(in, 0, 1, WaveCmd::Mix, a, sel, err) && err == "PITCH DIFFERENCE");
        a.zone = 60;
        CHECK(!waveCommand(in, 0, 1, WaveCmd::BidirXFade, a, sel, err) && err == "CROSS FADE LENGTH IS GREATER THAN 50%");
        in.waveSamples[2].rootNote = in.waveSamples[1].rootNote;
        in.waveSamples[2].fineTune = in.waveSamples[1].fineTune;
        in.waveSamples[2].sampleRate = in.waveSamples[1].sampleRate;
        in.waveSamples[2].sampleRateIndex = in.waveSamples[1].sampleRateIndex;
        const long la = long(in.waveSamples[1].rawEnd >> 9) - long(in.waveSamples[1].rawStart >> 9);
        const long lb = long(in.waveSamples[2].rawEnd >> 9) - long(in.waveSamples[2].rawStart >> 9);
        // the result goes to the destination (WS 2): the source, then the destination
        in.waveSamples[2].loopMode = 0;
        Instrument in2 = in, in3 = in;
        CHECK(waveCommand(in2, 0, 1, WaveCmd::Splice, a, sel, err) && sel == 2 && long(in2.waveSamples[2].rawEnd >> 9) == la + lb);
        CHECK(in2.waveSamples[2].pcm[5] == in.waveSamples[1].pcm[size_t((in.waveSamples[1].rawStart >> 9) + 5)]);
        a.zone = 50;
        CHECK(waveCommand(in, 0, 1, WaveCmd::Merge, a, sel, err) && long(in.waveSamples[2].rawEnd >> 9) < la + lb);
        a.balance = -127;                            // mix: all source
        CHECK(waveCommand(in3, 0, 1, WaveCmd::Mix, a, sel, err));
        CHECK(in3.waveSamples[2].pcm[size_t(in3.waveSamples[2].rawStart >> 9) + 7] ==
              in3.waveSamples[1].pcm[size_t((in3.waveSamples[1].rawStart >> 9) + 7)]);
        CHECK(reparse(in) && reparse(in2) && reparse(in3));
    }
    // MAKE TRANSWAVE: a tone whose third harmonic grows; MORPH: from a sine to a square
    {
        Instrument in;
        newInstrument(in);
        in.layers.push_back(newLayer(1));
        const int rate = sampleRateOfIndex(kRecordRateIndex[1]);
        WaveSample w = newWaveSample(1);
        w.sampleRateIndex = kRecordRateIndex[1];
        w.sampleRate = rate;
        w.pcm.resize(size_t(rate));
        for (int i = 0; i < rate; ++i) {
            const double t = double(i) / rate, b = double(i) / rate;
            w.pcm[size_t(i)] = int16_t(12000 * (std::sin(2 * M_PI * 220 * t) + b * 0.8 * std::sin(2 * M_PI * 660 * t)));
        }
        w.rawEnd = w.rawLoopEnd = uint32_t(rate) << 9;
        w.sampleEnd = w.loopEnd = uint32_t(rate);
        in.waveSamples[1] = w;
        for (int k = 0; k < 88; ++k) in.layers[0].keyMap[k] = 1;
        auto h3 = [](const WaveSample &r, int f) {
            double re = 0, im = 0;
            for (int i = 0; i < 256; ++i) {
                re += r.pcm[size_t(f * 256 + i)] * std::cos(2 * M_PI * 3 * i / 256);
                im += r.pcm[size_t(f * 256 + i)] * std::sin(2 * M_PI * 3 * i / 256);
            }
            return std::sqrt(re * re + im * im) / 128;
        };
        for (int mode = 0; mode < 2; ++mode) {
            Instrument c = in;
            WaveArgs a;
            a.twMode = mode;
            a.twFrames = 16;
            int sel = 0;
            std::string err;
            CHECK(waveCommand(c, 0, 1, WaveCmd::Transwave, a, sel, err));
            const WaveSample &r = c.waveSamples[1];
            CHECK(r.pcm.size() == 16 * 256 + 8 && r.loopEnd == 256 && r.waveModRaw[3] == 7 && r.rootNote == 46);
            CHECK(h3(r, 0) < 1000 && h3(r, 15) > 10000);
        }
        Instrument m;
        newInstrument(m);
        m.layers.push_back(newLayer(1));
        for (int k = 1; k <= 2; ++k) {
            WaveSample s = newWaveSample(k);
            s.pcm.resize(200);
            for (int i = 0; i < 200; ++i) s.pcm[size_t(i)] = int16_t(10000 * (k == 1 ? std::sin(2 * M_PI * i / 200.0) : (i < 100 ? 1 : -1)));
            s.rawEnd = s.rawLoopEnd = 200u << 9;
            s.sampleEnd = s.loopEnd = 200;
            m.waveSamples[k] = s;
            for (int n = (k - 1) * 44; n < k * 44; ++n) m.layers[0].keyMap[n] = uint8_t(k);
        }
        WaveArgs a;
        a.twMode = 2;
        a.twFrames = 8;
        int sel = 0;
        std::string err;
        CHECK(waveCommand(m, 0, 1, WaveCmd::Transwave, a, sel, err));
        CHECK(h3(m.waveSamples[1], 0) < 100 && h3(m.waveSamples[1], 7) > 3000);
    }

    std::printf("test_wave: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
