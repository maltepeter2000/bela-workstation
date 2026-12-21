// eps_mirage — Mirage disk images as EPS instruments (see eps_mirage.h).
#include "eps_mirage.h"

#include <algorithm>
#include <cmath>

#include "eps_tables.h"

namespace eps {
namespace {
using namespace tables;

constexpr size_t kTrack = 5 * 1024 + 512;
constexpr double kDocRate = 8000000.0 / (8.0 * 34.0);   // 29 411.76 Hz: one byte per scan
constexpr int kRateIndex = 21;                          // EPS 625 kHz / 21 = 29 762 Hz

// The 1024-byte parameter sector and the 64 KB of samples of a sound half (large sectors only).
void readHalf(const std::vector<uint8_t> &img, int half, std::vector<uint8_t> &par, std::vector<uint8_t> &wav) {
    std::vector<uint8_t> raw;
    raw.reserve(13 * 5120);
    const size_t t0 = size_t(2 + 13 * half);
    for (size_t k = 0; k < 13; ++k) {
        const size_t o = (t0 + k) * kTrack;
        raw.insert(raw.end(), img.begin() + long(o), img.begin() + long(o + 5120));
    }
    par.assign(raw.begin(), raw.begin() + 1024);
    wav.assign(raw.begin() + 1024, raw.begin() + 1024 + 65536);
}

struct Wcb {                      // a wavesample control block (ASG 3.4), parameter numbers
    int loop = 0;                 // [65]
    int coarse = 0, fine = 0;     // [67] 0..7, [68] 0..255 (256ths of an octave)
    int relAmp = 63;              // [69] 0..63
    int relFilter = 0;            // [70] 0..198 (twice the panel value)
    int maxFilter = 198;          // [71]
    int topKey = 60;              // [72] 0..60 (key 1..61)
    int start = 0, end = 0;       // [60], [61] pages
    int loopStart = 0, loopEnd = 0, loopFine = 255;   // [62], [63], [64]
};

struct Prog {                     // a program parameter block (36 bytes)
    int mono = 0, lfoFreq = 0, lfoDepth = 0, detune = 0, mix = 252, mixVel = 0;
    int cutoff = 198, resonance = 0, keyTrack = 0, initWs = 0, mixMode = 0;
    int f[10] = {}, a[10] = {};   // envelopes: A P D S R (0..31), Av Pv Dk Sv Rv (0..124)
};

Wcb wcbAt(const std::vector<uint8_t> &p, int w) {
    const uint8_t *b = p.data() + 1 + 24 * w;
    Wcb c;
    c.loop = b[8] & 1;
    c.coarse = b[9] & 7;
    c.fine = b[10];
    c.relAmp = std::min<int>(b[11], 63);
    c.relFilter = b[12];
    c.maxFilter = b[13];
    c.topKey = std::min<int>(b[14], 60);
    c.start = b[15];
    c.end = b[16];
    c.loopStart = b[17];
    c.loopEnd = b[18];
    c.loopFine = b[19];
    return c;
}

Prog progAt(const std::vector<uint8_t> &p, int n) {
    const uint8_t *b = p.data() + 481 + 36 * n;
    Prog g;
    g.mono = b[0] & 1;
    g.lfoFreq = std::min<int>(b[1], 99);
    g.lfoDepth = std::min<int>(b[2], 99);
    g.detune = std::min<int>(b[3], 99);
    g.mix = b[4];
    g.mixVel = b[5];
    g.cutoff = b[6];
    g.resonance = b[7];
    g.keyTrack = std::min<int>(b[8], 4);
    g.initWs = b[10] & 7;
    g.mixMode = b[11] & 1;
    for (int i = 0; i < 10; ++i) { g.f[i] = b[12 + i]; g.a[i] = b[22 + i]; }
    return g;
}

// Mirage envelope time 0..31 -> EPS panel time: assumed exponential, 2 ms at 0 to about 20 s
// at 31 (not measured), then the EPS value with the nearest time.
int epsTime(int t) {
    const double sec = 0.002 * std::pow(2.0, double(std::clamp(t, 0, 31)) * 13.3 / 31.0);
    int best = 0;
    double bestErr = 1e9;
    for (int v = 0; v < 100; ++v) {
        const double e = std::fabs(std::log(double(kEnvMs[v]) * 0.001 + 1e-4) - std::log(sec));
        if (e < bestErr) { bestErr = e; best = v; }
    }
    return best;
}

// An ADSR of the Mirage (levels 0..31, velocity amounts 0..124) as an EPS envelope: L1 the
// peak, L2..L4 the sustain, T1 attack, T2 decay, T5 release (to zero). Soft (low velocity)
// levels: see below.
int epsVolume(double gain);
// amp: the levels as gains (the VCA is linear: level / 31); filter: linear in cutoff units
void epsEnvelope(Envelope &e, const int m[10], bool amp) {
    const int A = m[0], P = std::min(m[1], 31), D = m[2], S = std::min(m[3], 31), R = m[4];
    const int Av = m[5], Pv = m[6], Dk = m[7], Sv = m[8];
    auto lvl = [amp](double x) {                     // x 0..31
        return amp ? epsVolume(x / 31.0) : std::clamp(int(std::lround(x * 127.0 / 31.0)), 0, 127);
    };
    // the velocity amounts add to the levels (0..124 = 0..31 at full velocity; assumed):
    // soft (low velocity) = the level, hard = level + amount
    const int ps = lvl(P), ss = lvl(S);
    const int ph = lvl(std::min(31.0, double(P) + double(std::min(Pv, 124)) / 4.0));
    const int sh = lvl(std::min(31.0, double(S) + double(std::min(Sv, 124)) / 4.0));
    e = Envelope();
    e.hardLevel[0] = e.softLevel[0] = 0;
    e.hardLevel[1] = ph; e.softLevel[1] = ps;
    for (int i = 2; i <= 4; ++i) { e.hardLevel[i] = sh; e.softLevel[i] = ss; }
    e.time[1] = epsTime(A);
    e.time[2] = epsTime(D);
    e.time[3] = 0;
    e.time[4] = 0;
    e.time[5] = epsTime(R);
    e.time[6] = 0;
    e.level5 = -127;
    e.time1VelSens = std::clamp(Av, 0, 127);
    e.kbTimeScaling = std::clamp(Dk / 2, 0, 63);
}

// Hz -> EPS cutoff units (0..150), through the measured K table (rate independent).
int cutoffUnits(double hz) {
    int best = 0;
    double bestErr = 1e9;
    for (int c = 0; c <= 150; ++c) {
        const double a = std::min(double(kLowpassK[c]) / 4096.0, 0.9999);
        const double fc = -std::log(1.0 - a) * double(kChipRate) / (2.0 * M_PI);
        const double e = std::fabs(std::log(fc + 1.0) - std::log(hz + 1.0));
        if (e < bestErr) { bestErr = e; best = c; }
    }
    return best;
}

// EPS volume 0..127 for a linear gain 0..1 (the level table, 0x100 = 6 dB).
int epsVolume(double gain) {
    if (gain <= 0.0) return 0;
    const double want = double(kVolumeCode[127]) + 256.0 * std::log2(gain);
    int best = 0;
    double bestErr = 1e9;
    for (int v = 0; v <= 127; ++v) {
        const double e = std::fabs(double(kVolumeCode[v]) - want);
        if (e < bestErr) { bestErr = e; best = v; }
    }
    return best;
}

// The wavesample a Mirage key (0..60) plays from wavesample i0 (as the OS looks it up).
int wsForKey(const Wcb w[8], int i0, int key) {
    for (int i = i0; i < 8; ++i)
        if (key <= w[i].topKey || i == 7) return i;
    return 7;
}

} // namespace

bool isMirageImage(const std::vector<uint8_t> &img) { return img.size() == kMirageImageSize; }

std::vector<int> mirageSounds(const std::vector<uint8_t> &img) {
    std::vector<int> r;
    if (!isMirageImage(img)) return r;
    const uint8_t dir = img[32 * kTrack + 5120 + 511];
    for (int h = 0; h < 6; ++h)
        if (dir & (2 << h)) r.push_back(h);
    return r;
}

std::string mirageSoundName(int half) {
    return "SOUND " + std::to_string(half / 2 + 1) + (half & 1 ? " UPPER" : " LOWER");
}

bool mirageInstrument(const std::vector<uint8_t> &img, int half, Instrument &out, std::string &err) {
    if (!isMirageImage(img) || half < 0 || half > 5) { err = "no Mirage sound"; return false; }
    std::vector<uint8_t> par, wav;
    readHalf(img, half, par, wav);
    Wcb w[8];
    for (int i = 0; i < 8; ++i) w[i] = wcbAt(par, i);
    Prog pg[4];
    for (int i = 0; i < 4; ++i) pg[i] = progAt(par, i);

    Instrument in;
    newInstrument(in);
    in.name = "MIRAGE " + std::string(half & 1 ? "U" : "L") + std::to_string(half / 2 + 1);
    in.keyLow = 21;
    in.keyHigh = 108;
    in.layers.clear();
    in.waveSamples.clear();

    // the 64 KB, 8 bit unsigned -> 16 bit (a zero byte is a stop mark: silence)
    std::vector<int16_t> pcm(65536);
    for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = wav[i] ? int16_t((int(wav[i]) - 128) * 256) : 0;

    const double keyOffset = (half & 1) ? 123.656 : 99.656;   // unity key at coarse + fine = 0
    int slot = 1, owner = 0;
    int mask[4] = {};
    for (int p = 0; p < 4; ++p) {
        const Prog &g = pg[p];
        const bool osc2 = g.detune > 0 && g.mix > 4 && g.mix < 248;
        for (int o = 0; o < (osc2 ? 2 : 1); ++o) {
            if (in.layers.size() >= 8) break;
            Layer l = newLayer(int(in.layers.size()) + 1);
            l.name = "PROGRAM " + std::to_string(p + 1) + (o ? " O2" : "");
            l.glideMode = 0;
            int wsSlot[8] = {};
            for (int k = 0; k < 88; ++k) {
                const int mk = std::clamp(k + Layer::kFirstNote - 36, 0, 60);   // Mirage key
                const int i = wsForKey(w, g.initWs, mk);
                if (!wsSlot[i]) {
                    if (slot > 127) { err = "too many wavesamples"; return false; }
                    WaveSample s = newWaveSample(slot);
                    const Wcb &c = w[i];
                    s.name = "MIRAGE WS " + std::to_string(i + 1);
                    if (!owner) { owner = slot; s.pcm = pcm; }
                    else { s.copyOfWaveSample = owner; s.copyOfLayer = 1; }
                    // pages; the end before the first stop mark (a zero byte halts the DOC)
                    uint32_t a = uint32_t(c.start) * 256, b = uint32_t(c.end) * 256 + 255;
                    if (b < a) b = a;
                    for (uint32_t x = a; x <= b && x < 65536; ++x)
                        if (!wav[x]) { b = x > a ? x - 1 : a; break; }
                    s.rawStart = a << 9;
                    s.rawEnd = b << 9;
                    const uint32_t ls = uint32_t(c.loopStart) * 256, le = uint32_t(c.loopEnd) * 256 + uint32_t(c.loopFine);
                    const bool loop = c.loop && le > ls && le <= b;
                    s.rawLoopStart = (loop ? ls : a) << 9;
                    s.rawLoopEnd = (loop ? le : b) << 9;
                    s.loopMode = loop ? 2 : 0;
                    s.sampleStart = a; s.sampleEnd = b;
                    s.loopStart = loop ? ls : a; s.loopEnd = loop ? le : b;
                    // pitch: unity at keyOffset - 12 (coarse + fine / 256); the EPS rate's
                    // difference to the DOC's in the fine tune; osc 2 detuned (assumed: the
                    // detune value in cents)
                    s.sampleRateIndex = kRateIndex;
                    s.sampleRate = int(625000 / kRateIndex);
                    double root = keyOffset - 12.0 * (double(c.coarse) + double(c.fine) / 256.0);
                    root += 12.0 * std::log2(double(625000.0 / kRateIndex) / kDocRate);
                    if (o) root -= double(g.detune) / 100.0;
                    int rn = int(std::lround(root));
                    s.rootNote = std::clamp(rn, 0, 127);
                    s.fineTune = std::clamp(int(std::lround((double(s.rootNote) - root) * 128.0)), -127, 127);
                    // level: relative amplitude, the oscillator mix (osc 1 = mix / 252)
                    double gain = double(c.relAmp) / 63.0;
                    if (osc2) gain *= o ? 1.0 - double(g.mix) / 252.0 : double(g.mix) / 252.0;
                    s.volume = epsVolume(gain);
                    // filter: the 4-pole low pass (LP RES); CV = program cutoff + relative
                    // filter freq, at most the maximum filter freq (stored values, 0..198;
                    // assumed), the Mirage's CV curve 1213 Hz x 2^((CV - $7A) / 24); resonance
                    // 0..160 -> 0..127; the filter envelope adds up to 127 cutoff units at its
                    // full level (assumed)
                    const double cv = std::min(double(g.cutoff + c.relFilter), double(c.maxFilter));
                    const double hz = 1213.0 * std::pow(2.0, (cv - 122.0) / 24.0);
                    s.filterMode = 4;
                    s.filterCutoff[0] = cutoffUnits(hz);
                    s.filterCutoff[1] = 150;
                    s.resonance = std::clamp(g.resonance * 127 / 160, 0, 127);
                    s.filterEnvAmount[0] = 127;
                    s.filterEnvAmount[1] = 0;
                    s.filterKeyAmount[0] = g.keyTrack * 16;
                    s.filterKeyAmount[1] = 0;
                    epsEnvelope(s.filterEnv, g.f, false);
                    epsEnvelope(s.ampEnv, g.a, true);
                    // LFO on the pitch (speed as on the panel, depth assumed 1/2 step)
                    s.lfoSpeed = g.lfoFreq;
                    s.lfoDepth = std::clamp(g.lfoDepth * 127 / 99, 0, 127);
                    s.lfoPitchAmount = g.lfoDepth ? 8 : 0;
                    s.lfoDelay = 0;
                    s.lfoDepthModAmount = 0;
                    const int lo = c.topKey + 36, prevTop = i > g.initWs ? w[i - 1].topKey + 37 : 21;
                    s.keyLow = std::clamp(i == g.initWs ? 21 : prevTop, 21, 108);
                    s.keyHigh = std::clamp(i == 7 || lo >= 96 ? 108 : lo, 21, 108);
                    in.waveSamples[slot] = s;
                    wsSlot[i] = slot++;
                }
                l.keyMap[k] = uint8_t(wsSlot[i]);
            }
            mask[p] |= 1 << int(in.layers.size());
            in.layers.push_back(l);
        }
    }
    for (int p = 0; p < 4; ++p) in.patches[p] = mask[p];
    in.keyDownLayers = 0;
    for (int p = 0; p < 4; ++p) in.keyDownLayers |= mask[p];
    in.keyUpLayers = 0;
    // the instrument's file bytes, read back (as a loaded EFE: saveable)
    std::vector<uint8_t> file;
    if (!buildInstrument(in, file, err)) return false;
    return parseInstrument(file.data(), file.size(), in.name, out, err);
}

} // namespace eps
