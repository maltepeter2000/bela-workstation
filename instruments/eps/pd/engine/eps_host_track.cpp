// eps_host_track — TRACK MODE extras of the native host (layout 2026-12-17):
//
//   Shift + pad n      the settings of track n on encoder row 1 (until a pad, Page or Shift +
//                      pad again): MIDI IN, MIDI OUT, TRIGGER NOTE, ENGINE, VOLUME, PAN,
//                      OUTPUT, FX. Rows 2-3: nothing yet (SysEx with the real EPS later).
//   Shift + Record     the track commands, each press the next: COPY TO (R1 E1 the track),
//                      DUPLICATE (into the next empty track), DELETE (the track empty, its
//                      settings as at the start), RENAME (not yet); Play runs it.
#include "eps_host.h"

#include <algorithm>
#include <cstring>

namespace eps {

namespace {
const char *const kTs[8] = {"MIDI IN", "MIDI OUT", "TRIGGER NOTE", "ENGINE", "VOLUME", "PAN", "OUTPUT", "FX"};
const char *const kTc[4] = {"COPY TO", "DUPLICATE", "DELETE TRACK", "RENAME"};
std::string noteName(int n) {
    static const char *const k[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(k[((n % 12) + 12) % 12]) + std::to_string(n / 12 - 2);   // 60 = C3 (as the EPS)
}
}  // namespace

std::string Host::tsText(int e) {
    const Track &T = tracks_[tsTrack_];
    switch (e) {
        case 0: return T.channel ? std::to_string(T.channel) : "SELECTED";
        case 1: return T.mout ? std::to_string(T.mout) : "OFF";
        case 2: return noteName(T.trigger);
        case 3: {
            static const char *const k[3] = {"EPS", "CLASSIC", "MIRAGE"};
            return T.sampler ? k[std::clamp(T.sampler->engine(), 0, 2)] : "-";
        }
        case 4: return std::to_string(T.vol);
        case 5: return std::to_string(T.pan);
        case 6: {
            static const char *const k[4] = {"WS BUS", "FX1", "DRY", "AUX"};
            return k[std::clamp(T.out, 0, 3)];
        }
        case 7: return T.fx ? "ON" : "OFF";
    }
    return "";
}

void Host::tsOpen(int k) {
    if (tsTrack_ == k) { tsTrack_ = -1; showMenu(); return; }   // Shift + the same pad: closed
    tsTrack_ = k;
    tsShow();
}

void Host::tsShow() {
    const Track &T = tracks_[tsTrack_];
    show("TRACK " + std::to_string(tsTrack_ + 1) + " SETTINGS", T.sampler ? T.name : "EMPTY", "SHIFT+PAD: CLOSE");
    labelControls();
}

void Host::tsStep(int e, int d) {
    Track &T = tracks_[tsTrack_];
    const int s = d > 0 ? 1 : -1;
    switch (e) {
        case 0: T.channel = std::clamp(T.channel + s, 0, 16); break;
        case 1: T.mout = std::clamp(T.mout + s, 0, 16); break;
        case 2: T.trigger = std::clamp(T.trigger + s, 21, 108); break;
        case 3: if (T.sampler) T.sampler->setEngine(std::clamp(T.sampler->engine() + s, 0, 2)); break;
        case 4: T.vol = std::clamp(T.vol + d, 0, 127); break;
        case 5: T.pan = std::clamp(T.pan + d, -64, 63); break;
        case 6: T.out = std::clamp(T.out + s, 0, 3); break;
        case 7: T.fx = s > 0; break;
        default: return;
    }
    changed();
    pop(kTs[e], tsText(e));
}

// The labels of row 1 while the settings are open.
void Host::tsLabels(const std::function<void(int, const std::string &, const std::string &)> &label) {
    for (int e = 0; e < 24; ++e)
        label(Lcx3::kEncoderTarget + e, e < 8 ? kTs[e] : "-", e < 8 ? tsText(e) : "");
}

// ---- track commands -------------------------------------------------------------------------

void Host::tcNext() {
    tcPick_ = tcOpen_ ? (tcPick_ + 1) % 4 : 0;
    tcOpen_ = true;
    if (tcTo_ < 0) tcTo_ = (sel_ + 1) % kTracks;
    tcShow();
}

void Host::tcShow() {
    std::string v = "PLAY = RUN";
    if (tcPick_ == 0) v = "TO TRACK " + std::to_string(tcTo_ + 1) + "  PLAY";
    if (tcPick_ == 3) v = "NOT YET";
    show("TRACK " + std::to_string(sel_ + 1), kTc[tcPick_], v);
    labelControls();
}

void Host::tcTarget(int d) {
    tcTo_ = std::clamp(tcTo_ + (d > 0 ? 1 : -1), 0, kTracks - 1);
    tcShow();
}

// Play: run it (with the lock held).
void Host::tcRun() {
    Track &T = tracks_[sel_];
    tcOpen_ = false;
    if (tcPick_ == 3) { pop("RENAME", "NOT YET"); return; }
    if (tcPick_ == 2) {                              // DELETE: empty, settings as at the start
        if (T.sampler) trash_.push_back(std::move(T.sampler));
        const int ch = sel_ + 1;
        T.name.clear(); T.file.clear(); T.index = 0;
        T.channel = ch; T.vol = 127; T.pan = 0; T.send[0] = T.send[1] = T.send[2] = 0;
        T.out = kOutWs; T.fx = true; T.mout = 0; T.trigger = 60;
        changed();
        show("TRACK " + std::to_string(sel_ + 1), "DELETED", "EMPTY");
        return;
    }
    int to = tcTo_;
    if (tcPick_ == 1) {                              // DUPLICATE: the next empty track
        to = -1;
        for (int i = 1; i < kTracks && to < 0; ++i)
            if (!tracks_[(sel_ + i) % kTracks].sampler) to = (sel_ + i) % kTracks;
        if (to < 0) { pop("DUPLICATE", "NO EMPTY TRACK"); return; }
    }
    if (to == sel_) { pop(kTc[tcPick_], "SAME TRACK"); return; }
    Track &D = tracks_[to];
    std::string err;
    std::unique_ptr<Sampler> made;
    if (T.sampler) {
        Sampler::Settings set;
        set.sampleRate = cfg_.sampleRate;
        set.maxVoices = Sampler::maxVoicesOf(T.sampler->engine());
        made.reset(new Sampler(set));
        if (!made->load(T.sampler->instrument(), err)) { pop(kTc[tcPick_], up20(err)); return; }
        made->setEngine(T.sampler->engine());
        made->setPatch(T.sampler->patch());
    }
    if (D.sampler) trash_.push_back(std::move(D.sampler));
    D.sampler = std::move(made);
    D.name = T.name; D.file = T.file; D.index = T.index;
    D.vol = T.vol; D.pan = T.pan; std::copy(T.send, T.send + 3, D.send);
    D.out = T.out; D.fx = T.fx; D.trigger = T.trigger;   // MIDI IN / OUT stay the target's
    changed();
    show("TRACK " + std::to_string(sel_ + 1), std::string(kTc[tcPick_]) + " DONE", "TRACK " + std::to_string(to + 1));
}

}  // namespace eps
