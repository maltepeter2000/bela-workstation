// eps_host_auto — AUTO SAMPLE in the native host (as eps~ had it in Pd, Peter 2026-12-06 / 12-23):
// a plugin track (9-16) or an external instrument (MIDI out on its channel, the audio at the
// input) played key by key and sampled into a new instrument on the selected EPS track.
//
//   INST commands  AUTO SAMPLE: SRC (TRACK 9-16 or EXT), LO, HI, COUNT (samples per layer, spread
//                  from LO to HI), VEL (velocity layers 1-8, each played with the top of its
//                  range), HOLD, REL (key down, then the tail, in 1/10 s)
//                  AUTO SMPL SETUP: ROOT (CENTER: the keys around each root, BOTTOM: from it up
//                  to the next), LOOP (a loop in the held part, LOOP UNTIL RELEASE), SIZE (the
//                  most memory, 0.1 MB steps up to 2.0 MB: longer takes are cut), CH and IN (EXT:
//                  its MIDI channel, the input), RATE (as SAMPLE's)
//   Play           starts (a track holding an instrument asks first); Play again or Shift + Play
//                  stops it, nothing is kept
// The takes are recorded dry (the plugin's own output, before the mixer and the inserts), then
// trimmed (from -50 dB of each take's peak, 2 ms before, to -60 dB, 20 ms after), normalized
// together (the velocity steps stay, at most +30 dB) and built by eps::buildAutoSample.
#include "eps_host.h"
#include "eps_record.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace eps {

std::vector<int> Host::asNotes() const {
    std::vector<int> v;
    const int lo = std::min(as_.lo, as_.hi), hi = std::max(as_.lo, as_.hi);
    const int c = std::clamp(as_.count, 1, hi - lo + 1);
    for (int i = 0; i < c; ++i) {
        const int k = c == 1 ? lo : lo + int(std::lround(double(i) * (hi - lo) / (c - 1)));
        if (v.empty() || v.back() != k) v.push_back(k);
    }
    return v;
}

namespace {
std::vector<std::pair<int, int>> velRanges(int vel) {
    std::vector<std::pair<int, int>> r;
    vel = std::clamp(vel, 1, 8);
    for (int i = 0; i < vel; ++i) r.push_back({i * 128 / vel, (i + 1) * 128 / vel - 1});
    return r;
}
long budgetWords(int size) {
    return std::min<long>(long(std::clamp(size, 1, 20)) * kSampleMemoryWords / 20L, kSampleMemoryWords - 300);
}
}  // namespace

// "1.2/2.0 MB": what the takes need at most (before trimming), what SIZE allows
std::string Host::asNeed() const {
    const double rate = sampleRateOfIndex(kRecordRateIndex[std::clamp(rec_.rate, 0, 6)]);
    const double need = double(asNotes().size()) * std::clamp(as_.vel, 1, 8) * (as_.hold + as_.rel) / 10.0 * rate * 2.0 /
                        (1024.0 * 1024.0);
    char b[32];
    std::snprintf(b, sizeof b, "%.1f/%.1f MB", need, as_.size / 10.0);
    return b;
}

// a key to the source (lock held): the plugin, or MIDI out on EXT's channel
void Host::asNote(int note, int vel) {
    if (as_.ext) {
        const std::vector<uint8_t> b = {uint8_t((vel ? 0x90 : 0x80) | ((as_.ch - 1) & 15)), uint8_t(note & 127), uint8_t(vel & 127)};
        if (toMidiPort) toMidiPort(std::clamp(tracks_[std::clamp(as_.dest, 0, kTracks - 1)].mport, 0, 3), b);   // (the port of the track sampled into)
        else if (toMidiOut) toMidiOut(b);
        return;
    }
    if (as_.track >= 0 && tracks_[as_.track].plug) tracks_[as_.track].plug->midi(vel ? 0x90 : 0x80, note, vel);
}

// Play on AUTO SAMPLE (lock held)
void Host::asStart() {
    const char *const name = "AUTO SAMPLE";
    if (as_.phase) { asCancel(); return; }
    const bool ext = as_.src <= 8;
    const int k = std::clamp(as_.src, 9, 16) - 1;
    if (!ext && !tracks_[k].plug) { show(name, "NO PLUGIN", "ON TRACK " + std::to_string(k + 1)); return; }
    if (tracks_[sel_].plug || (!ext && sel_ == k)) { show(name, "SELECT AN EPS TRACK", ""); return; }
    const int st = rec_.state.load();
    if (cmdOld_ || rs_.on || (st != kRecOff && st != kRecLevel)) { show(name, "BUSY", ""); return; }
    const std::vector<int> notes = asNotes();
    as_.ranges = velRanges(as_.vel);
    if (notes.size() * as_.ranges.size() > 127) { show(name, "127 SAMPLES AT MOST", ""); return; }
    const double rate = sampleRateOfIndex(kRecordRateIndex[std::clamp(rec_.rate, 0, 6)]);
    const long perTake = budgetWords(as_.size) / long(notes.size() * as_.ranges.size()) - 8;
    if (perTake < long(0.1 * rate)) { show(name, "TOO MANY FOR SIZE", ""); return; }
    as_.capN = size_t(double(perTake) * cfg_.sampleRate / rate);
    as_.holdN = size_t(as_.hold / 10.0 * cfg_.sampleRate);
    if (double(perTake) / rate < (as_.hold + as_.rel) / 10.0) {
        char b[64];
        std::snprintf(b, sizeof b, "auto sample: takes cut to %.1f s (size %.1f MB)", double(perTake) / rate, as_.size / 10.0);
        say(b);
    }
    if (st == kRecLevel) recOff();
    as_.ext = ext;
    as_.track = ext ? -1 : k;
    as_.dest = sel_;
    as_.notes.clear(); as_.velo.clear(); as_.layer.clear(); as_.bufs.clear();
    for (size_t l = 0; l < as_.ranges.size(); ++l)
        for (int nn : notes) {
            as_.notes.push_back(nn);
            as_.velo.push_back(as_.ranges[l].second);
            as_.layer.push_back(int(l));
        }
    as_.rateIndex = kRecordRateIndex[std::clamp(rec_.rate, 0, 6)];
    std::string nm = ext ? "EXT CH " + std::to_string(as_.ch) : tracks_[k].name;
    if (!ext && tracks_[k].plug) nm = tracks_[k].plug->name() + (tracks_[k].name.empty() ? "" : " " + tracks_[k].name);
    for (char &c : nm) c = c == '_' ? ' ' : char(std::toupper(static_cast<unsigned char>(c)));
    as_.name = nm.empty() ? "AUTO SAMPLE" : nm.substr(0, 12);
    as_.take = 0;
    if (Sampler *s = tracks_[sel_].sampler.get()) s->allNotesOff();
    asTake();
}

// the next take (lock held): its buffer, the key down
void Host::asTake() {
    const int t = as_.take;
    as_.cur.assign(std::min(size_t((as_.hold + as_.rel + 2) / 10.0 * cfg_.sampleRate), as_.capN), 0.f);
    as_.len = 0;
    as_.on = true;
    as_.phase = 1;
    as_.untilMs = nowMs_ + std::max(1, as_.hold) * 100.0;
    asNote(as_.notes[size_t(t)], std::max(1, as_.velo[size_t(t)]));
    show("AUTO SAMPLE", "L" + std::to_string(as_.layer[size_t(t)] + 1) + " " + ptNoteName(as_.notes[size_t(t)]) + " " +
                            std::to_string(t + 1) + "/" + std::to_string(as_.notes.size()),
         "PLAY = STOP");
}

// (render, lock held) the take: the plugin's dry output, or the input
void Host::asCapture(const float *a, const float *b, int n) {
    size_t len = as_.len;
    for (int i = 0; i < n && len < as_.cur.size(); ++i) as_.cur[len++] = b ? 0.5f * (a[i] + b[i]) : a[i];
    as_.len = len;
}

void Host::asCancel() {
    if (!as_.phase) return;
    if (as_.phase == 1 && as_.take < int(as_.notes.size())) asNote(as_.notes[size_t(as_.take)], 0);
    as_.on = false;
    as_.phase = 0;
    as_.cur.clear();
    as_.bufs.clear();
    show("AUTO SAMPLE", "CANCELLED", "");
}

void Host::asTick(double nowMs) {
    if (!as_.phase || nowMs < as_.untilMs) return;
    std::unique_lock<std::mutex> g(mu_);
    if (as_.phase == 1) {                            // key up, then the tail
        asNote(as_.notes[size_t(as_.take)], 0);
        as_.phase = 2;
        as_.untilMs = nowMs + std::max(1, as_.rel) * 100.0;
        return;
    }
    if (as_.phase != 2) return;
    as_.on = false;
    as_.cur.resize(as_.len);
    as_.bufs.push_back(std::move(as_.cur));
    as_.cur.clear();
    if (++as_.take < int(as_.notes.size())) { asTake(); return; }
    as_.phase = 0;
    show("AUTO SAMPLE", "DATA BEING PROCESSED", "");
    g.unlock();
    flush();
    asFinish();
}

// the takes into a new instrument on the track chosen at the start (without the lock: the
// samplers swap under it at the end)
void Host::asFinish() {
    const char *const title = "AUTO SAMPLE";
    std::vector<std::vector<float>> bufs;
    bufs.swap(as_.bufs);
    const double sr = cfg_.sampleRate;
    float peak = 0;
    for (const auto &b : bufs) for (float v : b) peak = std::max(peak, std::fabs(v));
    if (peak < 1e-5f) { show(title, "NOTHING RECORDED", ""); return; }
    const float gain = std::min(0.95f / peak, 31.6f);
    const size_t pre = size_t(0.002 * sr), post = size_t(0.02 * sr), fadeN = size_t(0.01 * sr);
    std::vector<std::vector<float>> takes;
    std::vector<size_t> starts;
    for (auto &b : bufs) {
        if (b.size() >= as_.capN && b.size() > fadeN)   // cut at SIZE: faded out
            for (size_t i = 0; i < fadeN; ++i) b[b.size() - 1 - i] *= float(i) / float(fadeN);
        float pk = 0;
        for (float v : b) pk = std::max(pk, std::fabs(v));
        size_t a = 0, e = b.size();
        if (pk > 0) {
            while (a < b.size() && std::fabs(b[a]) < pk * 0.00316f) ++a;
            while (e > a && std::fabs(b[e - 1]) < pk * 0.001f) --e;
        }
        a = a > pre ? a - pre : 0;
        e = std::min(b.size(), e + post);
        starts.push_back(a);
        std::vector<float> t(b.begin() + long(a), b.begin() + long(std::max(a, e)));
        for (float &v : t) v *= gain;
        takes.push_back(std::move(t));
    }
    const std::vector<int> notes = asNotes();
    std::vector<std::pair<int, int>> zone(notes.size());
    for (size_t i = 0; i < notes.size(); ++i) {
        int lo = 21, hi = 108;
        if (as_.root == 1) {                         // BOTTOM: from its root up to the next
            if (i > 0) lo = notes[i];
            if (i + 1 < notes.size()) hi = notes[i + 1] - 1;
        } else {                                     // CENTER: between the midpoints
            if (i > 0) lo = (notes[i - 1] + notes[i]) / 2 + 1;
            if (i + 1 < notes.size()) hi = (notes[i] + notes[i + 1]) / 2;
        }
        zone[i] = {lo, hi};
    }
    const double to = sampleRateOfIndex(as_.rateIndex);
    std::vector<AutoTake> all;
    for (size_t t = 0; t < as_.notes.size() && t < takes.size(); ++t) {
        AutoTake m;
        m.layer = as_.layer[t];
        m.root = as_.notes[t];
        const size_t zi = size_t(std::find(notes.begin(), notes.end(), as_.notes[t]) - notes.begin());
        m.lo = zone[std::min(zi, zone.size() - 1)].first;
        m.hi = zone[std::min(zi, zone.size() - 1)].second;
        m.loop = as_.loop != 0;
        const size_t held = as_.holdN > starts[t] ? as_.holdN - starts[t] : 0;
        m.sustain = uint32_t(double(std::min(held, takes[t].size())) * to / sr);
        m.pcm = resampleRecording(takes[t], sr, to, rec_.filter);
        all.push_back(std::move(m));
    }
    Instrument base, out;
    std::vector<uint8_t> file;
    std::string err;
    Sampler::Settings set;
    set.sampleRate = cfg_.sampleRate;
    std::unique_ptr<Sampler> made(new Sampler(set));
    if (!buildAutoSample(base, all, as_.ranges, as_.rateIndex, as_.name, err) || !buildInstrument(base, file, err) ||
        !parseInstrument(file.data(), file.size(), base.name, out, err) || !made->load(out, err)) {
        show(title, "FAILED", up20(err));
        return;
    }
    std::lock_guard<std::mutex> g(mu_);              // the swap
    const int k = std::clamp(as_.dest, 0, kTracks - 1);
    Track &T = tracks_[k];
    if (T.sampler) trash_.push_back(std::move(T.sampler));
    plugDrop(k);
    T.sampler = std::move(made);
    T.name = out.name;
    T.file.clear();
    T.index = 0;
    T.cleanHash = 0;
    if (k == sel_) { editor_.fit(T.sampler->instrument()); fit(); }
    changed();
    show(title, "DONE " + std::to_string(out.layers.size()) + " L " + std::to_string(out.waveSamples.size()) + " WS",
         "TRACK " + std::to_string(k + 1));
    say("auto sample: " + out.name + " on track " + std::to_string(k + 1));
}

}  // namespace eps
