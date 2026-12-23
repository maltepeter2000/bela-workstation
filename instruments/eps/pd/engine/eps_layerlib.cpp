// eps_layerlib: single layers between instruments, see eps_layerlib.h.
#include "eps_layerlib.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include "eps_record.h"

namespace eps {

namespace {

// the wavesamples a layer plays, each once, in key order
std::vector<int> layerWs(const Instrument &in, int layer) {
    std::vector<int> v;
    if (layer < 0 || layer >= int(in.layers.size())) return v;
    for (uint8_t k : in.layers[size_t(layer)].keyMap)
        if (k && in.waveSamples.count(k) && std::find(v.begin(), v.end(), int(k)) == v.end()) v.push_back(k);
    return v;
}

int freeWs(const Instrument &in, const std::vector<int> &taken) {
    for (int i = 1; i < 128; ++i)
        if (!in.waveSamples.count(i) && std::find(taken.begin(), taken.end(), i) == taken.end()) return i;
    return 0;
}

struct Fnv {
    uint64_t h = 1469598103934665603ull;
    void add(const void *p, size_t n) {
        const auto *b = static_cast<const uint8_t *>(p);
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    }
    void num(long v) { add(&v, sizeof v); }
};

}  // namespace

bool layerIsTranswave(const Instrument &in, int layer) {
    for (int w : layerWs(in, layer))
        if (in.waveSamples.at(w).waveModTypeRaw() == 7) return true;
    return false;
}

long layerWords(const Instrument &in, int layer) {
    long n = 0;
    for (int w : layerWs(in, layer)) {
        const WaveSample *o = in.pcmOwner(in.waveSamples.at(w));
        n += (o ? long(o->pcm.size()) : 0) + 144;
    }
    return n;
}

uint64_t layerHash(const Instrument &in, int layer) {
    Fnv f;
    const std::vector<int> ws = layerWs(in, layer);
    if (layer < 0 || layer >= int(in.layers.size())) return 0;
    for (uint8_t k : in.layers[size_t(layer)].keyMap) {   // the key map by position in ws
        const auto it = std::find(ws.begin(), ws.end(), int(k));
        f.num(k ? long(it - ws.begin()) + 1 : 0);
    }
    for (int w : ws) {
        const WaveSample &s = in.waveSamples.at(w);
        const WaveSample *o = in.pcmOwner(s);
        if (o && !o->pcm.empty()) f.add(o->pcm.data(), o->pcm.size() * sizeof(int16_t));
        f.num(long(s.sampleStart)); f.num(long(s.sampleEnd)); f.num(long(s.loopStart)); f.num(long(s.loopEnd));
        f.num(s.loopMode); f.num(s.rootNote); f.num(s.fineTune); f.num(s.sampleRateIndex);
        for (int r : s.waveModRaw) f.num(r);
    }
    return f.h;
}

uint64_t layerDataHash(const Instrument &in, int layer) {
    Fnv f;
    for (int w : layerWs(in, layer)) {
        const WaveSample &s = in.waveSamples.at(w);
        const WaveSample *o = in.pcmOwner(s);
        if (!o || o->pcm.empty()) continue;
        const size_t a = std::min<size_t>(s.sampleStart, o->pcm.size()), b = std::min<size_t>(size_t(s.sampleEnd) + 1, o->pcm.size());
        if (b > a) f.add(o->pcm.data() + a, (b - a) * sizeof(int16_t));
        f.num(-1);                                   // (between the wavesamples)
    }
    return f.h;
}

bool importLayer(Instrument &dst, const Instrument &src, int srcLayer, int at, int &selLayer, int &selWs,
                 std::string &err) {
    if (srcLayer < 0 || srcLayer >= int(src.layers.size())) { err = "NO LAYER"; return false; }
    const int nl = int(dst.layers.size());
    if (at >= nl) { err = "NO LAYER"; return false; }
    if (at < 0 && nl >= 8) { err = "8 LAYERS"; return false; }
    const std::vector<int> from = layerWs(src, srcLayer);
    // REPLACE: the old layer's wavesamples go (not while another layer plays copies of them)
    std::vector<int> gone;
    if (at >= 0) {
        gone = layerWs(dst, at);
        for (int l = 0; l < nl; ++l) {
            if (l == at) continue;
            for (int w : layerWs(dst, l)) {
                if (std::find(gone.begin(), gone.end(), w) != gone.end()) { err = "WS IN OTHER LAYER"; return false; }
                const WaveSample *o = dst.pcmOwner(dst.waveSamples.at(w));
                if (o && std::find(gone.begin(), gone.end(), o->index) != gone.end()) { err = "WS HAS COPIES"; return false; }
            }
        }
    }
    {   // the memory (the EPS-16 PLUS's 2 MB: what stays and what comes)
        long used = 0;
        for (const auto &kv : dst.waveSamples) {
            if (std::find(gone.begin(), gone.end(), kv.first) != gone.end()) continue;
            used += long(kv.second.pcm.size()) + 144;
        }
        if (used + layerWords(src, srcLayer) > kSampleMemoryWords) { err = "MEMORY FULL"; return false; }
    }
    for (int w : gone) dst.waveSamples.erase(w);
    // the wavesamples, each with its own data (a copy in src takes its owner's samples: its
    // points count from there)
    std::vector<std::pair<int, int>> map;            // src -> dst
    std::vector<int> taken;
    for (int w : from) {
        const int idx = freeWs(dst, taken);
        if (!idx) { err = "127 WAVESAMPLES"; return false; }
        taken.push_back(idx);
        map.push_back({w, idx});
    }
    const int pos = at >= 0 ? at : nl;
    for (const auto &m : map) {
        const WaveSample &s = src.waveSamples.at(m.first);
        const WaveSample *own = src.pcmOwner(s);
        WaveSample c = s;
        c.index = m.second;
        c.fileOffset = 0;
        c.imageWord = 0;
        c.copyOfWaveSample = 0;
        c.copyOfLayer = 0;
        c.pcm = own ? own->pcm : std::vector<int16_t>();
        dst.waveSamples[m.second] = std::move(c);
    }
    Layer l = src.layers[size_t(srcLayer)];
    l.fileOffset = 0;
    l.index = pos + 1;
    for (uint8_t &k : l.keyMap) {
        int to = 0;
        for (const auto &m : map) if (m.first == k) to = m.second;
        k = uint8_t(to);
    }
    // its pitch table: into a free table of dst (or one that holds the same), else STANDARD
    if (l.pitchTable >= 2 && l.pitchTable <= 9) {
        const PitchTable &t = src.pitchTables[l.pitchTable - 2];
        int slot = -1;
        for (int i = 0; i < 8 && slot < 0; ++i)
            if (dst.pitchTables[i].used && !std::memcmp(dst.pitchTables[i].key, t.key, sizeof t.key)) slot = i;
        for (int i = 0; i < 8 && slot < 0; ++i)
            if (!dst.pitchTables[i].used) slot = i;
        if (!t.used) l.pitchTable = 0;
        else if (slot < 0) l.pitchTable = 0;
        else {
            dst.pitchTables[slot] = t;
            dst.pitchTablesSet = true;
            l.pitchTable = slot + 2;
        }
    }
    if (at >= 0) dst.layers[size_t(at)] = l;     // in its place: the patches and key up/down stay
    else {
        dst.layers.push_back(l);
        dst.patches[0] |= 1 << pos;                  // as NEW LAYER: patch 00, key down
        dst.keyDownLayers |= 1 << pos;
    }
    updateKeyRanges(dst, pos);
    selLayer = pos;
    selWs = map.empty() ? 0 : map.front().second;
    return true;
}

bool layerAlone(const Instrument &src, int layer, const std::string &name, Instrument &out, std::string &err) {
    newInstrument(out);
    out.name = name;
    out.keyLow = src.keyLow;
    out.keyHigh = src.keyHigh;
    out.transpose = src.transpose;
    out.layers.push_back(newLayer(1));
    int sl = 0, sw = 0;
    return importLayer(out, src, layer, 0, sl, sw, err);
}

}  // namespace eps
