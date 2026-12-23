// eps_host_preview — hearing before loading, and KEYS (Peter 2026-12-23):
//
//   HOLD + PADS (Peter 2026-12-23): the button of the mode one is in held (DAW MIXER in TRACK,
//          DAW CONTROL in EDIT), the 16 pads play notes from C3 (Page up/down the octave).
//          TRACK: what the browser has chosen is heard without loading it into the track (an
//          instrument in an image or an EFE, a plugin preset, a RANDOM kind: a new patch each
//          hold); it goes into a preview slot of its own (kept: the same one again is at once)
//          and sounds through the selected track's mixer settings. Nothing to preview chosen (a
//          folder ...): the track itself. EDIT: the track. Letting go ends every note.
//   KEYS   (EDIT, pad 16): pads 1-15 the chromatic scale on the selected track (C3 on pad 1;
//          Page up/down the octave), velocity 100.
#include "eps_host.h"

#include <algorithm>

#include "eps_scales.h"

namespace eps {

// Held: the slot gets the browser's choice (no sound yet); usePreview_ says whether the pads play it.
void Host::previewPrepare() {
    usePreview_ = false;
    if (lcx_.mode != Lcx3::Track || pick_ < 0 || pick_ >= int(items_.size())) return;
    const Item it = items_[size_t(pick_)];
    std::string err;
    const std::string key = std::string(1, it.kind) + it.path + "#" + std::to_string(it.index);
    if (!(it.kind == 'I' || it.kind == 'F' || it.kind == 'Q' || it.kind == 'R')) return;   // (a folder ...: the track)
    if (key != previewKey_ || it.kind == 'R') {      // (a RANDOM kind: a new patch each time)
        if (it.kind == 'I' || it.kind == 'F') {      // an instrument: its own sampler
            Disk d;
            if (!d.open(it.path, err)) { say(err); return; }
            const auto l = d.instruments();
            const int idx = it.kind == 'I' ? it.index : 0;
            if (idx < 0 || idx >= int(l.size())) return;
            Instrument inst;
            if (!d.loadInstrument(*l[size_t(idx)], inst, err)) { say(err); return; }
            Sampler::Settings set;
            set.sampleRate = cfg_.sampleRate;
            set.maxVoices = 20;
            std::unique_ptr<Sampler> s(new Sampler(set));
            if (!s->load(inst, err)) { say(err); return; }
            if (d.format() == ImageFormat::Mirage) s->setEngine(Sampler::kEngineMirage);
            std::lock_guard<std::mutex> g(mu_);
            if (preview_.sampler) trash_.push_back(std::move(preview_.sampler));
            if (preview_.plug) plugTrash_.push_back(std::move(preview_.plug));
            preview_.sampler = std::move(s);
            preview_.name = inst.name;
        } else {                                     // a plugin: its preset / a random patch
            const std::string root = plugRoot() + "/";
            std::string nm = it.kind == 'R' ? it.path : dir_.substr(std::min(dir_.size(), root.size()));
            nm = nm.substr(0, nm.find('/'));
            std::lock_guard<std::mutex> g(mu_);
            if (!preview_.plug || preview_.plug->name() != nm) {
                std::unique_ptr<Plugin> p = Plugin::make(nm, plugDir(), cfg_.sampleRate, err);
                if (!p) { say(err); return; }
                if (preview_.sampler) trash_.push_back(std::move(preview_.sampler));
                if (preview_.plug) plugTrash_.push_back(std::move(preview_.plug));
                preview_.plug = std::move(p);
            }
            preview_.plug->nowMs = nowMs_;
            if (it.kind == 'R') preview_.plug->random(it.index, unsigned(nowMs_ * 7.0) * 2654435761u + 17u);
            else preview_.plug->preset(it.index);
            preview_.name = preview_.plug->shown;
        }
        previewKey_ = key;
    }
    std::lock_guard<std::mutex> g(mu_);
    const Track &T = tracks_[sel_];                  // through the selected track's mixer
    preview_.vol = T.vol; preview_.pan = T.pan; preview_.out = T.out; preview_.fx = T.fx;
    std::copy(T.send, T.send + 3, preview_.send);
    preview_.drive = T.drive;
    std::copy(&T.ins[0], &T.ins[0] + 2, preview_.ins);
    std::copy(&T.insmix[0], &T.insmix[0] + 2, preview_.insmix);
    std::copy(&T.insp[0][0], &T.insp[0][0] + 8, &preview_.insp[0][0]);
    usePreview_ = true;
    show("PREVIEW", preview_.name.empty() ? it.name : preview_.name, "PADS = NOTES");
}

// pad i: its note in the selected track's scale (from ROOT, C2-C4, and the keys' octave)
int Host::padNoteOf(int pad) const {
    const Track &T = tracks_[sel_];
    return scaleNote(T.scale, T.root, lcx_.keysOct, pad);
}

void Host::keysColours() {
    unsigned rootM = 0, blackM = 0;
    static const bool kBlack[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
    for (int i = 0; i < 16; ++i) {
        const int n = padNoteOf(i);
        if (((n - tracks_[sel_].root) % 12 + 12) % 12 == 0) rootM |= 1u << i;
        if (kBlack[n % 12]) blackM |= 1u << i;
    }
    lcx_.keysRoot = rootM;
    lcx_.keysBlack = blackM;
}

// (lock held) a pad's note while the mode's button is held
void Host::holdNote(int pad, bool on) {
    if (pad < 0 || pad > 15) return;
    if (on) padNote_[pad] = padNoteOf(pad);
    const int note = padNote_[pad];
    if (usePreview_) {
        if (Sampler *s = preview_.sampler.get()) { if (on) s->noteOn(note, 100); else s->noteOff(note); }
        else if (preview_.plug) preview_.plug->midi(on ? 0x90 : 0x80, note, on ? 100 : 0);
    } else trkNote(sel_, note, on ? 100 : 0);
}

// (lock held) KEYS: pad i on the selected track
void Host::keysNote(int pad, bool on) {
    if (pad < 0 || pad > 15) return;
    if (on) padNote_[pad] = padNoteOf(pad);
    trkNote(sel_, padNote_[pad], on ? 100 : 0);
}

// (lock held) the button let go: every note it played off
void Host::holdEnd() {
    if (Sampler *s = preview_.sampler.get()) s->allNotesOff();
    if (preview_.plug) for (int n = 0; n < 128; ++n) preview_.plug->midi(0x80, n, 0);
    if (!usePreview_) {
        if (Sampler *s = tracks_[sel_].sampler.get()) s->allNotesOff();
        else if (tracks_[sel_].plug) for (int n = 0; n < 128; ++n) tracks_[sel_].plug->midi(0x80, n, 0);
    }
    usePreview_ = false;
}

}  // namespace eps
