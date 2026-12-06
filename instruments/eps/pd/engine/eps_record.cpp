// eps_record.cpp — see eps_record.h.
#include "eps_record.h"

#include <algorithm>
#include <cmath>

namespace eps {

namespace {

constexpr int kFirst = Layer::kFirstNote;   // key 0 of the key map = A0 (MIDI 21)
constexpr int kKeys = 88;
constexpr int kTail = 8;                    // the OS puts 8 zero samples after a recording

bool inLayer(const Layer &l, int ws) {
    for (uint8_t k : l.keyMap) if (k == ws) return true;
    return false;
}

int freeIndex(const Instrument &in) {
    for (int i = 1; i < 128; ++i) if (!in.waveSamples.count(i)) return i;
    return 0;
}

void setPoints(WaveSample &w, uint32_t n, bool keepLoop) {
    w.rawStart = 0;
    w.rawEnd = n << 9;
    if (!keepLoop || (w.rawLoopEnd >> 9) > n || w.rawLoopStart > w.rawLoopEnd) {
        w.rawLoopStart = 0;
        w.rawLoopEnd = n << 9;
    }
    w.sampleStart = 0;
    w.sampleEnd = n;
    w.loopStart = w.rawLoopStart >> 9;
    w.loopEnd = (w.rawLoopEnd >> 9) + ((w.rawLoopEnd >> 5) & 0xF);
}

} // namespace

std::vector<int16_t> resampleRecording(const std::vector<float> &in, double from, double to, bool filter) {
    std::vector<int16_t> out;
    if (in.empty() || from <= 0 || to <= 0) return out;
    const double ratio = from / to;                         // input samples per output sample
    if (!filter) {
        const size_t n = size_t(std::floor(double(in.size() - 1) / ratio)) + 1;
        out.resize(n);
        for (size_t j = 0; j < n; ++j) {
            const double c = double(j) * ratio;
            const size_t k = size_t(c);
            const double f = c - double(k);
            const double v = k + 1 < in.size() ? in[k] * (1.0 - f) + in[k + 1] * f : in[k];
            out[j] = int16_t(std::lround(std::clamp(v, -1.0, 32767.0 / 32768.0) * 32768.0));
        }
        return out;
    }
    const double fc = 0.45 * std::min(1.0, to / from);      // cutoff, cycles per input sample
    const int half = int(std::ceil(16.0 / (2.0 * fc)));     // 16 zero crossings each side
    const size_t n = size_t(std::floor(double(in.size()) / ratio));
    out.resize(n);
    for (size_t j = 0; j < n; ++j) {
        const double c = double(j) * ratio;
        const long k0 = long(std::floor(c));
        double acc = 0, norm = 0;
        for (long k = k0 - half + 1; k <= k0 + half; ++k) {
            const double t = c - double(k);
            const double x = 2.0 * fc * t;
            const double sinc = std::fabs(x) < 1e-9 ? 1.0 : std::sin(M_PI * x) / (M_PI * x);
            const double win = 0.42 + 0.5 * std::cos(M_PI * t / half) + 0.08 * std::cos(2 * M_PI * t / half);
            const double h = std::fabs(t) >= half ? 0.0 : sinc * win;
            norm += h;
            if (k >= 0 && k < long(in.size())) acc += h * in[size_t(k)];
        }
        const double v = norm > 0 ? acc / norm : 0.0;
        out[j] = int16_t(std::lround(std::clamp(v, -1.0, 32767.0 / 32768.0) * 32768.0));
    }
    return out;
}

long freeWords(const Instrument &in) {
    long used = long(in.image.size());
    if (used == 0)
        for (const auto &kv : in.waveSamples) used += long(kv.second.pcm.size()) + 144;
    return std::max(0L, kSampleMemoryWords - used);
}

void updateKeyRanges(Instrument &in, int layer) {
    if (layer < 0 || layer >= int(in.layers.size())) return;
    const Layer &l = in.layers[size_t(layer)];
    for (auto &kv : in.waveSamples) {
        int lo = -1, hi = -1;
        for (int k = 0; k < kKeys; ++k)
            if (l.keyMap[k] == kv.first) { if (lo < 0) lo = k; hi = k; }
        if (lo >= 0) { kv.second.keyLow = kFirst + lo; kv.second.keyHigh = kFirst + hi; }
    }
}

void splitAtRoot(Instrument &in, int layer, int ws) {
    if (layer < 0 || layer >= int(in.layers.size())) return;
    auto it = in.waveSamples.find(ws);
    if (it == in.waveSamples.end()) return;
    Layer &l = in.layers[size_t(layer)];
    const int r = it->second.rootNote;
    int below = -1, above = 1000;
    for (const auto &kv : in.waveSamples) {
        if (kv.first == ws || !inLayer(l, kv.first)) continue;
        const int o = kv.second.rootNote;
        if (o < r) below = std::max(below, o);
        if (o > r) above = std::min(above, o);
    }
    const int lo = below < 0 ? kFirst : (below + r) / 2 + 1;
    const int hi = above > 127 ? kFirst + kKeys - 1 : (r + above) / 2;
    for (int k = std::max(lo, kFirst); k <= std::min(hi, kFirst + kKeys - 1); ++k) l.keyMap[k - kFirst] = uint8_t(ws);
    updateKeyRanges(in, layer);
}

void setKeyRange(Instrument &in, int layer, int ws, int lo, int hi) {
    if (layer < 0 || layer >= int(in.layers.size()) || !in.waveSamples.count(ws)) return;
    Layer &l = in.layers[size_t(layer)];
    lo = std::clamp(lo, kFirst, kFirst + kKeys - 1) - kFirst;
    hi = std::clamp(hi, kFirst, kFirst + kKeys - 1) - kFirst;
    if (lo > hi) std::swap(lo, hi);
    int oldLo = -1, oldHi = -1;
    for (int k = 0; k < kKeys; ++k)
        if (l.keyMap[k] == ws) { if (oldLo < 0) oldLo = k; oldHi = k; }
    if (oldLo >= 0) {
        const uint8_t below = oldLo > 0 && l.keyMap[oldLo - 1] != ws ? l.keyMap[oldLo - 1] : 0;
        const uint8_t above = oldHi < kKeys - 1 && l.keyMap[oldHi + 1] != ws ? l.keyMap[oldHi + 1] : 0;
        for (int k = oldLo; k < lo; ++k) if (l.keyMap[k] == ws) l.keyMap[k] = below;
        for (int k = hi + 1; k <= oldHi; ++k) if (l.keyMap[k] == ws) l.keyMap[k] = above;
    }
    for (int k = lo; k <= hi; ++k) l.keyMap[k] = uint8_t(ws);
    updateKeyRanges(in, layer);
}

int placeRecording(Instrument &in, RecordDest dest, int layer, int ws, const std::vector<int16_t> &pcm,
                   int rateIndex, int root, int &layerOut, std::string &err) {
    layerOut = layer;
    if (pcm.empty()) { err = "nothing recorded"; return 0; }
    if (dest == RecordDest::NewInstrument) {
        newInstrument(in);
        in.layers.push_back(newLayer(1));
        layer = 0;
        dest = RecordDest::NewLayer;
        in.layers[0].index = 1;
    } else if (dest == RecordDest::NewLayer) {
        if (in.layers.size() >= 8) { err = "8 layers already"; return 0; }
        in.layers.push_back(newLayer(int(in.layers.size()) + 1));
        layer = int(in.layers.size()) - 1;
        in.patches[0] |= 1 << layer;
        in.keyDownLayers |= 1 << layer;
    }
    if (dest != RecordDest::NewInstrument && dest != RecordDest::NewLayer &&
        (layer < 0 || layer >= int(in.layers.size()))) { err = "no such layer"; return 0; }
    layerOut = layer;
    const uint32_t n = uint32_t(pcm.size());
    if (dest == RecordDest::Replace) {
        auto it = in.waveSamples.find(ws);
        if (it == in.waveSamples.end()) { err = "no wavesample to replace"; return 0; }
        WaveSample &w = it->second;
        w.copyOfWaveSample = 0;
        w.copyOfLayer = 0;
        w.pcm = pcm;
        w.pcm.resize(pcm.size() + kTail, 0);
        w.sampleRateIndex = rateIndex;
        w.sampleRate = sampleRateOfIndex(rateIndex);
        w.rootNote = root;
        setPoints(w, n, true);
        return ws;
    }
    const int idx = freeIndex(in);
    if (!idx) { err = "127 wavesamples already"; return 0; }
    WaveSample w = newWaveSample(idx);
    w.pcm = pcm;
    w.pcm.resize(pcm.size() + kTail, 0);
    w.sampleRateIndex = rateIndex;
    w.sampleRate = sampleRateOfIndex(rateIndex);
    w.rootNote = root;
    setPoints(w, n, false);
    in.waveSamples[idx] = std::move(w);
    setKeyRange(in, layer, idx, 21, 108);      // A0 to C8, as the EPS does
    return idx;
}

bool buildAutoSample(Instrument &in, const std::vector<AutoTake> &takes,
                     const std::vector<std::pair<int, int>> &vel, int rateIndex,
                     const std::string &name, std::string &err) {
    if (vel.empty() || vel.size() > 8) { err = "1 to 8 layers"; return false; }
    if (takes.empty()) { err = "nothing recorded"; return false; }
    if (takes.size() > 127) { err = "127 wavesamples at most"; return false; }
    long words = 0;
    for (const AutoTake &t : takes) words += long(t.pcm.size()) + kTail;
    if (words > kSampleMemoryWords - 300) { err = "memory full"; return false; }
    newInstrument(in);
    in.name = name.substr(0, 12);
    const int mask = (1 << int(vel.size())) - 1;
    for (int &p : in.patches) p = mask;
    in.keyDownLayers = mask;
    for (size_t l = 0; l < vel.size(); ++l) {
        Layer ly = newLayer(int(l) + 1);
        ly.velocityLow = std::clamp(vel[l].first, 0, 127);
        ly.velocityHigh = std::clamp(vel[l].second, 0, 127);
        in.layers.push_back(ly);
    }
    for (const AutoTake &t : takes) {
        if (t.pcm.empty() || t.layer < 0 || t.layer >= int(in.layers.size())) continue;
        const int idx = freeIndex(in);
        if (!idx) { err = "127 wavesamples already"; return false; }
        WaveSample w = newWaveSample(idx);
        w.pcm = t.pcm;
        w.pcm.resize(t.pcm.size() + kTail, 0);
        w.sampleRateIndex = rateIndex;
        w.sampleRate = sampleRateOfIndex(rateIndex);
        w.rootNote = t.root;
        setPoints(w, uint32_t(t.pcm.size()), false);
        in.waveSamples[idx] = std::move(w);
        setKeyRange(in, t.layer, idx, t.lo, t.hi);
    }
    return true;
}

std::vector<uint32_t> findChops(const std::vector<int16_t> &pcm, double rate, int sens, int limit) {
    std::vector<uint32_t> cuts{0};
    const size_t n = pcm.size();
    limit = std::clamp(limit, 2, 32);
    sens = std::clamp(sens, 1, 10);
    const size_t hop = std::max<size_t>(16, size_t(rate * 0.005));          // 5 ms frames
    if (n < hop * 4) return cuts;
    std::vector<double> e;                                                   // energy per frame
    for (size_t i = 0; i + hop <= n; i += hop) {
        double s = 0;
        for (size_t j = 0; j < hop; ++j) s += double(pcm[i + j]) * pcm[i + j];
        e.push_back(s / double(hop) + 1.0);
    }
    const double peak = *std::max_element(e.begin(), e.end());
    const double floorE = peak * 1e-5;                                       // -50 dB
    const double riseDb = 3.0 + (10 - sens) * 2.0;                          // sens 10: 3 dB .. 1: 21 dB
    const double rise = std::pow(10.0, riseDb / 10.0);
    const size_t gap = std::max<size_t>(1, size_t(0.05 * rate / double(hop)));   // 50 ms apart
    struct On { size_t frame; double strength; };
    std::vector<On> on;
    for (size_t f = 3; f < e.size(); ++f) {
        const double before = (e[f - 1] + e[f - 2] + e[f - 3]) / 3.0;
        if (e[f] < floorE || e[f] < before * rise) continue;
        const double st = e[f] / before;
        if (!on.empty() && f - on.back().frame < gap) {                      // the stronger of two close ones
            if (st > on.back().strength) on.back() = {f, st};
            continue;
        }
        if (f < gap) continue;                                               // the start is cut 0
        on.push_back({f, st});
    }
    std::sort(on.begin(), on.end(), [](const On &a, const On &b) { return a.strength > b.strength; });
    if (on.size() > size_t(limit - 1)) on.resize(size_t(limit - 1));
    for (const On &o : on) {
        // back to the zero crossing before the frame (at most 5 ms)
        size_t c = o.frame * hop;
        for (size_t k = 0; k < hop && c > 1; ++k, --c)
            if ((pcm[c - 1] <= 0 && pcm[c] > 0) || (pcm[c - 1] >= 0 && pcm[c] < 0)) break;
        cuts.push_back(uint32_t(c));
    }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    return cuts;
}

int placeChop(Instrument &in, int layer, bool replace, const std::vector<int16_t> &pcm, int rateIndex,
              int root, int sens, int limit, int &count, std::string &err) {
    count = 0;
    if (pcm.empty()) { err = "nothing recorded"; return 0; }
    if (layer == -1) {                   // into a new layer
        if (in.layers.size() >= 8) { err = "8 layers already"; return 0; }
        in.layers.push_back(newLayer(int(in.layers.size()) + 1));
        layer = int(in.layers.size()) - 1;
        in.patches[0] |= 1 << layer;
        in.keyDownLayers |= 1 << layer;
    }
    if (layer < 0 || layer >= int(in.layers.size())) { err = "no such layer"; return 0; }
    Layer &L = in.layers[size_t(layer)];
    if (replace) {                       // the layer's copies and what they copy go
        std::vector<int> gone;
        for (const auto &kv : in.waveSamples) {
            bool here = false;
            for (uint8_t k : L.keyMap) if (k == kv.first) here = true;
            if (here && kv.second.copyOfWaveSample) {
                gone.push_back(kv.first);
                gone.push_back(kv.second.copyOfWaveSample);
            }
        }
        for (int g : gone) {
            in.waveSamples.erase(g);
            for (Layer &l : in.layers) for (uint8_t &k : l.keyMap) if (k == g) k = 0;
        }
    }
    const double rate = sampleRateOfIndex(rateIndex);
    std::vector<uint32_t> cuts = findChops(pcm, rate, sens, limit);
    const uint32_t n = uint32_t(pcm.size());
    root = std::clamp(root, 21, 108);
    const int keys = 108 - root + 1;
    if (int(cuts.size()) > keys) cuts.resize(size_t(keys));
    int first = 0;
    for (size_t i = 0; i < cuts.size(); ++i) {
        const int idx = freeIndex(in);
        if (!idx) { if (!first) { err = "127 wavesamples already"; return 0; } break; }
        const uint32_t a = cuts[i], b = i + 1 < cuts.size() ? cuts[i + 1] : n;
        WaveSample w = newWaveSample(idx);
        w.sampleRateIndex = rateIndex;
        w.sampleRate = sampleRateOfIndex(rateIndex);
        w.rootNote = root + int(i);
        if (!first) {
            w.pcm = pcm;
            w.pcm.resize(pcm.size() + kTail, 0);
        } else {
            w.copyOfWaveSample = first;
            w.copyOfLayer = layer;
        }
        w.rawStart = a << 9;
        w.rawEnd = b << 9;
        w.rawLoopStart = a << 9;
        w.rawLoopEnd = b << 9;
        w.sampleStart = a;
        w.sampleEnd = b;
        w.loopStart = a;
        w.loopEnd = b;
        in.waveSamples[idx] = std::move(w);
        L.keyMap[size_t(root + int(i) - Layer::kFirstNote)] = uint8_t(idx);
        if (!first) first = idx;
        ++count;
    }
    updateKeyRanges(in, layer);
    return first;
}

} // namespace eps
