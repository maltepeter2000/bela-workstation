// Listening demo: one instrument through the playback engines, one after the other in a
// stereo WAV (16 bit, 44.1 kHz), each part the same phrase (a held chord, then a short
// line; the mod wheel rises over the chord and falls over the line, for transwaves),
// separated by half a second of silence:
//   1 EPS (ES5505)   2 CLASSIC 20 voices   3 CLASSIC 12 voices   4 MIRAGE (resonance 0)
//   5 MIRAGE resonance 90   6 EPS with filter mode LP RES, resonance 90
//   demo_engines <image|efe> <file path|name> <out.wav> [root note, default 48] [nofilter]
// nofilter: filters wide open (both cutoffs 150, no envelope/key/mod on them) and only
// parts 1-4, to hear the sample playback alone.
#include "../pd/engine/eps_sampler.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

constexpr float kRate = 44100.f;

struct Part {
    const char *name;
    int engine, voices, resonance;
    bool lpres;
};
bool gNoFilter = false;

void renderPart(const eps::Instrument &base, const Part &p, int root, std::vector<float> &l,
                std::vector<float> &r) {
    eps::Instrument inst = base;
    if (gNoFilter)
        for (auto &kv : inst.waveSamples) {
            auto &w = kv.second;
            w.filterMode = 2;   // 2LP/2LP
            for (int f = 0; f < 2; ++f) {
                w.filterCutoff[f] = 150;
                w.filterKeyAmount[f] = 0;
                w.filterEnvAmount[f] = 0;
                w.filterModAmount[f] = 0;
            }
        }
    if (p.lpres)
        for (auto &kv : inst.waveSamples) {
            kv.second.filterMode = 4;
            kv.second.resonance = p.resonance;
        }
    eps::Sampler::Settings set;
    set.sampleRate = kRate;
    eps::Sampler s(set);
    std::string err;
    if (!s.load(inst, err)) { fprintf(stderr, "%s\n", err.c_str()); exit(1); }
    s.setEngine(p.engine);
    s.setVoices(p.voices);
    if (!p.lpres) s.setResonance(p.resonance);
    // the phrase: chord 0-4-7-11 for 3 s, then 0 7 12 16 14 12 7 (0.4 s each), 2 s release
    struct Ev { float t; int note; bool on; };
    std::vector<Ev> ev;
    for (int i : {0, 4, 7, 11}) { ev.push_back({0.f, root + i, true}); ev.push_back({3.f, root + i, false}); }
    const int line[] = {0, 7, 12, 16, 14, 12, 7};
    for (int i = 0; i < 7; ++i) {
        ev.push_back({3.2f + 0.4f * float(i), root + 12 + line[i], true});
        ev.push_back({3.2f + 0.4f * float(i) + 0.35f, root + 12 + line[i], false});
    }
    const int total = int((3.2f + 0.4f * 7.f + 2.f) * kRate);
    const int block = 64;
    std::vector<float> bl(block), br(block);
    for (int pos = 0; pos < total; pos += block) {
        const float t = float(pos) / kRate;
        s.setModWheel(t < 3.f ? t / 3.f : std::fmax(0.f, 1.f - (t - 3.f) / 3.f));
        for (auto &e : ev)
            if (e.t <= t && e.t > t - float(block) / kRate) {
                if (e.on) s.noteOn(e.note, 100); else s.noteOff(e.note);
            }
        s.process(bl.data(), br.data(), block);
        l.insert(l.end(), bl.begin(), bl.end());
        r.insert(r.end(), br.begin(), br.end());
    }
    l.insert(l.end(), size_t(kRate / 2), 0.f);
    r.insert(r.end(), size_t(kRate / 2), 0.f);
}

void put16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }
void put32(FILE *f, uint32_t v) { put16(f, uint16_t(v)); put16(f, uint16_t(v >> 16)); }

} // namespace

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: demo_engines <image|efe> <file path|name> <out.wav> [root note]\n");
        return 2;
    }
    eps::Disk disk;
    std::string err;
    if (!disk.open(argv[1], err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    const eps::DirEntry *target = nullptr;
    for (const auto &e : disk.files())
        if (e.path == argv[2] || e.name == argv[2]) target = &e;
    if (!target && !disk.instruments().empty() && std::string(argv[2]) == "-") target = disk.instruments()[0];
    if (!target) { fprintf(stderr, "no such file: %s\n", argv[2]); return 1; }
    eps::Instrument inst;
    if (!disk.loadInstrument(*target, inst, err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    const int root = argc > 4 ? atoi(argv[4]) : 48;
    gNoFilter = argc > 5 && std::string(argv[5]) == "nofilter";

    const Part parts[] = {
        {"EPS", eps::Sampler::kEngineEps, 20, 0, false},
        {"CLASSIC 20 voices", eps::Sampler::kEngineClassic, 20, 0, false},
        {"CLASSIC 12 voices", eps::Sampler::kEngineClassic, 12, 0, false},
        {"MIRAGE", eps::Sampler::kEngineMirage, 16, 0, false},
        {"MIRAGE resonance 90", eps::Sampler::kEngineMirage, 16, 90, false},
        {"EPS LP RES resonance 90", eps::Sampler::kEngineEps, 20, 90, true},
    };
    std::vector<float> l, r;
    for (const Part &p : parts) {
        if (gNoFilter && (p.resonance || p.lpres)) continue;
        printf("%5.1f s  %s\n", double(l.size()) / kRate, p.name);
        renderPart(inst, p, root, l, r);
    }
    float peak = 1e-9f;
    for (size_t i = 0; i < l.size(); ++i) peak = std::fmax(peak, std::fmax(std::fabs(l[i]), std::fabs(r[i])));
    const float g = 0.9f / peak;
    FILE *f = fopen(argv[3], "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", argv[3]); return 1; }
    const uint32_t frames = uint32_t(l.size()), bytes = frames * 4;
    fwrite("RIFF", 1, 4, f); put32(f, 36 + bytes); fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16); put16(f, 1); put16(f, 2); put32(f, 44100); put32(f, 44100 * 4); put16(f, 4); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, bytes);
    for (uint32_t i = 0; i < frames; ++i) {
        put16(f, uint16_t(int16_t(std::lround(l[i] * g * 32767.f))));
        put16(f, uint16_t(int16_t(std::lround(r[i] * g * 32767.f))));
    }
    fclose(f);
    printf("%s: %.1f s, normalized by %.1f dB\n", argv[3], double(frames) / kRate, 20.0 * std::log10(g));
    return 0;
}
