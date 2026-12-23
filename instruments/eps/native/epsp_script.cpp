// epsp_script — the native EPSP host (engine/eps_host) without audio or MIDI devices: plays a
// script and writes what comes out as a WAV, the LCXL3's display as text. Test and demo;
// the real-time programs (Bela render.cpp, Mac) run the same host.
//
// usage: epsp_script <script> <out.wav> [library] [rom os]
// script, one command a line (# comment):
//   load <track 1-16> <file> [instrument 1..]   an instrument into a track
//   midi <status> <d1> <d2>                     the keyboard (numbers, decimal)
//   lcx <status> <d1> <d2>                      the Launch Control XL 3 (its DAW port)
//   lcxstart                                    switch the surface on
//   wait <ms>                                   render this long (the host ticks every block)
//   input <hz> <amp>                            a sine at the audio inputs (0 0: silence)
//   inputwav <file.wav>                         a mono 16-bit WAV at the inputs (once, at its rate)
//   picture <file.pbm>                          the last picture sent to the display
//   session save|load                           the session file ($EPSP_SESSION)
//   perf save | perf load <NAME|INIT>           a performance (<library>/PERFS/<NAME>.PRF)
//   show                                        print the display (stationary and overlay)
//   expect <title|shown|value|pop|popname> <text>           fails unless the display's name / its value line /
//                                               the value of the control turned last is text
//   expectpeak <min> <max>                      fails unless the output's peak so far lies between
//   peakreset                                   expectpeak from here on
//   plugin <track 9-16> <name|-> [preset]       a plugin (juno tx81z poly800) into a track
//   browse <dir> [item]                         the browser in that folder (or image), the item chosen
//   random <track 9-16> <kind 0-6> <seed>       a random patch (PLUCK BASS LEAD BRASS PAD STRINGS TOTAL)
// $LIB in a line: the library folder.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstdint>
#include <iterator>

#include "../pd/engine/eps_host.h"

namespace {
void put16(std::FILE *f, int v) { std::fputc(v & 255, f); std::fputc((v >> 8) & 255, f); }
void put32(std::FILE *f, long v) { put16(f, int(v & 0xFFFF)); put16(f, int((v >> 16) & 0xFFFF)); }
bool writeWav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r, int sr) {
    std::FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const long n = long(l.size());
    std::fputs("RIFF", f); put32(f, 36 + n * 4); std::fputs("WAVEfmt ", f);
    put32(f, 16); put16(f, 1); put16(f, 2); put32(f, sr); put32(f, long(sr) * 4); put16(f, 4); put16(f, 16);
    std::fputs("data", f); put32(f, n * 4);
    for (long i = 0; i < n; ++i)
        for (float v : {l[size_t(i)], r[size_t(i)]}) {
            const float c = v > 1.f ? 1.f : (v < -1.f ? -1.f : v);
            put16(f, int(c * 32767.f));
        }
    std::fclose(f);
    return true;
}
}  // namespace

int main(int argc, char **argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: epsp_script <script> <out.wav> [library] [rom os]\n");
        return 2;
    }
    eps::HostConfig cfg;
    cfg.sampleRate = 44100.f;
    cfg.maxBlock = 128;
    cfg.fxThread = std::getenv("EPSP_FXTHREAD") != nullptr;   // offline: the effect in line (or on its thread, waited for)
    cfg.fxWait = true;
    if (argc > 3) cfg.library = argv[3];
    if (argc > 5) { cfg.rom = argv[4]; cfg.os = argv[5]; }
    if (const char *ses = std::getenv("EPSP_SESSION")) cfg.session = ses;
    eps::Host host(cfg);
    host.log = [](const std::string &s) { std::printf("LOG %s\n", s.c_str()); };
    long surfaceMsgs = 0;
    std::vector<uint8_t> lastPicture;
    host.toSurface = [&](const std::vector<uint8_t> &b) {
        ++surfaceMsgs;
        if (b.size() == 8 + 64 * 19 + 1 && b[6] == 0x09) lastPicture = b;
    };

    std::vector<std::vector<int>> midiSent;          // MIDI out of the tracks: port, then the bytes
    host.toMidiPort = [&](int port, const std::vector<uint8_t> &b) {
        std::vector<int> m(1, port);
        for (uint8_t x : b) m.push_back(x);
        midiSent.push_back(m);
    };

    std::ifstream script(argv[1]);
    if (!script) { std::fprintf(stderr, "epsp_script: %s: cannot read\n", argv[1]); return 1; }
    std::vector<float> outL, outR;
    std::vector<float> bl(128), br(128), in(128, 0.f);
    double inFreq = 0, inAmp = 0, inPhase = 0;
    std::vector<float> inWav;                        // inputwav: its samples at the host's rate
    double inWavPos = 0;
    double nowMs = 0;
    const int block = 128;
    std::string line;
    int ln = 0, bad = 0;
    size_t peakFrom = 0;
    while (std::getline(script, line)) {
        ++ln;
        for (size_t at; (at = line.find("$LIB")) != std::string::npos;) line.replace(at, 4, cfg.library);
        std::istringstream s(line);
        std::string cmd;
        if (!(s >> cmd) || cmd[0] == '#') continue;
        if (cmd == "load") {
            int t = 0, i = 1;
            std::string f, err;
            s >> t >> f >> i;
            if (!host.load(t - 1, f, i - 1, err)) { std::printf("line %d: load: %s\n", ln, err.c_str()); ++bad; }
        } else if (cmd == "midi" || cmd == "lcx") {
            int a = 0, b = 0, c = 0;
            s >> a >> b >> c;
            if (cmd == "midi") host.midi(a, b, c);
            else host.lcxIn(a, b, c, nowMs);
        } else if (cmd == "lcxstart") {
            host.lcxStart();
        } else if (cmd == "wait") {
            double ms = 0;
            s >> ms;
            const long blocks = long(ms * cfg.sampleRate / 1000.0 / block + 0.5);
            for (long k = 0; k < blocks; ++k) {
                for (int i = 0; i < block; ++i) {
                    in[size_t(i)] = float(inAmp * std::sin(inPhase));
                    inPhase += 2 * M_PI * inFreq / cfg.sampleRate;
                    if (inWavPos < double(inWav.size())) { in[size_t(i)] += inWav[size_t(inWavPos)]; inWavPos += 1.0; }
                }
                host.render(bl.data(), br.data(), block, in.data(), in.data());
                outL.insert(outL.end(), bl.begin(), bl.end());
                outR.insert(outR.end(), br.begin(), br.end());
                nowMs += 1000.0 * block / cfg.sampleRate;
                host.tick(nowMs);
            }
        } else if (cmd == "input") {
            s >> inFreq >> inAmp;
        } else if (cmd == "inputwav") {            // (16-bit mono PCM, the header as WAV writers make it)
            std::string f;
            s >> f;
            std::ifstream w(f, std::ios::binary);
            std::string d((std::istreambuf_iterator<char>(w)), std::istreambuf_iterator<char>());
            inWav.clear();
            inWavPos = 0;
            if (d.size() < 44) { std::printf("line %d: inputwav: no %s\n", ln, f.c_str()); ++bad; continue; }
            const unsigned sr = unsigned(uint8_t(d[24])) | unsigned(uint8_t(d[25])) << 8 | unsigned(uint8_t(d[26])) << 16;
            const double step = double(sr) / cfg.sampleRate;
            const size_t n = (d.size() - 44) / 2;
            for (double t = 0; size_t(t) < n; t += step) {
                const size_t k = 44 + 2 * size_t(t);
                inWav.push_back(float(int16_t(uint16_t(uint8_t(d[k]) | uint8_t(d[k + 1]) << 8))) / 32768.f);
            }
        } else if (cmd == "session") {
            std::string w;
            s >> w;
            if (w == "save") host.saveSession(); else host.loadSession();
        } else if (cmd == "perf") {                // perf save | perf load <NAME|INIT>
            std::string w, nm, err;
            s >> w >> nm;
            if (w == "save") { if (!host.perfSave(nm, err)) { std::printf("line %d: perf save: %s\n", ln, err.c_str()); ++bad; } else std::printf("perf saved %s\n", nm.c_str()); }
            else if (!host.perfLoad(nm == "INIT" ? "" : cfg.library + "/PERFS/" + nm + ".PRF", err)) { std::printf("line %d: perf load: %s\n", ln, err.c_str()); ++bad; }
        } else if (cmd == "picture") {             // picture <file.pbm>: the last display picture
            std::string f;
            s >> f;
            if (lastPicture.empty()) { std::printf("line %d: no picture\n", ln); ++bad; continue; }
            if (FILE *pf = std::fopen(f.c_str(), "w")) {
                std::fprintf(pf, "P1\n133 64\n");
                for (int r = 0; r < 64; ++r) {
                    for (int b = 0; b < 19; ++b)
                        for (int k = 0; k < 7; ++k) std::fputs(lastPicture[size_t(8 + r * 19 + b)] & (0x40 >> k) ? "1 " : "0 ", pf);
                    std::fputs("\n", pf);
                }
                std::fclose(pf);
            }
        } else if (cmd == "show") {
            std::printf("SHOW [%s | %s | %s] POP [%s %s]\n", host.shownTitle.c_str(), host.shownName.c_str(),
                        host.shownValue.c_str(), host.popName.c_str(), host.popValue.c_str());
        } else if (cmd == "expect") {
            std::string what, t, rest;
            s >> what;
            std::getline(s, rest);
            t = rest.empty() ? "" : rest.substr(1);
            const std::string &got = what == "pop" ? host.popValue : what == "popname" ? host.popName : what == "value" ? host.shownValue :
                                     what == "title" ? host.shownTitle : host.shownName;
            if (got != t) { std::printf("line %d: expected %s '%s', got '%s'\n", ln, what.c_str(), t.c_str(), got.c_str()); ++bad; }
        } else if (cmd == "peakreset") {
            peakFrom = outL.size();
        } else if (cmd == "plugin") {
            int t = 0, pi = -1;
            std::string nm, err;
            s >> t >> nm >> pi;
            if (!host.setPlugin(t - 1, nm == "-" ? "" : nm, err) || (pi >= 0 && !host.plugPreset(t - 1, pi, err))) {
                std::printf("line %d: plugin: %s\n", ln, err.c_str());
                ++bad;
            }
        } else if (cmd == "browse") {              // browse <dir> [item]: the browser there, the item chosen
            std::string d, it;
            s >> d;
            std::getline(s >> std::ws, it);
            host.browseTo(d);
            if (!it.empty() && !host.browsePick(it)) { std::printf("line %d: browse: no %s\n", ln, it.c_str()); ++bad; }
        } else if (cmd == "random") {              // random <track 9-16> <kind 0-6> <seed>
            int t = 0, k = 0;
            unsigned seed = 1;
            std::string err;
            s >> t >> k >> seed;
            if (!host.plugRandom(t - 1, k, seed, err)) { std::printf("line %d: random: %s\n", ln, err.c_str()); ++bad; }
        } else if (cmd == "midiclear") {           // midiclear: forget the MIDI sent
            midiSent.clear();
        } else if (cmd == "expectmidi") {          // expectmidi <count> [<port> <status> <d1> <d2>]: so many sent, the last
            size_t count = 0;
            s >> count;
            std::vector<int> want;
            for (int v; s >> v;) want.push_back(v);
            if (midiSent.size() != count) { std::printf("line %d: %zu MIDI messages sent, not %zu\n", ln, midiSent.size(), count); ++bad; }
            else if (!want.empty() && midiSent.back() != want) {
                std::printf("line %d: last MIDI sent", ln);
                for (int v : midiSent.back()) std::printf(" %d", v);
                std::printf("\n");
                ++bad;
            }
        } else if (cmd == "expectpeak") {
            float lo = 0, hi = 0, pk = 0;
            s >> lo >> hi;
            for (size_t i = peakFrom; i < outL.size(); ++i) pk = std::max(pk, std::max(std::fabs(outL[i]), std::fabs(outR[i])));
            if (pk < lo || pk > hi) { std::printf("line %d: peak %.4f not in %.4f..%.4f\n", ln, pk, lo, hi); ++bad; }
        } else {
            std::printf("line %d: unknown '%s'\n", ln, cmd.c_str());
            ++bad;
        }
    }
    float peak = 0;
    for (size_t i = 0; i < outL.size(); ++i) peak = std::max(peak, std::max(std::fabs(outL[i]), std::fabs(outR[i])));
    std::printf("rendered %.2f s, peak %.3f, %ld messages to the surface\n", outL.size() / cfg.sampleRate, peak, surfaceMsgs);
    if (!writeWav(argv[2], outL, outR, int(cfg.sampleRate))) { std::fprintf(stderr, "cannot write %s\n", argv[2]); return 1; }
    std::printf(bad ? "epsp_script: %d failed\n" : "epsp_script: ok\n", bad);
    return bad ? 1 : 0;
}
