// eps_wave.cpp — see eps_wave.h. The algorithms follow the descriptions in the
// Musician's Manual (fade zone, scale depth, ranges, the messages); the EPS's own code
// is not known, so results are alike, not bit-identical.
#include "eps_wave.h"
#include "eps_record.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace eps {

namespace {

constexpr int kTail = 8;   // zero samples after the data, as the OS writes them

int16_t clip(double v) { return int16_t(std::lround(std::clamp(v, -32768.0, 32767.0))); }

// Gain curve of a fade: f(0) = 0, f(1) = 1, f(0.5) = -depth dB (6 dB linear, 3 dB equal power).
double curve(double t, int depth) {
    t = std::clamp(t, 0.0, 1.0);
    const double p = scaleDepthDb(depth) / (20.0 * std::log10(2.0));
    return std::pow(t, p);
}

WaveSample *ownerOf(Instrument &in, WaveSample &w) {
    return const_cast<WaveSample *>(in.pcmOwner(w));
}

bool hasCopies(const Instrument &in, int owner) {
    for (const auto &kv : in.waveSamples)
        if (kv.first != owner && kv.second.copyOfWaveSample) {
            const WaveSample *o = in.pcmOwner(kv.second);
            if (o && o->index == owner) return true;
        }
    return false;
}

int freeIndex(const Instrument &in) {
    for (int i = 1; i < 128; ++i) if (!in.waveSamples.count(i)) return i;
    return 0;
}

int layerOfWs(const Instrument &in, int ws) {
    for (size_t l = 0; l < in.layers.size(); ++l)
        for (uint8_t k : in.layers[l].keyMap) if (k == ws) return int(l);
    return 0;
}

void syncPoints(WaveSample &w) {
    w.sampleStart = w.rawStart >> 9;
    w.sampleEnd = w.rawEnd >> 9;
    w.loopStart = w.rawLoopStart >> 9;
    w.loopEnd = (w.rawLoopEnd >> 9) + ((w.rawLoopEnd >> 5) & 0xF);
}

struct Pts { long ss, se, ls, le; };
Pts points(const WaveSample &w) {
    return {long(w.rawStart >> 9), long(w.rawEnd >> 9), long(w.rawLoopStart >> 9), long(w.rawLoopEnd >> 9)};
}

bool range(const WaveSample &w, WaveRange r, long n, long &lo, long &hi, std::string &err) {
    const Pts p = points(w);
    switch (r) {
        case WaveRange::Sample: lo = p.ss; hi = p.se; break;
        case WaveRange::Loop: lo = p.ls; hi = p.le; break;
        case WaveRange::StartToLoop: lo = p.ss; hi = p.ls; break;
        case WaveRange::LoopToEnd: lo = p.le; hi = p.se; break;
    }
    lo = std::clamp(lo, 0L, n);
    hi = std::clamp(hi, 0L, n);
    if (hi <= lo) { err = "DATA RANGE TOO SMALL"; return false; }
    return true;
}

// The loop cross fades. old: the data before; d: written.
bool crossFade(WaveCmd cmd, const WaveSample &w, std::vector<int16_t> &d, const WaveArgs &a, std::string &err) {
    const Pts p = points(w);
    const long n = long(d.size());
    if (p.le <= p.ls + 1 || p.le >= n) { err = "NO LOOP"; return false; }
    const long L = p.le - p.ls;
    const std::vector<int16_t> old = d;
    if (cmd == WaveCmd::BowtieXFade) {
        const long H = std::max(1L, L * std::clamp(a.zone, 1, 50) / 100);
        if (p.le + H > std::min(p.se, n - 1)) { err = "DECREMENT LOOPEND"; return false; }
        if (p.ls - H < p.ss) { err = "INCREMENT LOOPSTART"; return false; }
        // around both points the same blend of the data at loop end and at loop start:
        // before loop end it goes from the end's data towards the start's, after loop
        // start it continues there, so the jump from end to start joins one curve.
        for (long i = -H; i < H; ++i) {
            const double t = double(i + H) / double(2 * H);
            const double m = old[size_t(p.le + i)] * curve(1.0 - t, a.depth) + old[size_t(p.ls + i)] * curve(t, a.depth);
            if (i < 0) d[size_t(p.le + i)] = clip(m);
            else d[size_t(p.ls + i)] = clip(m);
        }
        return true;
    }
    const long F = cmd == WaveCmd::EnsembleXFade ? L : std::max(1L, L * std::clamp(a.zone, 1, 99) / 100);
    if (cmd != WaveCmd::ReverseXFade && p.ls - F < p.ss) { err = "INCREMENT LOOPSTART"; return false; }
    // the end of the loop fades into the data that leads up to loop start (reverse: the
    // data after loop start, backwards), so at loop end it is where loop start is
    for (long i = 0; i <= F; ++i) {
        const double t = double(i) / double(F);
        const long other = cmd == WaveCmd::ReverseXFade ? p.ls + (F - i) : p.ls - F + i;
        const double v = old[size_t(p.le - F + i)] * curve(1.0 - t, a.depth) + old[size_t(other)] * curve(t, a.depth);
        d[size_t(p.le - F + i)] = clip(v);
    }
    return true;
}

// In-place radix-2 FFT (n a power of two), inverse with inv.
void fft(std::vector<double> &re, std::vector<double> &im, bool inv) {
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double a = 2.0 * M_PI / double(len) * (inv ? 1.0 : -1.0);
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) {
                const double cr = std::cos(a * double(k)), ci = std::sin(a * double(k));
                const size_t u = i + k, v = i + k + len / 2;
                const double xr = re[v] * cr - im[v] * ci, xi = re[v] * ci + im[v] * cr;
                re[v] = re[u] - xr; im[v] = im[u] - xi;
                re[u] += xr; im[u] += xi;
            }
    }
    if (inv) for (size_t i = 0; i < n; ++i) { re[i] /= double(n); im[i] /= double(n); }
}

// The commands that change the length of the data: the points of the wavesample move with it.
void shiftAfter(WaveSample &w, long at, long by) {
    auto mv = [at, by](uint32_t &r) {
        if (long(r >> 9) >= at) r = uint32_t(std::max(0L, long(r >> 9) + by)) << 9 | (r & 0x1FF);
    };
    mv(w.rawStart); mv(w.rawEnd); mv(w.rawLoopStart); mv(w.rawLoopEnd);
    syncPoints(w);
}

namespace {

// ---- MAKE TRANSWAVE ------------------------------------------------------------------
// The period (samples) of the data around its middle: the normalized autocorrelation's
// first strong peak, 30 Hz .. 2 kHz; 0 if none.
double findPeriod(const int16_t *d, long n, double rate) {
    const long minLag = std::max(2L, long(rate / 2000.0)), maxLag = long(rate / 30.0);
    const long win = std::min(n / 2, maxLag * 3);
    if (win < maxLag + 8 || n < win + maxLag) {
        if (n < 4 * minLag) return 0;
    }
    const long from = std::max(0L, n / 2 - (win + maxLag) / 2);
    const long w = std::min(win, n - from - maxLag);
    if (w < 16) return 0;
    std::vector<double> r(size_t(maxLag + 2), 0.0);
    double e0 = 0;
    for (long i = 0; i < w; ++i) e0 += double(d[from + i]) * d[from + i];
    if (e0 <= 0) return 0;
    double best = 0;
    long bestLag = 0;
    for (long lag = minLag; lag <= maxLag; ++lag) {
        double c = 0, e1 = 0;
        for (long i = 0; i < w; ++i) { c += double(d[from + i]) * d[from + i + lag]; e1 += double(d[from + i + lag]) * d[from + i + lag]; }
        r[size_t(lag)] = e1 > 0 ? c / std::sqrt(e0 * e1) : 0;
    }
    // the first peak above 0.9 of the highest (avoids octave errors)
    for (long lag = minLag; lag <= maxLag; ++lag) best = std::max(best, r[size_t(lag)]);
    if (best < 0.3) return 0;
    for (long lag = minLag + 1; lag < maxLag; ++lag)
        if (r[size_t(lag)] >= 0.9 * best && r[size_t(lag)] >= r[size_t(lag - 1)] && r[size_t(lag)] >= r[size_t(lag + 1)]) {
            bestLag = lag;
            break;
        }
    if (!bestLag) return 0;
    // parabolic peak
    const double y0 = r[size_t(bestLag - 1)], y1 = r[size_t(bestLag)], y2 = r[size_t(bestLag + 1)];
    const double den = y0 - 2 * y1 + y2;
    return double(bestLag) + (den != 0 ? 0.5 * (y0 - y2) / den : 0.0);
}

double sampleAt(const int16_t *d, long n, double x) {          // linear
    if (x <= 0) return d[0];
    const long i = long(x);
    if (i >= n - 1) return d[n - 1];
    const double f = x - double(i);
    return d[i] * (1.0 - f) + d[i + 1] * f;
}

// MORPH: the loops (one wave each) of the layer's wavesamples in key order (the first five), their harmonics
// interpolated over the waves of the transwave: the magnitudes linearly, the phases along the way from one
// wave's to the next (each harmonic as a vector, rescaled to the interpolated magnitude), so every source
// wave comes out with its own shape and the waves between keep a natural peak (no buzz from mixed phases).
bool morphCycles(const Instrument &in, int layer, const std::vector<int> &chosen, int C, int frames,
                 std::vector<double> &out, std::string &err) {
    std::vector<int> wss = chosen;
    if (wss.empty()) {
        if (layer < 0 || layer >= int(in.layers.size())) { err = "NO LAYER"; return false; }
        for (uint8_t k : in.layers[size_t(layer)].keyMap)
            if (k && std::find(wss.begin(), wss.end(), int(k)) == wss.end()) wss.push_back(k);
    }
    if (wss.size() < 2) { err = "2 WAVESAMPLES NEEDED"; return false; }
    if (wss.size() > 5) wss.resize(5);                     // up to five waves (the lowest keys)
    struct Spec { std::vector<double> re, im, mag; };
    std::vector<Spec> specs;
    for (int ws : wss) {
        auto it = in.waveSamples.find(ws);
        if (it == in.waveSamples.end()) continue;
        const WaveSample &w = it->second;
        const WaveSample *own = in.pcmOwner(w);
        if (!own || own->pcm.empty()) continue;
        long ls = long(w.loopStart), le = long(w.loopEnd);
        if (le - ls < 4) { ls = long(w.sampleStart); le = long(w.sampleEnd); }   // no loop: the whole
        le = std::min<long>(le, long(own->pcm.size()));
        if (le - ls < 4) continue;
        Spec sp;
        sp.re.assign(size_t(C), 0.0);
        sp.im.assign(size_t(C), 0.0);
        for (int i = 0; i < C; ++i)
            sp.re[size_t(i)] = sampleAt(own->pcm.data() + ls, le - ls, double(le - ls) * double(i) / double(C));
        fft(sp.re, sp.im, false);
        sp.mag.assign(size_t(C / 2), 0.0);
        for (int h = 1; h < C / 2; ++h)
            sp.mag[size_t(h)] = std::sqrt(sp.re[size_t(h)] * sp.re[size_t(h)] + sp.im[size_t(h)] * sp.im[size_t(h)]);
        specs.push_back(std::move(sp));
    }
    if (specs.size() < 2) { err = "2 WAVESAMPLES NEEDED"; return false; }
    out.assign(size_t(frames) * size_t(C), 0.0);
    for (int f = 0; f < frames; ++f) {
        const double t = double(f) / double(frames - 1) * double(specs.size() - 1);
        const size_t i = std::min(size_t(t), specs.size() - 2);
        const double fr = t - double(i);
        const Spec &a = specs[i], &b = specs[i + 1];
        std::vector<double> cr(static_cast<size_t>(C), 0.0), ci(static_cast<size_t>(C), 0.0);
        for (int h = 1; h < C / 2; ++h) {
            const size_t k = size_t(h);
            const double m = a.mag[k] * (1.0 - fr) + b.mag[k] * fr;
            double r = a.re[k] * (1.0 - fr) + b.re[k] * fr, q = a.im[k] * (1.0 - fr) + b.im[k] * fr;
            double len = std::sqrt(r * r + q * q);
            if (len < 1e-9 * (m + 1e-30)) {                 // opposite phases: the stronger one's
                const Spec &s = a.mag[k] * (1.0 - fr) >= b.mag[k] * fr ? a : b;
                r = s.re[k]; q = s.im[k]; len = std::sqrt(r * r + q * q);
            }
            if (len <= 0.0) continue;
            cr[k] = r / len * m;
            ci[k] = q / len * m;
            cr[size_t(C) - k] = cr[k];
            ci[size_t(C) - k] = -ci[k];
        }
        fft(cr, ci, true);
        for (int k = 0; k < C; ++k) out[size_t(f) * size_t(C) + size_t(k)] = cr[size_t(k)];
    }
    return true;
}

bool makeTranswave(const Instrument &in, int layer, WaveSample &w, std::vector<int16_t> &d, const WaveArgs &a,
                   std::string &err) {
    const long ss = long(w.sampleStart), se = std::min<long>(long(w.sampleEnd), long(d.size()));
    if (se - ss < 64) { err = "DATA RANGE TOO SMALL"; return false; }
    const int16_t *src = d.data() + ss;
    const long n = se - ss;
    const double rate = w.sampleRate ? w.sampleRate : sampleRateOfIndex(w.sampleRateIndex);
    const int frames = std::clamp(a.twFrames, 8, 64);
    const int C = 128 << std::clamp(a.twCycle, 0, 2);
    std::vector<double> out(size_t(frames) * size_t(C), 0.0);
    if (a.twMode == 2) {
        if (!morphCycles(in, layer, a.morphWs, C, frames, out, err)) return false;
    } else {
    double P = findPeriod(src, n, rate);
    if (P <= 0) P = rate / (440.0 * std::exp2((w.rootNote - 69) / 12.0));   // its root key
    const int K = 4;                                            // periods per analysis window
    if (double(n) < P * (a.twMode ? K : 1) + 2) { err = "SAMPLE TOO SHORT"; return false; }
    std::vector<double> phase0;                                 // SPECTRAL: the first frame's phases for all
    // the frames over the part that sounds: from the first to the last 10 ms above a quarter
    // of the loudest (no silent start, no fading tail)
    const long need = long(P * (a.twMode ? K : 1)) + 2;
    long lo = 0, hi = n - need;
    {
        const long win = std::max(16L, long(rate * 0.01));
        std::vector<double> e;
        for (long i = 0; i + win <= n; i += win) {
            double q = 0;
            for (long j = 0; j < win; ++j) q += double(src[i + j]) * src[i + j];
            e.push_back(q);
        }
        const double top = e.empty() ? 0 : *std::max_element(e.begin(), e.end());
        long first = -1, last = -1;
        for (size_t k = 0; k < e.size(); ++k)
            if (e[k] >= top * 0.0625) { if (first < 0) first = long(k); last = long(k); }   // -12 dB
        if (first >= 0) {
            lo = std::min(first * win, hi);
            hi = std::max(lo, std::min(hi, (last + 1) * win - need));
        }
    }
    const double span = double(hi - lo);
    for (int f = 0; f < frames; ++f) {
        double at = double(lo) + span * double(f) / double(frames - 1);
        double *cyc = &out[size_t(f) * size_t(C)];
        if (!a.twMode) {
            // RAW: the cycle from the next rising zero crossing, stretched to C samples
            long z = long(at);
            for (long k = 0; k < long(P) && z + 1 < n; ++k, ++z)
                if (src[z] <= 0 && src[z + 1] > 0) break;
            at = std::min(double(z), double(hi));
            for (int i = 0; i < C; ++i) cyc[i] = sampleAt(src, n, at + P * double(i) / double(C));
        } else {
            // SPECTRAL: K periods stretched to K*C samples (harmonic h on bin K*h), Hann window,
            // the harmonics' magnitudes, one set of phases, one cycle back
            const int N = K * C;
            std::vector<double> re(static_cast<size_t>(N)), im(static_cast<size_t>(N), 0.0);
            for (int i = 0; i < N; ++i) {
                const double win = 0.5 - 0.5 * std::cos(2.0 * M_PI * double(i) / double(N));
                re[size_t(i)] = win * sampleAt(src, n, at + P * double(i) / double(C));
            }
            fft(re, im, false);
            std::vector<double> cr(static_cast<size_t>(C), 0.0), ci(static_cast<size_t>(C), 0.0);
            if (phase0.empty()) phase0.assign(size_t(C / 2), 0.0);
            for (int h = 1; h < C / 2; ++h) {
                const size_t b = size_t(K * h);
                const double mag = std::sqrt(re[b] * re[b] + im[b] * im[b]) * 4.0 / double(N);
                if (f == 0) phase0[size_t(h)] = std::atan2(im[b], re[b]);
                const double ph = phase0[size_t(h)];
                cr[size_t(h)] = mag * std::cos(ph) * double(C) / 2.0;
                ci[size_t(h)] = mag * std::sin(ph) * double(C) / 2.0;
                cr[size_t(C - h)] = cr[size_t(h)];
                ci[size_t(C - h)] = -ci[size_t(h)];
            }
            fft(cr, ci, true);
            for (int i = 0; i < C; ++i) cyc[i] = cr[size_t(i)];
        }
        // no DC, the ends meet
        double mean = 0;
        for (int i = 0; i < C; ++i) mean += cyc[i];
        mean /= C;
        for (int i = 0; i < C; ++i) cyc[i] -= mean;
    }
    }
    // every wave to the same loudness (the timbre changes, not the level)
    for (int f = 0; f < frames; ++f) {
        double *cyc = &out[size_t(f) * size_t(C)], q = 0;
        for (int i = 0; i < C; ++i) q += cyc[i] * cyc[i];
        const double rms = std::sqrt(q / C);
        if (rms > 1e-6) for (int i = 0; i < C; ++i) cyc[i] /= rms;
    }
    double peak = 1e-9;
    for (double v : out) peak = std::max(peak, std::abs(v));
    const double g = 0.9 * 32767.0 / peak;
    std::vector<int16_t> t(out.size());
    for (size_t i = 0; i < out.size(); ++i) t[i] = int16_t(std::lround(std::clamp(out[i] * g, -32767.0, 32767.0)));
    t.resize(t.size() + 8, 0);
    d.swap(t);
    const uint32_t total = uint32_t(frames) * uint32_t(C);
    w.rawStart = 0;
    w.rawEnd = total << 9;
    w.rawLoopStart = 0;
    w.rawLoopEnd = uint32_t(C) << 9;
    w.loopMode = 2;                                             // loop
    w.waveModRaw[0] = 10;                                       // WHEEL
    w.waveModRaw[1] = 127;                                      // the whole wheel: every wave
    w.waveModRaw[3] = 7;                                        // TRANSWAV
    // the root key: one wave of C samples at its rate
    const double hz = rate / double(C);
    const double midi = 69.0 + 12.0 * std::log2(hz / 440.0);
    w.rootNote = int(std::lround(midi));
    w.fineTune = int(std::lround((double(w.rootNote) - midi) * 128.0));   // tuned up to the root
    w.sampleStart = 0;
    w.sampleEnd = total;
    w.loopStart = 0;
    w.loopEnd = uint32_t(C);
    return true;
}

}  // namespace

bool moreCommands(Instrument &in, int ws, WaveCmd cmd, const WaveArgs &a, int &selWs, std::string &err) {
    auto it = in.waveSamples.find(ws);
    if (it == in.waveSamples.end()) { err = "NO WAVESAMPLE"; return false; }
    WaveSample &w = it->second;
    WaveSample *own = ownerOf(in, w);
    if (!own) { err = "NO DATA"; return false; }
    std::vector<int16_t> &d = own->pcm;
    const long n = long(d.size());
    const Pts p = points(w);
    const bool changesLength = cmd == WaveCmd::LoopLonger;
    if (changesLength && w.copyOfWaveSample) { err = "WS IS A COPY"; return false; }
    if (changesLength && hasCopies(in, ws)) { err = "WS HAS COPIES"; return false; }
    switch (cmd) {
    case WaveCmd::BidirXFade: {
        if (p.le <= p.ls + 1 || p.le >= n) { err = "NO LOOP"; return false; }
        const long L = p.le - p.ls;
        if (a.zone > 50) { err = "CROSS FADE LENGTH IS GREATER THAN 50%"; return false; }
        const long F = std::max(1L, L * std::clamp(a.zone, 1, 50) / 100);
        if (p.le + F >= n) { err = "DECREMENT LOOPEND"; return false; }
        if (p.ls - F < 0) { err = "INCREMENT LOOPSTART"; return false; }
        const std::vector<int16_t> old = d;
        // around each end the data becomes the mean of itself and its mirror image, fully at
        // the end, fading out over the zone: the turn at either end has no corner
        for (long k = 0; k <= F; ++k) {
            const double g = curve(1.0 - double(k) / double(F), a.depth);
            const double e = 0.5 * (old[size_t(p.le - k)] + old[size_t(p.le + k)]);
            d[size_t(p.le - k)] = clip(old[size_t(p.le - k)] * (1.0 - g) + e * g);
            const double s = 0.5 * (old[size_t(p.ls + k)] + old[size_t(p.ls - k)]);
            d[size_t(p.ls + k)] = clip(old[size_t(p.ls + k)] * (1.0 - g) + s * g);
        }
        w.loopMode = 3;
        return true;
    }
    case WaveCmd::LoopLonger: {
        // Lengthen Loop: after the loop comes the loop reversed; the end of the loop (faded
        // out) and the start of the reversed copy (faded in) overlap over the fade zone F,
        // so the loop becomes 2L - F long and turns at its old end without a jump
        if (p.le <= p.ls + 1 || p.le > n) { err = "NO LOOP"; return false; }
        const long L = p.le - p.ls;
        const long F = std::max(1L, L * std::clamp(a.zone, 1, 99) / 100);
        if (n + L > (1L << 21)) { err = "LOOP TOO LONG"; return false; }
        std::vector<int16_t> loop(d.begin() + p.ls, d.begin() + p.le);
        std::vector<int16_t> mid;                    // replaces the last F samples of the loop
        for (long i = 0; i < L; ++i) {
            const double r = loop[size_t(L - 1 - i)];          // the reversed copy
            if (i < F) {
                const double t = double(i + 1) / double(F + 1);
                mid.push_back(clip(loop[size_t(L - F + i)] * curve(1.0 - t, a.depth) + r * curve(t, a.depth)));
            } else {
                mid.push_back(int16_t(r));
            }
        }
        d.erase(d.begin() + (p.le - F), d.begin() + p.le);
        d.insert(d.begin() + (p.le - F), mid.begin(), mid.end());
        const long grow = L - F;
        const uint32_t ls = w.rawLoopStart, le = w.rawLoopEnd;
        shiftAfter(w, p.le, grow);
        w.rawLoopStart = ls;
        w.rawLoopEnd = le + (uint32_t(grow) << 9);
        syncPoints(w);
        return true;
    }
    case WaveCmd::SynthLoop: {
        if (p.le <= p.ls + 16 || p.le > n) { err = "NO LOOP"; return false; }
        const long L = p.le - p.ls;
        if (L > 65536) { err = "LOOP LENGTH TOO LONG"; return false; }
        size_t N = 1;
        while (N < size_t(L)) N <<= 1;
        std::vector<double> re(N, 0.0), im(N, 0.0);
        double rms = 0;
        for (long i = 0; i < L; ++i) {
            const double v = d[size_t(p.ls + i)];
            rms += v * v;
            re[size_t(i) * N / size_t(L)] += v * (0.5 - 0.5 * std::cos(2.0 * M_PI * (double(i) + 0.5) / double(L)));
        }
        rms = std::sqrt(rms / double(L));
        fft(re, im, false);
        uint32_t seed = 0x2545F491u;
        auto rnd = [&seed]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed / 4294967296.0; };
        re[0] = im[0] = 0.0;                         // no offset
        std::vector<double> mag(N / 2, 0.0);
        for (size_t k = 1; k < N / 2; ++k) mag[k] = std::hypot(re[k], im[k]);
        const long sw = (1L << std::clamp(a.smooth, 0, 4)) / 2;   // smoothness: 0 fine .. 4 coarse
        std::vector<double> sm(mag);
        for (long k = 1; k < long(N / 2); ++k) {
            double s = 0; int c = 0;
            for (long q = std::max(1L, k - sw); q <= std::min(long(N / 2) - 1, k + sw); ++q) { s += mag[size_t(q)]; ++c; }
            sm[size_t(k)] = c ? s / c : mag[size_t(k)];
        }
        for (size_t k = 1; k < N / 2; ++k) {
            const double m = sm[k], ph = 2.0 * M_PI * rnd();
            re[k] = m * std::cos(ph); im[k] = m * std::sin(ph);
            re[N - k] = re[k]; im[N - k] = -im[k];
        }
        re[N / 2] = im[N / 2] = 0.0;
        fft(re, im, true);
        // periodic over N, read back over L (wrapping): periodic over the loop
        double r2 = 0;
        std::vector<double> y(static_cast<size_t>(L));
        for (long i = 0; i < L; ++i) {
            const double pos = double(i) * double(N) / double(L);
            const size_t i0 = size_t(pos) % N, i1 = (i0 + 1) % N;
            const double f = pos - std::floor(pos);
            y[size_t(i)] = re[i0] * (1.0 - f) + re[i1] * f;
            r2 += y[size_t(i)] * y[size_t(i)];
        }
        r2 = std::sqrt(r2 / double(L));
        if (r2 < 1e-9 || rms < 1.0) { err = "NO DATA"; return false; }
        for (long i = 0; i < L; ++i) d[size_t(p.ls + i)] = clip(y[size_t(i)] * rms / r2);
        return true;
    }
    case WaveCmd::CopyData: case WaveCmd::AddData: {
        auto jt = in.waveSamples.find(a.toWs);
        if (jt == in.waveSamples.end() || a.toWs == ws) { err = "NO DESTINATION"; return false; }
        WaveSample *to = ownerOf(in, jt->second);
        if (!to || to == own) { err = "SAME DATA"; return false; }
        long lo = 0, hi = 0;
        if (!range(w, a.range, n, lo, hi, err)) return false;
        const std::vector<int16_t> src(d.begin() + lo, d.begin() + hi);
        std::vector<int16_t> &t = to->pcm;
        const long at = long(jt->second.rawStart >> 9);
        if (at + long(src.size()) + kTail > long(t.size())) t.resize(size_t(at + long(src.size()) + kTail), 0);
        double g = 1.0;                              // clip prevention: the sum scaled to fit
        if (cmd == WaveCmd::AddData && a.clipPrevent) {
            double peak = 0;
            for (size_t i = 0; i < src.size(); ++i) peak = std::max(peak, std::fabs(double(t[size_t(at) + i]) + src[i]));
            if (peak > 32767.0) g = 32767.0 / peak;
        }
        for (size_t i = 0; i < src.size(); ++i) {
            int16_t &o = t[size_t(at) + i];
            o = cmd == WaveCmd::CopyData ? src[i] : clip((double(o) + double(src[i])) * g);
        }
        WaveSample &tw = jt->second;
        if (long(tw.rawEnd >> 9) < at + long(src.size())) tw.rawEnd = uint32_t(at + long(src.size())) << 9;
        syncPoints(tw);
        selWs = a.toWs;
        return true;
    }
    case WaveCmd::Replicate: {
        long lo = 0, hi = 0;
        if (!range(w, a.range, n, lo, hi, err)) return false;
        const long len = hi - lo, end = n - kTail;
        if (len < 1) { err = "DATA RANGE TOO SMALL"; return false; }
        for (long i = hi; i < end; ++i) d[size_t(i)] = d[size_t(lo + (i - hi) % len)];
        return true;
    }
    case WaveCmd::Mix: case WaveCmd::Merge: case WaveCmd::Splice: {
        // the selected wavesample is the source, toWs the destination that takes the result
        auto jt = in.waveSamples.find(a.toWs);
        if (jt == in.waveSamples.end() || a.toWs == ws) { err = "NO DESTINATION"; return false; }
        WaveSample &b = jt->second;
        WaveSample *bo = ownerOf(in, b);
        if (!bo || bo == own) { err = "SAME DATA"; return false; }
        if (cmd != WaveCmd::Mix && b.copyOfWaveSample) { err = "WS IS A COPY"; return false; }
        if (cmd != WaveCmd::Mix && hasCopies(in, a.toWs)) { err = "WS HAS COPIES"; return false; }
        const int ra = own->sampleRate ? own->sampleRate : sampleRateOfIndex(own->sampleRateIndex);
        const int rb = bo->sampleRate ? bo->sampleRate : sampleRateOfIndex(bo->sampleRateIndex);
        if (ra != rb || w.rootNote != b.rootNote || w.fineTune != b.fineTune) { err = "PITCH DIFFERENCE"; return false; }
        const Pts q = points(b);
        std::vector<int16_t> &bd = bo->pcm;
        const long nb = long(bd.size());
        const long a0 = std::clamp(p.ss, 0L, n), a1 = std::clamp(p.se, a0, n);
        const long b0 = std::clamp(q.ss, 0L, nb), b1 = std::clamp(q.se, b0, nb);
        const long la = a1 - a0, lb = b1 - b0;
        if (la < 2 || lb < 2) { err = "DATA RANGE TOO SMALL"; return false; }
        const int bal = std::clamp(a.balance, -127, 127);
        if (cmd == WaveCmd::Mix) {
            // -127 all source, 0 half each, 127 all destination
            const double gs = double(127 - bal) / 254.0, gd = double(127 + bal) / 254.0;
            if (b0 + la + kTail > nb) bd.resize(size_t(b0 + la + kTail), 0);
            for (long i = 0; i < std::max(la, lb); ++i) {
                const double s = i < la ? double(d[size_t(a0 + i)]) : 0.0;
                bd[size_t(b0 + i)] = clip(s * gs + double(bd[size_t(b0 + i)]) * gd);
            }
            if (la > lb) b.rawEnd = uint32_t(b0 + la) << 9;
            syncPoints(b);
            selWs = a.toWs;
            return true;
        }
        // merge / splice: the source, then the destination; the crossfade ends before the
        // destination's loop. Balance: above 0 the source quieter, below 0 the destination.
        const double gs = bal > 0 ? double(127 - bal) / 127.0 : 1.0;
        const double gd = bal < 0 ? double(127 + bal) / 127.0 : 1.0;
        const long F = cmd == WaveCmd::Splice ? 0 : std::max(1L, std::min(la, lb) * std::clamp(a.zone, 1, 99) / 100);
        if (b.loopMode >= 2 && q.le > q.ls && F >= q.ls - b0) { err = "ZONE TOO BIG"; return false; }
        std::vector<int16_t> out;
        for (long i = a0; i < a1 - F; ++i) out.push_back(clip(d[size_t(i)] * gs));
        for (long i = 0; i < F; ++i) {
            const double t = double(i + 1) / double(F + 1);
            out.push_back(clip(d[size_t(a1 - F + i)] * gs * curve(1.0 - t, a.depth) + bd[size_t(b0 + i)] * gd * curve(t, a.depth)));
        }
        for (long i = b0 + F; i < b1; ++i) out.push_back(clip(bd[size_t(i)] * gd));
        const long off = (la - F) - b0;            // destination positions move by this
        const long len = long(out.size());
        auto mv = [off, len](uint32_t r) { return uint32_t(std::clamp(long(r >> 9) + off, 0L, len)) << 9; };
        b.rawStart = 0;
        b.rawEnd = uint32_t(len) << 9;
        b.rawLoopStart = mv(b.rawLoopStart);
        b.rawLoopEnd = mv(b.rawLoopEnd);
        out.resize(out.size() + kTail, 0);
        bd.swap(out);
        syncPoints(b);
        selWs = a.toWs;
        return true;
    }
    default:
        err = "UNKNOWN COMMAND";
        return false;
    }
}

} // namespace

const char *waveCmdName(WaveCmd c) {
    static const char *const k[] = {"truncate", "crossfade", "reverse_xfade", "ensemble_xfade", "bowtie_xfade",
                                    "convert_rate", "normalize", "fade_in", "fade_out", "volume_smooth",
                                    "scale_data", "reverse_data", "invert_data", "clear_data",
                                    "new_ws", "copy_ws", "delete_ws", "new_layer", "copy_layer",
                                    "delete_layer", "copy_params", "bidir_xfade", "loop_longer",
                                    "synth_loop", "copy_data", "add_data", "replicate_data", "mix", "merge",
                                    "splice", "transwave", "resample_fx"};
    const int i = int(c);
    return i >= 0 && i < int(WaveCmd::Count) ? k[i] : "?";
}

const char *waveRangeName(WaveRange r) {
    static const char *const k[] = {"sample", "loop", "start-loop", "loop-end"};
    return k[std::clamp(int(r), 0, 3)];
}

double scaleDepthDb(int depth) {
    static const double k[6] = {3.0, 3.5, 4.0, 4.5, 5.5, 6.0};
    return k[std::clamp(depth, 0, 5)];
}

namespace {

// Bit k of a layer mask = layer position k: remove a layer (the bits above move down).
int maskRemove(int m, int pos) {
    const int low = m & ((1 << pos) - 1), high = (m >> (pos + 1)) << pos;
    return (low | high) & 0xFF;
}

WaveSample squareWave(int idx) {
    // "a small squarewave": one period of C4 at 44.6 kHz, four periods, looped
    WaveSample w = newWaveSample(idx);
    const int period = 171, n = 4 * period;
    for (int i = 0; i < n; ++i) w.pcm.push_back(int16_t((i % period) < period / 2 ? 16000 : -16000));
    w.pcm.resize(size_t(n + kTail), 0);
    w.loopMode = 2;
    w.rawStart = 0;
    w.rawEnd = uint32_t(n) << 9;
    w.rawLoopStart = uint32_t(n - period) << 9;
    w.rawLoopEnd = uint32_t(n) << 9;
    syncPoints(w);
    return w;
}

bool layerCommand(Instrument &in, int layer, WaveCmd cmd, const WaveArgs &a, int &selWs, int &selLayer,
                  std::string &err) {
    const int nl = int(in.layers.size());
    if (cmd != WaveCmd::NewLayer && (layer < 0 || layer >= nl)) { err = "NO LAYER"; return false; }
    if (cmd == WaveCmd::DeleteLayer) {
        if (nl <= 1) { err = "ONLY ONE LAYER"; return false; }
        std::vector<int> mine;
        for (uint8_t k : in.layers[size_t(layer)].keyMap)
            if (k && std::find(mine.begin(), mine.end(), int(k)) == mine.end()) mine.push_back(k);
        for (size_t l = 0; l < in.layers.size(); ++l) {
            if (int(l) == layer) continue;
            for (uint8_t k : in.layers[l].keyMap) {
                auto it = in.waveSamples.find(k);
                if (!k || it == in.waveSamples.end()) continue;
                const WaveSample *o = in.pcmOwner(it->second);
                if (o && std::find(mine.begin(), mine.end(), o->index) != mine.end()) { err = "WS HAS COPIES"; return false; }
            }
        }
        for (int w : mine) in.waveSamples.erase(w);
        in.layers.erase(in.layers.begin() + layer);
        for (int &m : in.patches) m = maskRemove(m, layer);
        in.keyDownLayers = maskRemove(in.keyDownLayers, layer) | (in.keyDownLayers & 0x80 ? 0x80 : 0);
        in.keyUpLayers = maskRemove(in.keyUpLayers, layer);
        selLayer = std::max(0, layer - 1);
        selWs = 0;
        for (uint8_t k : in.layers[size_t(selLayer)].keyMap) if (k) { selWs = k; break; }
        return true;
    }
    if (nl >= 8) { err = "8 LAYERS"; return false; }
    const int pos = nl;                                  // the new layer comes last
    Layer l = cmd == WaveCmd::CopyLayer ? in.layers[size_t(layer)] : newLayer(pos + 1);
    l.fileOffset = 0;
    l.index = pos + 1;
    if (cmd == WaveCmd::NewLayer) {
        const int idx = freeIndex(in);
        if (!idx) { err = "127 WAVESAMPLES"; return false; }
        in.waveSamples[idx] = squareWave(idx);
        for (auto &k : l.keyMap) k = uint8_t(idx);
        selWs = idx;
        in.layers.push_back(l);
        in.patches[0] |= 1 << pos;
        in.keyDownLayers |= 1 << pos;
    } else {
        // the wavesamples of the layer, each once, as copies (or with their own data)
        std::vector<std::pair<int, int>> map;            // old -> new
        for (uint8_t &k : l.keyMap) {
            if (!k) continue;
            int to = 0;
            for (auto &m : map) if (m.first == k) to = m.second;
            if (!to) {
                auto it = in.waveSamples.find(k);
                if (it == in.waveSamples.end()) { k = 0; continue; }
                const int idx = freeIndex(in);
                if (!idx) { err = "127 WAVESAMPLES"; return false; }
                WaveSample c = it->second;
                const WaveSample *own = in.pcmOwner(it->second);
                c.index = idx;
                c.fileOffset = 0;
                c.imageWord = 0;
                if (a.withData && own) {
                    c.copyOfWaveSample = 0;
                    c.copyOfLayer = 0;
                    c.pcm = own->pcm;
                } else if (own) {
                    c.copyOfWaveSample = own->index;
                    c.copyOfLayer = layerOfWs(in, own->index);
                    c.pcm.clear();
                }
                in.waveSamples[idx] = std::move(c);
                map.push_back({k, idx});
                to = idx;
            }
            k = uint8_t(to);
        }
        selWs = map.empty() ? 0 : map.front().second;
        in.layers.push_back(l);
        for (int &m : in.patches) if (m & (1 << layer)) m |= 1 << pos;
        if (in.keyDownLayers & (1 << layer)) in.keyDownLayers |= 1 << pos;
        if (in.keyUpLayers & (1 << layer)) in.keyUpLayers |= 1 << pos;
    }
    updateKeyRanges(in, pos);
    selLayer = pos;
    return true;
}

}  // namespace

bool waveCommand(Instrument &in, int layer, int ws, WaveCmd cmd, const WaveArgs &a, int &selWs, std::string &err,
                 int *selLayer) {
    selWs = ws;
    int sl = layer;
    if (selLayer) *selLayer = layer;
    if (cmd == WaveCmd::ResampleFx) { err = "RUN BY EPS~"; return false; }   // plays and records in real time
    if (cmd == WaveCmd::NewLayer || cmd == WaveCmd::CopyLayer || cmd == WaveCmd::DeleteLayer) {
        const bool ok = layerCommand(in, layer, cmd, a, selWs, sl, err);
        if (ok && selLayer) *selLayer = sl;
        return ok;
    }
    if (cmd >= WaveCmd::BidirXFade && cmd <= WaveCmd::Splice) {
        const bool ok = moreCommands(in, ws, cmd, a, selWs, err);
        if (ok && selLayer) *selLayer = layerOfWs(in, selWs);
        return ok;
    }
    if (cmd == WaveCmd::CopyParams) {
        auto from = in.waveSamples.find(ws);
        auto to = in.waveSamples.find(a.toWs);
        if (from == in.waveSamples.end()) { err = "NO WAVESAMPLE"; return false; }
        if (to == in.waveSamples.end()) { err = "NO DESTINATION"; return false; }
        if (a.toWs == ws) { err = "SAME WAVESAMPLE"; return false; }
        WaveSample keep = std::move(to->second);
        WaveSample c = from->second;
        c.index = keep.index;
        c.name = keep.name;
        c.copyOfWaveSample = keep.copyOfWaveSample;
        c.copyOfLayer = keep.copyOfLayer;
        c.rootNote = keep.rootNote;
        c.fineTune = keep.fineTune;
        c.loopMode = keep.loopMode;
        c.sampleStart = keep.sampleStart; c.sampleEnd = keep.sampleEnd;
        c.loopStart = keep.loopStart; c.loopEnd = keep.loopEnd;
        c.rawStart = keep.rawStart; c.rawEnd = keep.rawEnd;
        c.rawLoopStart = keep.rawLoopStart; c.rawLoopEnd = keep.rawLoopEnd;
        c.sampleRateIndex = keep.sampleRateIndex;
        c.sampleRate = keep.sampleRate;
        c.keyLow = keep.keyLow; c.keyHigh = keep.keyHigh;
        c.pcm = std::move(keep.pcm);
        c.imageWord = keep.imageWord;
        c.fileOffset = keep.fileOffset;
        to->second = std::move(c);
        selWs = a.toWs;
        if (selLayer) *selLayer = layerOfWs(in, a.toWs);
        return true;
    }
    if (cmd == WaveCmd::NewWs) {
        if (layer < 0 || layer >= int(in.layers.size())) { err = "NO LAYER"; return false; }
        const int idx = freeIndex(in);
        if (!idx) { err = "127 WAVESAMPLES"; return false; }
        in.waveSamples[idx] = squareWave(idx);
        splitAtRoot(in, layer, idx);
        selWs = idx;
        return true;
    }
    auto it = in.waveSamples.find(ws);
    if (it == in.waveSamples.end()) { err = "NO WAVESAMPLE"; return false; }
    WaveSample &w = it->second;
    WaveSample *own = ownerOf(in, w);
    if (!own) { err = "NO DATA"; return false; }
    std::vector<int16_t> &d = own->pcm;
    const long n = long(d.size());

    switch (cmd) {
    case WaveCmd::DeleteWs: {
        if (hasCopies(in, ws)) { err = "WS HAS COPIES"; return false; }
        for (Layer &l : in.layers)
            for (uint8_t &k : l.keyMap) if (k == ws) k = 0;
        in.waveSamples.erase(it);
        selWs = 0;
        if (layer >= 0 && layer < int(in.layers.size()))
            for (uint8_t k : in.layers[size_t(layer)].keyMap) if (k) { selWs = k; break; }
        return true;
    }
    case WaveCmd::CopyWs: {
        if (a.toLayer < 0 || a.toLayer >= int(in.layers.size())) { err = "NO LAYER"; return false; }
        const int idx = freeIndex(in);
        if (!idx) { err = "127 WAVESAMPLES"; return false; }
        WaveSample c = w;
        c.index = idx;
        if (a.withData) {
            c.copyOfWaveSample = 0;
            c.copyOfLayer = 0;
            c.pcm = d;
        } else {
            c.copyOfWaveSample = own->index;
            c.copyOfLayer = layerOfWs(in, own->index);
            c.pcm.clear();
        }
        c.fileOffset = 0;
        c.imageWord = 0;
        // the copy plays the keys the original has in its layer
        Layer &to = in.layers[size_t(a.toLayer)];
        bool any = false;
        if (layer >= 0 && layer < int(in.layers.size()))
            for (int k = 0; k < 88; ++k)
                if (in.layers[size_t(layer)].keyMap[k] == ws) { to.keyMap[k] = uint8_t(idx); any = true; }
        if (!any)
            for (int k = std::max(0, w.keyLow - 21); k <= std::min(87, w.keyHigh - 21); ++k) to.keyMap[k] = uint8_t(idx);
        in.waveSamples[idx] = std::move(c);
        updateKeyRanges(in, a.toLayer);
        if (layer >= 0 && layer < int(in.layers.size())) updateKeyRanges(in, layer);
        selWs = idx;
        return true;
    }
    case WaveCmd::Transwave:
        if (w.copyOfWaveSample) { err = "WS IS A COPY"; return false; }
        if (hasCopies(in, ws)) { err = "WS HAS COPIES"; return false; }
        return makeTranswave(in, layer, w, d, a, err);
    case WaveCmd::Truncate: {
        if (w.copyOfWaveSample) { err = "WS IS A COPY"; return false; }
        if (hasCopies(in, ws)) { err = "WS HAS COPIES"; return false; }
        const Pts p = points(w);
        const long lo = std::clamp(p.ss, 0L, n), hi = std::clamp(p.se, lo, n);
        if (hi - lo < 2) { err = "DATA RANGE TOO SMALL"; return false; }
        if (lo == 0 && hi + kTail >= n) { err = "NOTHING TO TRUNCATE"; return false; }
        std::vector<int16_t> t(d.begin() + lo, d.begin() + hi);
        t.resize(t.size() + kTail, 0);
        d.swap(t);
        const uint32_t off = uint32_t(lo) << 9;
        auto shift = [off](uint32_t &r) { r = r >= off ? r - off : 0; };
        shift(w.rawStart); shift(w.rawEnd); shift(w.rawLoopStart); shift(w.rawLoopEnd);
        const uint32_t end = uint32_t(hi - lo) << 9;
        w.rawLoopEnd = std::min(w.rawLoopEnd, end);
        w.rawLoopStart = std::min(w.rawLoopStart, w.rawLoopEnd);
        syncPoints(w);
        return true;
    }
    case WaveCmd::ConvertRate: {
        const int to = sampleRateOfIndex(kRecordRateIndex[std::clamp(a.rate, 0, 6)]);
        const int from = own->sampleRate ? own->sampleRate : sampleRateOfIndex(own->sampleRateIndex);
        if (to == from) { err = "SAME SAMPLE RATE"; return false; }
        // the data without the zeros after it, converted, the zeros again after it
        size_t used = d.size();
        while (used > 0 && d.size() - used < size_t(kTail) && d[used - 1] == 0) --used;
        std::vector<float> f(used);
        for (size_t i = 0; i < used; ++i) f[i] = d[i] / 32768.f;
        d = resampleRecording(f, from, to);
        const double r = double(to) / double(from);
        auto scale = [r](uint32_t &x) { x = uint32_t(std::llround(double(x) * r)); };
        for (auto &kv : in.waveSamples) {
            WaveSample &c = kv.second;
            if (in.pcmOwner(c) != own) continue;
            scale(c.rawStart); scale(c.rawEnd); scale(c.rawLoopStart); scale(c.rawLoopEnd);
            const uint32_t last = uint32_t(d.size()) << 9;
            c.rawEnd = std::min(c.rawEnd, last);
            c.rawLoopEnd = std::min(c.rawLoopEnd, last);
            c.rawLoopStart = std::min(c.rawLoopStart, c.rawLoopEnd);
            c.sampleRateIndex = kRecordRateIndex[std::clamp(a.rate, 0, 6)];
            c.sampleRate = to;
            syncPoints(c);
        }
        d.resize(d.size() + kTail, 0);
        return true;
    }
    case WaveCmd::CrossFade: case WaveCmd::ReverseXFade: case WaveCmd::EnsembleXFade: case WaveCmd::BowtieXFade:
        return crossFade(cmd, w, d, a, err);
    case WaveCmd::Normalize: {
        int peak = 0;
        for (int16_t v : d) peak = std::max(peak, std::abs(int(v)));
        if (!peak) { err = "NO DATA"; return false; }
        const double g = 32767.0 / peak;
        for (int16_t &v : d) v = clip(v * g);
        return true;
    }
    default:
        break;
    }
    long lo = 0, hi = 0;
    if (!range(w, a.range, n, lo, hi, err)) return false;
    const double len = double(hi - lo);
    switch (cmd) {
    case WaveCmd::FadeIn:
    case WaveCmd::FadeOut:
        for (long i = lo; i < hi; ++i) {
            const double t = double(i - lo) / len;
            d[size_t(i)] = clip(d[size_t(i)] * curve(cmd == WaveCmd::FadeIn ? t : 1.0 - t, a.depth));
        }
        return true;
    case WaveCmd::Scale: {
        const double s0 = std::clamp(a.scaleStart, 0, 200) / 100.0, s1 = std::clamp(a.scaleEnd, 0, 200) / 100.0;
        for (long i = lo; i < hi; ++i) {
            const double g = s0 + (s1 - s0) * curve(double(i - lo) / len, a.depth);
            d[size_t(i)] = clip(d[size_t(i)] * g);
        }
        return true;
    }
    case WaveCmd::Reverse:
        std::reverse(d.begin() + lo, d.begin() + hi);
        return true;
    case WaveCmd::Invert:
        for (long i = lo; i < hi; ++i) d[size_t(i)] = clip(-double(d[size_t(i)]));
        return true;
    case WaveCmd::Clear:
        std::fill(d.begin() + lo, d.begin() + hi, int16_t(0));
        return true;
    case WaveCmd::Smooth: {
        if (hi - lo < 256) { err = "DATA RANGE TOO SMALL"; return false; }
        // a level that follows the sound over a window (very fine: short), divided out
        static const long kWin[5] = {64, 128, 256, 512, 1024};
        const long W = kWin[std::clamp(a.smooth, 0, 4)];
        std::vector<double> sq(size_t(hi - lo) + 1, 0.0);
        for (long i = lo; i < hi; ++i) sq[size_t(i - lo + 1)] = sq[size_t(i - lo)] + double(d[size_t(i)]) * d[size_t(i)];
        const double target = std::sqrt(sq.back() / len);
        if (target < 1.0) { err = "NO DATA"; return false; }
        std::vector<int16_t> out(d.begin() + lo, d.begin() + hi);
        for (long i = lo; i < hi; ++i) {
            const long a0 = std::max(lo, i - W / 2), a1 = std::min(hi, i + W / 2 + 1);
            const double rms = std::sqrt((sq[size_t(a1 - lo)] - sq[size_t(a0 - lo)]) / double(a1 - a0));
            const double g = std::clamp(target / std::max(rms, target * 0.05), 0.0, 8.0);
            out[size_t(i - lo)] = clip(d[size_t(i)] * g);
        }
        std::copy(out.begin(), out.end(), d.begin() + lo);
        return true;
    }
    default:
        err = "UNKNOWN COMMAND";
        return false;
    }
}

} // namespace eps

namespace eps {

// AUTO-LOOP FINDING (a system setting of the EPS): after a loop point is moved, it goes to the
// place within `window` samples where the data around it is most like the data around the
// other loop point: the jump at the loop is as small as it can be, in level and in slope.
bool autoLoopSnap(Instrument &in, int ws, bool end, int window) {
    auto it = in.waveSamples.find(ws);
    if (it == in.waveSamples.end()) return false;
    WaveSample &w = it->second;
    const WaveSample *own = in.pcmOwner(w);
    if (!own || w.loopMode < 2) return false;
    const std::vector<int16_t> &d = own->pcm;
    const long n = long(d.size()), W = 16;
    const long ls = long(w.rawLoopStart >> 9), le = long(w.rawLoopEnd >> 9);
    if (le - ls < 4 * W || ls < W || le + W >= n) return false;
    const long fixedAt = end ? ls : le, moving = end ? le : ls;
    const long lo = std::max(W, moving - window), hi = std::min(n - W - 1, moving + window);
    double best = 1e300;
    long at = moving;
    for (long c = lo; c <= hi; ++c) {
        if (end ? c <= ls + 2 * W : c >= le - 2 * W) continue;
        double e = 0;
        for (long k = -W; k < W; ++k) {
            const double dv = double(d[size_t(c + k)]) - double(d[size_t(fixedAt + k)]);
            e += dv * dv * (k >= -2 && k < 2 ? 4.0 : 1.0);
        }
        e += double(std::labs(c - moving)) * 1e-3;   // the nearer one when they are alike
        if (e < best) { best = e; at = c; }
    }
    if (at == moving) return false;
    (end ? w.rawLoopEnd : w.rawLoopStart) = uint32_t(at) << 9;
    syncPoints(w);
    return true;
}

} // namespace eps
