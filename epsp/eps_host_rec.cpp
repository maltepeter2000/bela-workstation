// eps_host_rec — SAMPLE in the native host, as the EPS-16 PLUS samples (Musician's Manual,
// section 5) and as eps~ does it:
//
//   Record (EDIT)      the SAMPLE menu, the input level on the display (and monitor if on)
//   a setting turned   at the level: the settings alone on the display (Peter 2026-12-23);
//                      Record goes back to the level, the next Record arms
//   Record again       armed: recording starts when the input passes THRESHOLD (0: at once),
//                      with PRE TRIG ms from before
//   Record again       stop (armed: back to the level)
//   then               PLAY ROOT KEY: the next key played (keyboard or Play = C3) is the root
//                      key; the recording becomes a wavesample by DEST (SAMPLE OPT): new WS,
//                      replace WS, new layer, new instrument, new chop, replace chop
//   another menu       sampling off (also after a take is placed: Record again for the next)
//
// The audio thread only writes the input into a buffer made beforehand (atomics, no lock);
// everything else runs on the control thread.
#include "eps_host.h"
#include "eps_record.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace eps {

namespace {
float threshLevel(int t) { return t <= 0 ? 0.f : std::pow(10.f, (-57.f + 3.f * float(t)) / 20.f); }
const char *const kRecDest[6] = {"NEW WS", "REPLACE WS", "NEW LAYER", "NEW INST", "NEW CHOP", "REPLACE CHOP"};
const char *const kRecIn[4] = {"IN 1", "IN 2", "IN 1+2", "RESAMPLE"};
}  // namespace

void Host::recInit() {
    const size_t n = size_t(cfg_.sampleRate * kRecSeconds);
    rec_.buf.assign(n, 0.f);
    rec_.pre.assign(size_t(cfg_.sampleRate * 0.13) + 1, 0.f);
}

// ---- audio thread ------------------------------------------------------------------------

void Host::recBlock(const float *in, int n) {
    const int st = rec_.state.load(std::memory_order_acquire);
    if (st < kRecLevel || st > kRecRecording || !in) return;
    float peak = 0;
    for (int i = 0; i < n; ++i) peak = std::max(peak, std::fabs(in[i]));
    if (peak > rec_.peak.load(std::memory_order_relaxed)) rec_.peak.store(peak, std::memory_order_relaxed);
    const size_t P = rec_.pre.size();
    if (st == kRecArmed) {
        const float th = threshLevel(rec_.thresh);
        int start = -1;
        for (int i = 0; i < n && start < 0; ++i) if (std::fabs(in[i]) >= th) start = i;
        if (start < 0) {                             // keep the last ms for PRE TRIG
            for (int i = 0; i < n; ++i) { rec_.pre[rec_.preW] = in[i]; rec_.preW = (rec_.preW + 1) % P; }
            return;
        }
        const size_t pre = std::min(P - 1, size_t(cfg_.sampleRate * rec_.preMs / 1000.0));
        size_t len = 0;
        for (size_t k = 0; k < pre; ++k) rec_.buf[len++] = rec_.pre[(rec_.preW + P - pre + k) % P];
        for (int i = start; i < n && len < rec_.buf.size(); ++i) rec_.buf[len++] = in[i];
        rec_.len.store(len, std::memory_order_release);
        rec_.state.store(kRecRecording, std::memory_order_release);
        return;
    }
    if (st == kRecRecording) {
        size_t len = rec_.len.load(std::memory_order_relaxed);
        for (int i = 0; i < n && len < rec_.buf.size(); ++i) rec_.buf[len++] = in[i];
        rec_.len.store(len, std::memory_order_release);
        if (len >= rec_.buf.size()) rec_.state.store(kRecRootKey, std::memory_order_release);   // full: stop
    }
}

// ---- control thread ----------------------------------------------------------------------

// Record in EDIT: SAMPLE menu + level, then arm, then stop.
void Host::recPress() {
    const int st = rec_.state.load();
    if (st == kRecOff || st == kRecRootKey) {
        rec_.settings = false;
        rec_.state.store(kRecLevel);
        recShow(true);
    } else if (st == kRecLevel && rec_.settings) {   // from the settings back to the level
        rec_.settings = false;
        recShow(true);
    } else if (st == kRecLevel) {
        rec_.preW = 0;
        std::fill(rec_.pre.begin(), rec_.pre.end(), 0.f);
        rec_.len.store(0);
        rec_.state.store(kRecArmed);
        recShow(true);
    } else if (st == kRecArmed) {
        rec_.state.store(kRecLevel);
        recShow(true);
    } else if (st == kRecRecording) {
        rec_.state.store(kRecRootKey);
        recShow(true);
    }
}

void Host::recOff() {
    if (rec_.state.load() != kRecOff) rec_.state.store(kRecOff);
    rec_.settings = false;
}

// The display while sampling: state, level (peak since the last call), seconds.
void Host::recShow(bool force) {
    const int st = rec_.state.load();
    if (st == kRecOff || (st == kRecLevel && rec_.settings)) return;
    const float pk = rec_.peak.exchange(0.f);
    rec_.shownPeak = std::max(pk, rec_.shownPeak * 0.7f);
    static const char *const kSt[5] = {"", "SAMPLE LEVEL", "SAMPLE ARMED", "RECORDING", "PLAY ROOT KEY"};
    char lvl[24], sec[24];
    const float db = rec_.shownPeak > 1e-5f ? 20.f * std::log10(rec_.shownPeak) : -99.f;
    std::snprintf(lvl, sizeof lvl, "%s%.0f DB", db >= -0.5f ? "CLIP " : "", db);
    std::snprintf(sec, sizeof sec, "%.1f S %s", double(rec_.len.load()) / cfg_.sampleRate,
                  st == kRecRootKey ? "KEY / PLAY" : kRecDest[std::clamp(rec_.dest, 0, 5)]);
    if (force || st != rec_.shownState || st == kRecRootKey) show(kSt[st], st == kRecRootKey ? "PLAY ROOT KEY" : lvl, sec);
    rec_.shownState = st;
    if (st != kRecRootKey) {                         // the level as a bar (the picture covers the text)
        gfxKind_ = 4;
        gfxLevelDb_ = db;
        gfxTitle_ = std::string(kSt[st]) + " " + lvl;
        gfxLine2_ = sec;
        gfxPending_ = true;
    }
}

// RESAMPLE WITH EFFECT (as the EPS-16 PLUS, COMMAND/Wave): the selected wavesample plays on one
// key, the main out (L+R, L or R, with the effect) is recorded for the time set, then it
// replaces that wavesample (root key = the key played). Everything that sounds meanwhile is in it.
void Host::rsStart(int key, int tenths, int out) {
    rs_.on = true;
    rs_.key = key;
    rs_.endMs = nowMs_ + tenths * 100.0;
    rs_.saved[0] = rec_.input; rs_.saved[1] = rec_.dest; rs_.saved[2] = rec_.thresh; rs_.saved[3] = rec_.rsOut;
    rec_.input = 3;
    rec_.rsOut = out;
    rec_.dest = int(RecordDest::Replace);
    rec_.len.store(0);
    rec_.state.store(kRecRecording);
    if (Sampler *s = tracks_[sel_].sampler.get()) s->noteOn(key, 100);
}

// From tick: the time is over: the key up, the take placed.
void Host::rsTick(double nowMs) {
    if (!rs_.on || nowMs < rs_.endMs) return;
    {
        std::lock_guard<std::mutex> g(mu_);
        if (Sampler *s = tracks_[sel_].sampler.get()) s->noteOff(rs_.key);
        rec_.root = rs_.key;
        rec_.state.store(kRecPlacing);
    }
    recPlace();
    std::lock_guard<std::mutex> g(mu_);
    rec_.input = rs_.saved[0]; rec_.dest = rs_.saved[1]; rec_.thresh = rs_.saved[2]; rec_.rsOut = rs_.saved[3];
    rs_.on = false;
}

// A key played while waiting for the root key (from midi(), under the lock): placed in tick.
bool Host::recRootKey(int note) {
    if (rec_.state.load() != kRecRootKey) return false;
    rec_.root = note;
    rec_.state.store(kRecPlacing);
    return true;
}

// The recording into the instrument (from tick, without the lock).
void Host::recPlace() {
    const size_t len = rec_.len.load();
    std::vector<float> take(rec_.buf.begin(), rec_.buf.begin() + std::min(len, rec_.buf.size()));
    std::unique_lock<std::mutex> g(mu_);
    Sampler *s = tracks_[sel_].sampler.get();
    Instrument base;
    int dest = rec_.dest;
    if (s) base = s->instrument();
    else { newInstrument(base); dest = int(RecordDest::NewInstrument); }
    const int layer = editor_.layer, ws = editor_.ws, root = rec_.root, k = sel_;
    const int engine = s ? s->engine() : 0, patch = s ? s->patch() : 0;
    g.unlock();
    std::string err;
    bool ok = take.size() >= 16;
    if (!ok) err = "NOTHING RECORDED";
    const int rateIdx = kRecordRateIndex[std::clamp(rec_.rate, 0, 6)];
    int wsOut = 0, layerOut = layer, count = 0;
    std::vector<uint8_t> file;
    Instrument out;
    if (ok) {
        const std::vector<int16_t> pcm = engine == Sampler::kEngineClassic   // the classic's input and converter
            ? classicSampling(take, cfg_.sampleRate, sampleRateOfIndex(rateIdx))
            : resampleRecording(take, cfg_.sampleRate, sampleRateOfIndex(rateIdx), rec_.filter);
        if (dest == int(RecordDest::NewInstrument)) newInstrument(base);
        if (dest == int(RecordDest::NewChop) || dest == int(RecordDest::ReplaceChop))
            wsOut = placeChop(base, dest == int(RecordDest::NewChop) ? -1 : layer, dest == int(RecordDest::ReplaceChop),
                              pcm, rateIdx, root, rec_.chopSens, rec_.chopLimit, count, err);
        else
            wsOut = placeRecording(base, RecordDest(dest), layer, ws, pcm, rateIdx, root, layerOut, err);
        ok = wsOut > 0 && buildInstrument(base, file, err) && parseInstrument(file.data(), file.size(), base.name, out, err);
    }
    std::unique_ptr<Sampler> made;
    if (ok) {
        Sampler::Settings set;
        set.sampleRate = cfg_.sampleRate;
        set.maxVoices = Sampler::maxVoicesOf(engine);
        made.reset(new Sampler(set));
        ok = made->load(out, err);
        if (ok) { made->setEngine(engine); made->setPatch(patch); }
    }
    g.lock();
    rec_.state.store(kRecOff);                       // done: Record starts the next one
    if (!ok || k != sel_) { show("SAMPLE", "FAILED", err); return; }
    if (rs_.on && s && !cmdOld_) {                   // RESAMPLE W EFFECT: OLD / NEW as a WAVE command
        cmdSel_[0] = editor_.layer; cmdSel_[1] = editor_.ws;
        cmdOld_ = std::move(tracks_[k].sampler);
        tracks_[k].sampler = std::move(made);
        cmdShowingOld_ = false;
        editor_.layer = layerOut;
        editor_.ws = wsOut;
        editor_.fit(tracks_[k].sampler->instrument());
        lcx_.status.cmd = 2;
        cmdShow();
        return;
    }
    trash_.push_back(std::move(tracks_[k].sampler));
    tracks_[k].sampler = std::move(made);
    tracks_[k].name = out.name;
    if (dest == int(RecordDest::NewChop) || dest == int(RecordDest::ReplaceChop)) {
        for (size_t l = 0; l < out.layers.size(); ++l)
            for (uint8_t key : out.layers[l].keyMap) if (key == wsOut) layerOut = int(l);
    }
    editor_.layer = layerOut;
    editor_.ws = wsOut;
    editor_.fit(tracks_[k].sampler->instrument());
    fit();
    changed();
    char b[24];
    if (count > 1) std::snprintf(b, sizeof b, "%d CHOPS", count);
    else std::snprintf(b, sizeof b, "WS %d", editor_.wsPosition(tracks_[k].sampler->instrument()));
    show("SAMPLE DONE", b, "ROOT " + std::to_string(root));
}

// The SAMPLE / SAMPLE OPT cells (kind r): the value as text, a step.
std::string Host::recText(const char *n) {
    char b[24];
    const std::string s = n;
    if (s == "rate") { std::snprintf(b, sizeof b, "%.1f KHZ", sampleRateOfIndex(kRecordRateIndex[std::clamp(rec_.rate, 0, 6)]) / 1000.0); return b; }
    if (s == "thresh") { if (!rec_.thresh) return "OFF"; std::snprintf(b, sizeof b, "%d DB", -57 + 3 * rec_.thresh); return b; }
    if (s == "pre") return std::to_string(rec_.preMs) + " MS";
    if (s == "input") return kRecIn[std::clamp(rec_.input, 0, 3)];
    if (s == "chopsens") return std::to_string(rec_.chopSens);
    if (s == "choplimit") return std::to_string(rec_.chopLimit);
    if (s == "monitor") return rec_.monitor ? "ON" : "OFF";
    if (s == "filter") return rec_.filter ? "ON" : "OFF";
    if (s == "dest") return kRecDest[std::clamp(rec_.dest, 0, 5)];
    return "--";
}

void Host::recStep(const char *n, int d) {
    const std::string s = n;
    const int st = d > 0 ? 1 : -1;
    if (s == "rate") rec_.rate = std::clamp(rec_.rate + st, 0, 6);
    else if (s == "thresh") rec_.thresh = std::clamp(rec_.thresh + st, 0, 19);
    else if (s == "pre") rec_.preMs = std::clamp(rec_.preMs + d, 0, 127);
    else if (s == "input") rec_.input = std::clamp(rec_.input + st, 0, 3);
    else if (s == "chopsens") rec_.chopSens = std::clamp(rec_.chopSens + st, 1, 10);
    else if (s == "choplimit") rec_.chopLimit = std::clamp(rec_.chopLimit + st, 2, 32);
    else if (s == "monitor") rec_.monitor = st > 0;
    else if (s == "filter") rec_.filter = st > 0;
    else if (s == "dest") rec_.dest = std::clamp(rec_.dest + st, 0, 5);
}

}  // namespace eps
