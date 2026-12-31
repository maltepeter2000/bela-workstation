// epsp — the EPS Performance System as a native Bela project (Bela Gem), no Pd.
// The host (engine/eps_host) plays 16 tracks of EPS instruments with the EPS effect; the
// Launch Control XL 3 (its DAW port) is the surface, the keyboard (Launchkey, Cirklon ...)
// sends notes. dist_native.py puts this file, the engine and Musashi into one project folder;
// the Bela builds it (make parameter CPPFLAGS=-std=c++17).
//
// Configuration: /root/eps-native/epsp.conf, one setting a line (defaults in brackets):
//   library <folder>      the library, also ROM and OS for the effects   [/root/eps-lib]
//   keys <port>           the keyboard's MIDI port, several lines allowed [auto]
//   lcxl3 <port>          the LCXL3's DAW port                            [auto]
// auto (or no line): the ports from `amidi -l`, by name: the LCXL3's port with DAW in its name
// (else its second port); keys = every other port that is not a DAW port and can receive,
// also the LCXL3's main port (it carries what arrives at the LCXL3's DIN MIDI In).
//   gain <factor>         output gain                                     [1]
//   out usb <port>        MIDI out of the tracks, port USB
//                         [auto: a port named Cirklon, else the first other MIDI port that is no
//                         LCXL3 and no f_midi (the Bela's own USB device port), e.g. a UM-ONE]
//   out din1 <port>       ... port DIN 1, out din2 <port> port DIN 2 (the track's MIDI PORT;
//                         ALL: every one of them; none: no port)
//                         [auto: the LCXL3's ports to its DIN MIDI Out / Out 2, firmware 1.1 on]
// The session (instruments of the tracks, mixer) is kept in /root/eps-native/epsp-session.txt.
//   echo on               notes from a keys port may go back out of the same device (a MIDI
//                         loop with a sequencer on its DIN In and Out)     [off]
//   debug 1               print the MIDI from and to the LCXL3 (first 200 messages each)
// Ports: `amidi -l` on the Bela lists them. Messages go to the console of the Bela IDE.

#include <Bela.h>
#include <libraries/Midi/Midi.h>   // not used itself: it links libasound for the ports below
#include <alsa/asoundlib.h>
#include <cerrno>

#include <algorithm>
#include <cctype>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <deque>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <pthread.h>
#include <sched.h>
#include <vector>

#include "eps_host.h"

namespace {

struct Conf {
    std::string library = "/root/eps-lib";
    std::vector<std::string> keys;
    std::string lcxl3 = "auto";
    float gain = 1.f;
    bool debug = false;
    bool echo = false;                            // passed-through notes back to their own device
    std::string out[3] = {"auto", "auto", "auto"};  // MIDI out: USB, DIN 1, DIN 2 ("" = none)
};

Conf readConf(const std::string &path) {
    Conf c;
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream s(line);
        std::string k, v;
        if (!(s >> k >> v) || k[0] == '#') continue;
        if (k == "library") c.library = v;
        else if (k == "keys" && v != "auto") c.keys.push_back(v);
        else if (k == "lcxl3") c.lcxl3 = v;
        else if (k == "gain") c.gain = std::stof(v);
        else if (k == "debug") c.debug = v != "0";
        else if (k == "echo") c.echo = v == "on" || v == "1";
        else if (k == "out") {
            std::string p;
            s >> p;
            const int i = v == "usb" ? 0 : v == "din1" ? 1 : v == "din2" ? 2 : -1;
            if (i >= 0 && !p.empty()) c.out[i] = p == "none" ? "" : p;
        }
    }
    return c;
}

// The MIDI ports `amidi -l` lists: port, name ("hw:2,0,1", "LCXL3 1 DAW") and direction (IO, I, O).
struct PortInfo { std::string first, second, dir; };
std::vector<PortInfo> listPorts() {
    std::vector<PortInfo> v;
    FILE *p = popen("amidi -l 2>/dev/null", "r");
    if (!p) return v;
    char line[256];
    while (std::fgets(line, sizeof line, p)) {
        std::istringstream s(line);
        std::string dir, port, name, w;
        if (!(s >> dir >> port) || port.compare(0, 3, "hw:") != 0) continue;
        while (s >> w) name += (name.empty() ? "" : " ") + w;
        if (std::count(port.begin(), port.end(), ',') == 1) port += ",0";   // hw:0,0 -> hw:0,0,0
        v.push_back({port, name, dir});
    }
    pclose(p);
    return v;
}

void autoPorts(Conf &c) {
    const auto ports = listPorts();
    for (const auto &p : ports) std::printf("epsp: MIDI port %s  %s\n", p.first.c_str(), p.second.c_str());
    auto isLcx = [](const std::string &n) {
        return n.find("LCXL3") != std::string::npos || n.find("Launch Control") != std::string::npos;
    };
    std::string lcxCard;
    if (c.lcxl3 == "auto") {
        c.lcxl3.clear();
        for (const auto &p : ports)
            if (isLcx(p.second) && p.second.find("DAW") != std::string::npos) c.lcxl3 = p.first;
        if (c.lcxl3.empty())                              // no name with DAW: its second port
            for (const auto &p : ports)
                if (isLcx(p.second) && p.first.size() > 2 && p.first.compare(p.first.size() - 2, 2, ",1") == 0) c.lcxl3 = p.first;
    }
    // The LCXL3's ports by their subdevice (hw:X,0,<n>): 0 main, 1 DAW, 2 to DIN Out, 3 to DIN Out 2.
    auto sub = [](const std::string &port) { return port.empty() ? -1 : port.back() - '0'; };
    auto lcxPort = [&](int n) {
        for (const auto &p : ports)
            if (isLcx(p.second) && p.first != c.lcxl3 && p.first.size() > 2 && p.first[p.first.size() - 2] == ',' && sub(p.first) == n)
                return p.first;
        return std::string();
    };
    if (c.keys.empty()) {
        for (const auto &p : ports)
            if (!isLcx(p.second) && p.second.find("DAW") == std::string::npos && p.dir.find('I') != std::string::npos)
                c.keys.push_back(p.first);
        const std::string m = lcxPort(0);            // the LCXL3's main port: its DIN MIDI In
        if (!m.empty()) c.keys.push_back(m);
    }
    for (int i = 1; i < 3; ++i)                      // DIN 1 / DIN 2: the LCXL3's DIN outs
        if (c.out[i] == "auto") c.out[i] = lcxPort(i + 1);
    if (c.out[0] == "auto") {                         // USB: the Cirklon, else the first other device
        c.out[0].clear();
        std::string other;
        for (const auto &p : ports) {
            std::string n = p.second;
            for (char &ch : n) ch = char(std::tolower(static_cast<unsigned char>(ch)));
            if (n.find("cirklon") != std::string::npos && c.out[0].empty()) c.out[0] = p.first;
            if (other.empty() && !isLcx(p.second) && n.find("f_midi") == std::string::npos
                && n.find("daw") == std::string::npos && p.dir.find('O') != std::string::npos) other = p.first;
        }
        if (c.out[0].empty()) c.out[0] = other;
    }
    static const char *const kOut[3] = {"USB", "DIN 1", "DIN 2"};
    for (int i = 0; i < 3; ++i)
        std::printf("epsp: MIDI out %s: %s\n", kOut[i], c.out[i].empty() ? "none" : c.out[i].c_str());
}

// A running MIDI parser over the raw bytes of a port (running status). SysEx: collected (up to
// 64 bytes) for onSysex, F0 ... F7 included.
struct Parser {
    int status = 0, need = 0, have = 0, d[2] = {0, 0};
    bool sysex = false;
    std::vector<uint8_t> sx;
    std::function<void(const std::vector<uint8_t> &)> onSysex;
    template <class F> void feed(int b, F out) {
        if (b == 0xF0) { sysex = true; sx.assign(1, 0xF0); return; }
        if (b == 0xF7) {
            if (sysex && onSysex) { sx.push_back(0xF7); onSysex(sx); }
            sysex = false;
            return;
        }
        if (b >= 0xF8) return;                        // real time
        if (sysex) { if (sx.size() < 64) sx.push_back(uint8_t(b)); return; }
        if (b & 0x80) {
            status = b;
            have = 0;
            const int t = b & 0xF0;
            need = (t == 0xC0 || t == 0xD0) ? 1 : (b >= 0xF0 ? 0 : 2);
            return;
        }
        if (!status || !need) return;
        d[have++] = b;
        if (have < need) return;
        have = 0;
        out(status, d[0], need > 1 ? d[1] : 0);
    }
};

Conf gConf;
std::unique_ptr<eps::Host> gHost;
// A MIDI port through ALSA rawmidi directly, used from the control thread. (Bela's Midi
// class writes through a Xenomai pipe meant for the audio thread; from another thread its
// bytes did not reach the LCXL3.)
struct RawPort {
    snd_rawmidi_t *in = nullptr, *out = nullptr;
    std::string name;
    bool open(const std::string &port, bool output, bool input = true) {   // (an out-only port: input false)
        name = port;
        if (snd_rawmidi_open(input ? &in : nullptr, output ? &out : nullptr, port.c_str(), SND_RAWMIDI_NONBLOCK) < 0) return false;
        return true;
    }
    // the next byte, -1 if none
    int getInput() {
        if (!in) return -1;
        if (pos_ >= len_) {
            const ssize_t n = snd_rawmidi_read(in, buf_, sizeof buf_);
            if (n <= 0) return -1;
            len_ = int(n);
            pos_ = 0;
        }
        return buf_[pos_++];
    }
    // Never blocks for long: a port that takes nothing (wrong port, device busy) gives up
    // after about 100 ms and reports how many bytes went out (-11: none taken).
    int write(const std::vector<uint8_t> &b) {
        if (!out) return 0;
        size_t done = 0;
        for (int tries = 0; done < b.size() && tries < 100; ++tries) {
            const ssize_t n = snd_rawmidi_write(out, b.data() + done, b.size() - done);
            if (n > 0) { done += size_t(n); continue; }
            if (n != -EAGAIN) return int(n);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return done == b.size() ? 1 : (done ? int(done) : -EAGAIN);
    }
    ~RawPort() {
        if (in) snd_rawmidi_close(in);
        if (out) snd_rawmidi_close(out);
    }
private:
    uint8_t buf_[256];
    int len_ = 0, pos_ = 0;
};

std::vector<std::unique_ptr<RawPort>> gKeys;
std::vector<std::unique_ptr<RawPort>> gOuts;     // MIDI out ports that are no keyboard port
RawPort *gOut[3] = {nullptr, nullptr, nullptr};  // USB, DIN 1, DIN 2
std::vector<std::string> gKeysCard;               // the card of each keys port ("hw:1")
std::string gOutCard[3];                          // the card of each MIDI out port
int gFromKeys = -1;                               // the keys port whose MIDI the host is taking now

// "hw:1,0,2" -> "hw:1": ports of one card are one device (the LCXL3's DIN In and Outs).
std::string cardOf(const std::string &port) { return port.substr(0, port.find(',')); }
std::unique_ptr<RawPort> gLcx;

// The LCXL3's output on a thread of its own: a write can wait while the device is busy (a
// picture is 1225 bytes and the device takes a while for it); the control thread only queues.
// A newer picture replaces one still waiting (device test 2026-12-22: pictures piled up, the
// control thread waited with them, seconds of delay and audio blocks skipped).
struct LcxWriter {
    std::mutex mu;
    std::condition_variable cv;
    std::deque<std::vector<uint8_t>> q;
    std::thread th;
    bool stop = false;
    static bool picture(const std::vector<uint8_t> &b) {
        return b.size() > 8 && b[1] == 0x00 && b[2] == 0x20 && b[3] == 0x29 && b[6] == 0x09 && b[7] == 0x35;
    }
    void put(const std::vector<uint8_t> &b) {
        {
            std::lock_guard<std::mutex> g(mu);
            if (picture(b))
                for (auto &w : q) if (picture(w)) { w = b; cv.notify_one(); return; }
            q.push_back(b);
        }
        cv.notify_one();
    }
    template <class F> void start(F write) {
        th = std::thread([this, write] {
            for (;;) {
                std::vector<uint8_t> b;
                {
                    std::unique_lock<std::mutex> g(mu);
                    cv.wait(g, [this] { return stop || !q.empty(); });
                    if (stop && q.empty()) return;
                    b = std::move(q.front());
                    q.pop_front();
                }
                write(b);
            }
        });
    }
    ~LcxWriter() {
        { std::lock_guard<std::mutex> g(mu); stop = true; }
        cv.notify_one();
        if (th.joinable()) th.join();
    }
};
std::unique_ptr<LcxWriter> gLcxOut;
std::thread gControl;
std::atomic<bool> gRun{false};

double nowMs() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

// The control thread: MIDI in, the surface, the effect's real-time routine. Not the audio thread.
void control() {
    // a real-time priority below the audio thread's (Xenomai) but above every normal Linux task:
    // holding the host's lock it must not be pushed aside by the IDE or other programs (the audio
    // thread would find the lock held and leave its block silent)
    {
        sched_param sp{};
        sp.sched_priority = 20;
        if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != 0)
            std::printf("epsp: control thread without real-time priority\n");
    }
    std::vector<Parser> keyParsers(gKeys.size());
    Parser lcxParser;
    lcxParser.onSysex = [](const std::vector<uint8_t> &m) {   // F0 00 20 29 02 15 09 ... F7: a picture taken
        if (m.size() >= 8 && m[1] == 0x00 && m[2] == 0x20 && m[3] == 0x29 && m[6] == 0x09) gHost->lcxAck();
        if (gConf.debug) {
            static int shown = 0;
            if (shown++ < 50) {
                std::printf("epsp: <- LCXL3 SysEx");
                for (size_t i = 0; i < m.size() && i < 16; ++i) std::printf(" %02X", m[i]);
                std::printf("\n");
            }
        }
    };
    bool started = false;
    const double t0 = nowMs();
    while (gRun.load()) {
      try {                                          // an error is reported, the program goes on
        for (size_t k = 0; k < gKeys.size(); ++k)
            for (int b; (b = gKeys[k]->getInput()) >= 0;) {
                gFromKeys = int(k);                  // (toMidiPort: not back to this device)
                keyParsers[k].feed(b, [](int s, int a, int c) { gHost->midi(s, a, c); });
                gFromKeys = -1;
            }
        if (gLcx) {
            if (!started && nowMs() - t0 > 500) {
                std::printf("epsp: LCXL3: DAW mode on, surface start\n");
                gHost->lcxStart();
                started = true;
            }
            for (int b; (b = gLcx->getInput()) >= 0;)
                lcxParser.feed(b, [](int s, int a, int c) {
                    static int shown = 0;
                    if (gConf.debug && shown++ < 200) std::printf("epsp: <- LCXL3 %02X %02X %02X\n", s, a, c);
                    gHost->lcxIn(s, a, c, nowMs());
                });
        }
        gHost->tick(nowMs());
        static double lastReport = 0;
        static long lastMissed = 0;
        if (nowMs() - lastReport > 2000) {           // blocks left silent because the lock was held
            lastReport = nowMs();
            const long m = gHost->missed();
            if (m != lastMissed) std::printf("epsp: %ld audio blocks skipped (lock held by the control thread)\n", m - lastMissed);
            lastMissed = m;
            static long lastOver = 0;
            const long o = gHost->fxOverruns();
            if (o != lastOver) std::printf("epsp: %ld effect blocks late (its core too slow)\n", o - lastOver);
            lastOver = o;
        }
      } catch (const std::exception &e) {
        std::printf("epsp: error: %s\n", e.what());
      }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

}  // namespace

bool setup(BelaContext *context, void *) {
    gConf = readConf("/root/eps-native/epsp.conf");
    autoPorts(gConf);
    eps::HostConfig cfg;
    cfg.sampleRate = context->audioSampleRate;
    cfg.maxBlock = int(context->audioFrames);
    cfg.library = gConf.library;
    cfg.session = "/root/eps-native/epsp-session.txt";
    cfg.pictureAck = true;                           // the LCXL3 answers each picture
    gHost.reset(new eps::Host(cfg));
    gHost->log = [](const std::string &s) { std::printf("epsp: %s\n", s.c_str()); };
    gHost->loadSession();                            // the tracks of the last run
    std::printf("epsp: library %s, effects %s\n", gConf.library.c_str(), gHost->fxSystem() ? "on" : "off (no ROM / OS)");
    for (const std::string &p : gConf.keys) {
        std::unique_ptr<RawPort> m(new RawPort());
        const bool out = p == gConf.out[0] || p == gConf.out[1] || p == gConf.out[2];   // also MIDI out
        if (m->open(p, out)) {
            std::printf("epsp: keys on %s\n", p.c_str());
            for (int i = 0; i < 3; ++i) if (p == gConf.out[i]) gOut[i] = m.get();
            gKeys.push_back(std::move(m));
            gKeysCard.push_back(cardOf(p));
        } else std::printf("epsp: no MIDI on %s\n", p.c_str());
    }
    for (int i = 0; i < 3; ++i) {                    // MIDI out ports of their own
        if (gConf.out[i].empty() || gOut[i]) continue;
        for (int j = 0; j < i; ++j) if (gConf.out[j] == gConf.out[i]) gOut[i] = gOut[j];
        if (gOut[i]) continue;
        std::unique_ptr<RawPort> m(new RawPort());
        if (m->open(gConf.out[i], true, false)) { gOut[i] = m.get(); gOuts.push_back(std::move(m)); }
        else std::printf("epsp: no MIDI out on %s\n", gConf.out[i].c_str());
    }
    for (int i = 0; i < 3; ++i) gOutCard[i] = cardOf(gConf.out[i]);
    gHost->toMidiPort = [](int port, const std::vector<uint8_t> &b) {   // 0 USB, 1 DIN 1, 2 DIN 2, 3 all
        for (int i = 0; i < 3; ++i) {
            if ((port != 3 && port != i) || !gOut[i]) continue;
            if (!gConf.echo && gFromKeys >= 0 && gOutCard[i] == gKeysCard[size_t(gFromKeys)]) continue;   // no MIDI loop
            bool twice = false;                      // (the same port under two names: once)
            for (int j = 0; j < i; ++j) twice = twice || (port == 3 && gOut[j] == gOut[i]);
            if (!twice) gOut[i]->write(b);
        }
    };
    gLcx.reset(new RawPort());
    if (!gConf.lcxl3.empty() && gLcx->open(gConf.lcxl3, true)) {
        std::printf("epsp: Launch Control XL 3 on %s\n", gConf.lcxl3.c_str());
        gLcxOut.reset(new LcxWriter());
        gLcxOut->start([](const std::vector<uint8_t> &b) {
            static int shown = 0, failed = 0;
            const int r = gLcx->write(b);
            if (r != 1 && failed++ < 5) std::printf("epsp: writing to the LCXL3 failed (%d, %u bytes)\n", r, (unsigned)b.size());
            if (gConf.debug && shown++ < 200) {
                std::printf("epsp: -> LCXL3 (%d)", r);
                for (size_t i = 0; i < b.size() && i < 24; ++i) std::printf(" %02X", b[i]);
                std::printf(b.size() > 24 ? " ...\n" : "\n");
            }
        });
        gHost->toSurface = [](const std::vector<uint8_t> &b) { gLcxOut->put(b); };
    } else {
        std::printf("epsp: no Launch Control XL 3 (%s)\n", gConf.lcxl3.empty() ? "not found" : gConf.lcxl3.c_str());
        gLcx.reset();
    }
    gRun.store(true);
    gControl = std::thread(control);
    return true;
}

void render(BelaContext *context, void *) {
    const int n = int(context->audioFrames);
    static std::vector<float> l, r, il, ir;
    if (int(l.size()) < n) { l.assign(size_t(n), 0.f); r.assign(size_t(n), 0.f); il = l; ir = l; }
    const unsigned ins = context->audioInChannels;   // SAMPLE: audio inputs 1-2
    for (int i = 0; i < n; ++i) {
        il[size_t(i)] = ins > 0 ? audioRead(context, i, 0) : 0.f;
        ir[size_t(i)] = ins > 1 ? audioRead(context, i, 1) : il[size_t(i)];
    }
    gHost->render(l.data(), r.data(), n, il.data(), ir.data());
    for (int i = 0; i < n; ++i) {
        audioWrite(context, i, 0, l[size_t(i)] * gConf.gain);
        if (context->audioOutChannels > 1) audioWrite(context, i, 1, r[size_t(i)] * gConf.gain);
    }
}

void cleanup(BelaContext *, void *) {
    gRun.store(false);
    if (gControl.joinable()) gControl.join();
    gHost->toMidiPort = nullptr;
    gKeys.clear();
    gOuts.clear();
    gLcxOut.reset();                                 // (its queue written out first)
    if (gLcx) gLcx->write({0x9F, 0x0C, 0x00});       // DAW mode off: the LCXL3 back in its Custom Mode
    gLcx.reset();
    gHost.reset();
}
