// eps_host_track — TRACK MODE extras of the native host (layout 2026-12-17):
//
//   Shift + pad n      the settings of track n on encoder row 1 (until a pad, Page or Shift +
//                      pad again): MIDI IN, MIDI OUT, TRIGGER NOTE, ENGINE, VOLUME, PAN,
//                      OUTPUT, FX; row 2: ROOT, SCALE (the pads' notes with KEYS or the held
//                      mode button: eps_scales.h). Row 3: nothing yet (SysEx with the real EPS later).
//   TRIGGER NOTE: what Play sounds in EDIT: C2, C3, C4, ARP (C3 Eb3 G3 Bb3 C4 up, 16ths at
//                      120 BPM, while held), CHORD (C3 minor 7: C3 Eb3 G3 Bb3).
//   Shift + Record     the track commands, each press the next: COPY TO (R1 E1 the track),
//                      DUPLICATE (into the next empty track), DELETE (the track empty, its
//                      settings as at the start), RENAME (12 characters on R1 E1-E8 and R2 E1-E4,
//                      the instrument's name), SAVE AS (a name as RENAME: a new file in the folder
//                      the instrument came from, inside a raw image into the image), DELETE FILE
//                      (what the browser has chosen: an instrument or an empty folder in an image,
//                      an EFE file), RENAME FILE (the browser's choice named anew: an EFE with
//                      the instrument in it, an instrument, bank or folder in an image, a
//                      library folder, a performance; eps_host_session.cpp), SAVE BANK (tracks 1-8 as a bank into the browser's folder,
//                      the name as RENAME; eps_host_bank.cpp), CREATE DIR (a folder there, named
//                      so), TW LIBRARY (every transwave layer of the library as its own EFE in
//                      TRANSWAVES/, counted first: eps_host_twlib.cpp); Play runs it.
#include "eps_host.h"

#include <algorithm>
#include <cstring>

#include "eps_scales.h"

namespace eps {

namespace {
const char *const kTs[14] = {"MIDI IN", "MIDI OUT", "TRIGGER NOTE", "ENGINE", "VOLUME", "PAN", "OUTPUT", "FX",
                             "ROOT", "SCALE", "OCTAVE",     // 8-10: the pads' notes (KEYS, held mode button)
                             "MIDI SEND", "LOCAL", "MIDI PORT"};   // 11-13: MIDI out of the pads and Play
// the settings on the encoders (Peter 2026-12-23: TRIGGER NOTE off the surface, OCTAVE beside
// ROOT and SCALE; MIDI SEND, LOCAL, MIDI PORT): row 1 E1-E7, row 2 E1-E6; -1 none (row 3: the
// inserts, 16-23)
const int kTsRow1[8] = {0, 1, 3, 4, 5, 6, 7, -1}, kTsRow2[8] = {8, 9, 10, 11, 12, 13, -1, -1};
int tsKey(int e) { return e < 8 ? kTsRow1[e] : e < 16 ? kTsRow2[e - 8] : e; }
const char *const kTc[Host::kTcCount] = {"COPY TO", "DUPLICATE", "DELETE TRACK", "RENAME", "SAVE AS", "DELETE FILE",
                                         "RENAME FILE", "SAVE BANK", "CREATE DIR", "TW LIBRARY"};
}  // namespace

std::string Host::tsText(int e) {
    const Track &T = tracks_[tsTrack_];
    switch (e) {
        case 0: return T.channel ? std::to_string(T.channel) : "SELECTED";
        case 1: return T.mout ? std::to_string(T.mout) : "OFF";
        case 2: {
            static const char *const k[3] = {"C2", "C3", "C4"};   // (ARP and CHORD gone, Peter 2026-12-23)
            return k[std::clamp(T.trigger, 0, 2)];
        }
        case 3: {
            return T.sampler ? Sampler::engineName(T.sampler->engine()) : "-";
        }
        case 4: return std::to_string(T.vol);
        case 5: return std::to_string(T.pan);
        case 6: {
            static const char *const k[4] = {"WS BUS", "FX1", "DRY", "AUX"};
            return k[std::clamp(T.out, 0, 3)];
        }
        case 7: return T.fx ? "ON" : "OFF";
        case 8: return noteOct(60 + T.root);
        case 9: return scales()[std::clamp(T.scale, 0, kScaleCount - 1)].name;
        case 10: return (T.oct > 0 ? "+" : "") + std::to_string(T.oct);
        case 11: return T.msend ? "ON" : "OFF";
        case 12: return T.local ? "ON" : "OFF";
        case 13: {
            static const char *const k[4] = {"USB", "DIN 1", "DIN 2", "ALL"};
            return k[std::clamp(T.mport, 0, 3)];
        }
    }
    if (e >= 16 && e < 24) {                         // row 3: INSERT 1 (E1-E4), INSERT 2 (E5-E8)
        const int sl = (e - 16) / 4, p = (e - 16) % 4;
        if (!T.ins[sl] || !*insertDef(T.ins[sl]).param[p]) return "";
        return insertText(T.ins[sl], p, T.insp[sl][p]);
    }
    return "";
}

// row 3's names: "I1 RATE" ... by the insert's type, "-" where it has none
std::string Host::tsName(int e) {
    const Track &T = tracks_[tsTrack_];
    const int sl = (e - 16) / 4, p = (e - 16) % 4;
    const char *nm = T.ins[sl] ? insertDef(T.ins[sl]).param[p] : "";
    return *nm ? "I" + std::to_string(sl + 1) + " " + nm : "-";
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
    d = encTame(d);
    Track &T = tracks_[tsTrack_];
    const int s = d > 0 ? 1 : -1;
    e = tsKey(e);
    if (e < 0) return;
    switch (e) {
        case 0: T.channel = std::clamp(T.channel + s, 0, 16); break;
        case 1: T.mout = std::clamp(T.mout + s, 0, 16); break;
        case 2: T.trigger = std::clamp(T.trigger + s, 0, 2); break;
        case 3: if (T.sampler) T.sampler->setEngine(Sampler::engineStep(T.sampler->engine(), s)); break;
        case 4: T.vol = std::clamp(T.vol + d, 0, 127); break;
        case 5: T.pan = std::clamp(T.pan + d, -64, 63); break;
        case 6: T.out = std::clamp(T.out + s, 0, 3); break;
        case 7: T.fx = s > 0; break;
        case 8: T.root = std::clamp(T.root + s, -12, 12); break;   // C2 .. C4 (Peter 2026-12-23)
        case 9: T.scale = std::clamp(T.scale + s, 0, kScaleCount - 1); break;
        case 10: T.oct = std::clamp(T.oct + s, -3, 3); break;
        case 11: T.msend = s > 0; break;
        case 12: T.local = s > 0; break;
        case 13: T.mport = std::clamp(T.mport + s, 0, 3); break;
        default: {
            if (e < 16 || e >= 24) return;
            const int sl = (e - 16) / 4, p = (e - 16) % 4;
            if (!T.ins[sl] || !*insertDef(T.ins[sl]).param[p]) { pop(tsName(e), "-"); return; }
            int &v = T.insp[sl][p];
            v = std::clamp(v + d, 0, 127);
            changed();
            pop(tsName(e), tsText(e));
            return;
        }
    }
    changed();
    pop(kTs[e], tsText(e));
}

// The labels of row 1 while the settings are open.
void Host::tsLabels(const std::function<void(int, const std::string &, const std::string &)> &label) {
    for (int e = 0; e < 24; ++e) {
        const int k = e < 16 ? tsKey(e) : -1;     // row 1, row 2 (ROOT, SCALE, OCTAVE)
        if (e >= 16) label(Lcx3::kEncoderTarget + e, tsName(e), tsText(e));   // row 3: the inserts
        else label(Lcx3::kEncoderTarget + e, k >= 0 ? kTs[k] : "-", k >= 0 ? tsText(k) : "");
    }
}

// ---- track commands -------------------------------------------------------------------------

void Host::tcNext() {
    tcAsk_ = -1;
    tcPick_ = tcOpen_ ? (tcPick_ + 1) % kTcCount : 0;
    tcName_.clear();
    tcOpen_ = true;
    if (tcTo_ < 0) tcTo_ = (sel_ + 1) % kTracks;
    tcShow();
}

void Host::tcShow() {
    std::string v = "PLAY = RUN";
    if (tcPick_ == kTcCopyTo) v = "TO TRACK " + std::to_string(tcTo_ + 1) + "  PLAY";
    if (tcPick_ == kTcDeleteFile)                    // the browser's choice
        v = (pick_ >= 0 && pick_ < int(items_.size()) ? items_[size_t(pick_)].name : std::string("NOTHING")) + "  PLAY";
    if (tcNaming()) {
        if (tcName_.empty()) {                       // the instrument's name (the bank's, NEW DIR), padded to 12
            tcName_ = tcPick_ == kTcSaveBank ? (bankName_.empty() ? std::string("BANK") : bankName_)
                    : tcPick_ == kTcCreateDir ? std::string("NEW DIR")
                    : tcPick_ == kTcRenameFile ? renameDefault() : tracks_[sel_].name;
            tcName_.resize(12, ' ');
        }
        v = tcName_ + "  PLAY";
    }
    show("TRACK " + std::to_string(sel_ + 1), kTc[tcPick_], v);
    labelControls();
}

// RENAME: character k (0-11) stepped through the EPS's characters
void Host::tcChar(int k, int d) {
    static const std::string kSet = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+#./*'";
    if (tcName_.size() < 12) tcName_.resize(12, ' ');
    size_t i = kSet.find(char(std::toupper(static_cast<unsigned char>(tcName_[size_t(k)]))));
    if (i == std::string::npos) i = 0;
    const int n = int(kSet.size());
    tcName_[size_t(k)] = kSet[size_t(((int(i) + (d > 0 ? 1 : -1)) % n + n) % n)];
    tcShow();
}

void Host::tcTarget(int d) {
    tcAsk_ = -1;
    tcTo_ = std::clamp(tcTo_ + (d > 0 ? 1 : -1), 0, kTracks - 1);
    tcShow();
}

// Play: run it (with the lock held).
void Host::tcRun() {
    Track &T = tracks_[sel_];
    if (tcPick_ == kTcTwLibrary) {                   // TW LIBRARY: counted in the background, then asked
        tcOpen_ = false;
        twStart();
        return;
    }
    // DELETE TRACK, and COPY TO onto a track that holds something: asked first
    const int to0 = std::clamp(tcTo_, 0, kTracks - 1);
    std::string q;
    if (tcPick_ == kTcDeleteTrack && (T.sampler || T.plug)) q = "DELETE TRACK " + std::to_string(sel_ + 1) + "?";
    if (tcPick_ == kTcCopyTo && to0 != sel_ && T.sampler && (tracks_[to0].sampler || tracks_[to0].plug))
        q = "REPLACE TRACK " + std::to_string(to0 + 1) + "?";
    if (!q.empty() && tcAsk_ != tcPick_) {
        tcAsk_ = tcPick_;
        show("TRACK " + std::to_string(sel_ + 1), q, "PLAY = YES");
        return;
    }
    tcAsk_ = -1;
    tcOpen_ = false;
    if (tcPick_ == kTcRename) {                      // RENAME: the instrument (saved with SAVE)
        std::string n = tcName_;
        while (!n.empty() && n.back() == ' ') n.pop_back();
        tcName_.clear();
        if (!T.sampler || n.empty()) { pop("RENAME", T.plug ? "NOT FOR PLUGINS" : T.sampler ? "NO NAME" : "TRACK EMPTY"); return; }
        T.sampler->editInstrument().name = n;
        T.name = n;
        changed();
        show("TRACK " + std::to_string(sel_ + 1), "RENAMED", n);
        return;
    }
    if (tcPick_ == kTcSaveAs) {                      // SAVE AS: a new file named so
        std::string n = tcName_;
        while (!n.empty() && n.back() == ' ') n.pop_back();
        tcName_.clear();
        if (!T.sampler || n.empty()) { pop("SAVE AS", T.plug ? "NOT FOR PLUGINS" : T.sampler ? "NO NAME" : "TRACK EMPTY"); return; }
        std::string where, err;
        if (!saveInstrument(sel_, true, n, where, err)) { show("SAVE AS " + n, "FAILED", err); return; }
        show("SAVED " + T.name, where, "");
        say("saved " + T.name + " " + where);
        return;
    }
    if (tcPick_ == kTcRenameFile) {                  // RENAME FILE: the browser's choice
        std::string n = tcName_, done, err;
        while (!n.empty() && n.back() == ' ') n.pop_back();
        tcName_.clear();
        if (n.empty()) { pop("RENAME FILE", "NO NAME"); return; }
        if (!renameChosen(n, done, err)) { show("RENAME FILE", "FAILED", err); return; }
        show("RENAMED", done, "");
        say("renamed " + done);
        return;
    }
    if (tcPick_ == kTcDeleteFile) {                  // DELETE FILE: the browser's choice
        std::string what, err;
        if (!deleteChosen(what, err)) { show("DELETE " + what, "FAILED", err); return; }
        show("DELETED", what, "");
        say("deleted " + what);
        return;
    }
    if (tcPick_ == kTcSaveBank || tcPick_ == kTcCreateDir) {   // SAVE BANK / CREATE DIR: in the browser's folder
        std::string n = tcName_, done, err;
        while (!n.empty() && n.back() == ' ') n.pop_back();
        tcName_.clear();
        const bool ok = tcPick_ == kTcSaveBank ? bankSave(n, done, err) : createDir(n, done, err);
        if (!ok) { show(kTc[tcPick_], "FAILED", err); return; }
        show(tcPick_ == kTcSaveBank ? "BANK SAVED" : "DIR CREATED", done, err);
        say(std::string(tcPick_ == kTcSaveBank ? "saved bank " : "created ") + done + (err.empty() ? "" : " " + err));
        return;
    }
    if (tcPick_ == kTcDeleteTrack) {                 // DELETE: empty, settings as at the start
        trackReset(sel_);
        changed();
        show("TRACK " + std::to_string(sel_ + 1), "DELETED", "EMPTY");
        return;
    }
    int to = tcTo_;
    if (tcPick_ == kTcDuplicate) {                   // DUPLICATE: the next empty track
        to = -1;
        for (int i = 1; i < kTracks && to < 0; ++i)
            if (!tracks_[(sel_ + i) % kTracks].sampler) to = (sel_ + i) % kTracks;
        if (to < 0) { pop("DUPLICATE", "NO EMPTY TRACK"); return; }
    }
    if (to == sel_) { pop(kTc[tcPick_], "SAME TRACK"); return; }
    if (T.plug) { pop(kTc[tcPick_], "NOT FOR PLUGINS"); return; }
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
    plugDrop(to);
    D.sampler = std::move(made);
    D.name = T.name; D.file = T.file; D.index = T.index;
    D.vol = T.vol; D.pan = T.pan; std::copy(T.send, T.send + 3, D.send); D.drive = T.drive;
    std::copy(&T.ins[0], &T.ins[0] + 2, D.ins);
    std::copy(&T.insmix[0], &T.insmix[0] + 2, D.insmix);
    std::copy(&T.insp[0][0], &T.insp[0][0] + 8, &D.insp[0][0]);
    D.out = T.out; D.fx = T.fx; D.trigger = T.trigger; D.root = T.root; D.scale = T.scale; D.oct = T.oct;   // MIDI IN / OUT stay the target's
    D.msend = T.msend; D.local = T.local; D.mport = T.mport;
    changed();
    show("TRACK " + std::to_string(sel_ + 1), std::string(kTc[tcPick_]) + " DONE", "TRACK " + std::to_string(to + 1));
}

// ---- Play in EDIT -------------------------------------------------------------------------

// The pads (KEYS, the held mode button) and Play: the track's sound (LOCAL), and MIDI out (MIDI
// SEND, on its channel and port; Peter 2026-12-23)
void Host::trkNote(int k, int note, int vel) {
    Track &T = tracks_[k];
    if (T.local) {
        if (Sampler *s = T.sampler.get()) { if (vel > 0) s->noteOn(note, vel); else s->noteOff(note); }
        else if (T.plug) T.plug->midi(vel > 0 ? 0x90 : 0x80, note, vel);
    }
    midiOut(T, vel > 0 ? 0x90 : 0x80, note, vel);
}

void Host::trigger(bool down) {
    if (down) trigger(false);                        // the one before ends first
    const int k = down ? sel_ : trigTrack_;
    if (k < 0) return;
    const bool has = tracks_[k].sampler || tracks_[k].plug;
    const int mode = std::clamp(tracks_[k].trigger, 0, 2);
    if (!down) {
        if (has && trigNote_ >= 0) trkNote(k, trigNote_, 0);
        trigTrack_ = -1;
        trigNote_ = -1;
        return;
    }
    if (!has) return;
    trigTrack_ = k;
    static const int kNote[3] = {48, 60, 72};
    trigNote_ = kNote[mode];
    trkNote(k, trigNote_, 100);
}

}  // namespace eps
