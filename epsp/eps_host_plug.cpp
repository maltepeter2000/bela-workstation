// eps_host_plug — plugin tracks (9-16) in the native EPSP: juno, tx81z or poly800 instead of an
// EPS instrument (eps_plugin.h, the Pd externals through eps_pdshim), as epsp.i~ makes them in
// the Pd version.
//
//   Browser   PLUGINS/ at the top of the library: the plugins, in each its presets (juno its
//             names, tx81z A01-D32 and I01-I32, poly800 PROG 11-88). A preset loads into the
//             selected track (9-16 only), the plugin made when it is not there yet.
//   Audio     the plugin's stereo out onto one chip pair of the track: WS BUS / DRY to DRY, FX1
//             to FX1, AUX to AUX (effect off: AUX); then volume, pan, OVERDRIVE and the sends
//             as an EPS track.
//   MIDI      the track's channel goes to the plugin (juno / tx81z the bytes, poly800 notes).
//   EDIT      pads 1.. the plugin's rows (epsp_plugins.h, as the controller layer); a pad shows
//             its row on encoder row 1 and the next two on rows 2 and 3, and the display its 8
//             parameters as a picture (the preview, every plugin: Peter 2026-12-22); an encoder turns
//             `n <name> <0-127>`, its value as the plugin reports it.
//   Session   plugin <k> <name> <preset> and pset <k> <name> <value> (the parameters turned).
//
// The TX81Z ROM (tx81z-v1.6.bin) and tx81z.nvram: the user's files, in <library>/PLUGINS or the
// library itself, never part of the program.
#include "eps_host.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

namespace eps {

namespace {
std::string upperOf(std::string s) {
    if (s == "lofichords") return "LOFI CHORDS";    // the plugin's name as its ESP program has it
    for (char &c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
bool dirExists(const std::string &p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
}  // namespace

std::string Host::plugDir() const {
    const std::string d = cfg_.library + "/PLUGINS";
    return dirExists(d) ? d : cfg_.library;
}

// (lock held) the plugin goes to the trash, freed outside the lock
void Host::plugDrop(int k) {
    Track &T = tracks_[k];
    if (!T.plug) return;
    plugTrash_.push_back(std::move(T.plug));
    T.pidx = -1;
    T.prkind = -1;
    T.prow = 0;
    T.pset.clear();
    T.name.clear();
}

bool Host::setPlugin(int k, const std::string &name, std::string &err) {
    if (k < kPlugFirst || k >= kTracks) { err = "TRACKS 9-16 ONLY"; return false; }
    std::lock_guard<std::mutex> g(mu_);
    Track &T = tracks_[k];
    if (T.plug && T.plug->name() == name) return true;
    if (name.empty()) { plugDrop(k); changed(); return true; }
    // made with the lock held: the externals share the shim's tables with what the audio
    // thread runs (a plugin's first block may also be due); a load is allowed one quiet block
    std::unique_ptr<Plugin> p = Plugin::make(name, plugDir(), cfg_.sampleRate, err);
    if (!p) return false;
    if (T.sampler) trash_.push_back(std::move(T.sampler));
    plugDrop(k);
    T.file.clear();
    T.index = 0;
    T.plug = std::move(p);
    T.name = upperOf(name);
    if (k == sel_) { plugSurface(); showMenu(); }
    changed();
    return true;
}

// RANDOM/<kind>: a new patch by chance (the seed kept: the session gets the same one back)
bool Host::plugRandom(int k, int kind, unsigned seed, std::string &err) {
    if (k < kPlugFirst || k >= kTracks) { err = "TRACKS 9-16 ONLY"; return false; }
    std::lock_guard<std::mutex> g(mu_);
    Track &T = tracks_[k];
    if (!T.plug) { err = "no plugin"; return false; }
    T.plug->nowMs = nowMs_;
    T.plug->random(kind, seed);
    T.pidx = -1;
    T.prkind = kind;
    T.prseed = seed;
    T.pset.clear();
    T.name = T.plug->shown;
    if (k == sel_) showMenu();
    changed();
    return true;
}

bool Host::plugPreset(int k, int i, std::string &err) {
    if (k < kPlugFirst || k >= kTracks) { err = "TRACKS 9-16 ONLY"; return false; }
    std::lock_guard<std::mutex> g(mu_);
    Track &T = tracks_[k];
    if (!T.plug) { err = "no plugin"; return false; }
    T.plug->nowMs = nowMs_;
    if (T.plug->name() == "poly800" && i >= 100 && i < 164) {   // a place of the user bank
        p8UserLoad();
        const std::string &l = p8User_[size_t(i - 100)];
        if (l.empty()) { err = "USER PLACE EMPTY"; return false; }
        T.plug->message("dump " + l);
        T.plug->shown = p8Name(i - 100);
    } else T.plug->preset(i);
    T.pidx = i;
    T.prkind = -1;
    T.pset.clear();
    if (!T.plug->shown.empty()) T.name = T.plug->shown;
    if (k == sel_) showMenu();
    changed();
    return true;
}

// the surface's state for the selected track (lock held)
void Host::plugSurface() {
    const Track &T = tracks_[sel_];
    const PlugDef *d = fxSel_ < 0 && T.plug ? T.plug->def() : nullptr;
    lcx_.plugRows = d ? d->rows : 0;
    if (!d) return;
    lcx_.plugRow = std::clamp(T.prow, 0, d->rows - 1);
    for (int i = 0; i < 16; ++i) lcx_.plugColour[i] = i < d->rows ? d->colour[i] : 0;
    for (int r = 0; r < 3; ++r)
        for (int e = 0; e < 8; ++e) {
            const int row = lcx_.plugRow + r;
            lcx_.plugCell[r * 8 + e] = row < d->rows && *d->row[row].names[e];
        }
}

void Host::plugShow() {
    const Track &T = tracks_[sel_];
    const PlugDef *d = T.plug->def();
    const std::string title = d && T.prow < d->rows ? d->row[T.prow].title : "";
    show("T" + std::to_string(sel_ + 1) + " " + upperOf(T.plug->name()), title, T.name);
    labelControls();
}

void Host::plugLabels(const std::function<void(int, const std::string &, const std::string &)> &label) {
    const Track &T = tracks_[sel_];
    const PlugDef *d = T.plug->def();
    for (int r = 0; r < 3; ++r)
        for (int e = 0; e < 8; ++e) {
            const int row = T.prow + r;
            const char *nm = d && row < d->rows ? d->row[row].names[e] : "";
            const int t = Lcx3::kEncoderTarget + r * 8 + e;
            if (!*nm) { label(t, "-", ""); continue; }
            auto it = T.plug->ptext.find(nm);
            auto iv = T.plug->pval.find(nm);
            label(t, d->row[row].labels[e], it != T.plug->ptext.end() && !it->second.empty() ? it->second
                                  : iv != T.plug->pval.end() ? std::to_string(iv->second) : "");
        }
}

void Host::plugRowSel(int i) {
    Track &T = tracks_[sel_];
    if (!T.plug || !T.plug->def()) return;
    T.prow = std::clamp(i, 0, T.plug->def()->rows - 1);
    T.plug->askAll();
    T.plug->poll();
    plugSurface();
    plugShow();
    // the preview: the row's 8 parameters on the display
    const PlugDef *d = T.plug->def();
    for (int e = 0; e < 8; ++e) gfxNames_[e] = d->row[T.prow].labels[e];
    gfxKind_ = 7;
    gfxTitle_ = upperOf(T.plug->name()) + " " + d->row[T.prow].title;
    if (gfxTitle_.size() > 21) gfxTitle_.resize(21);
    gfxPending_ = true;
    gfxSentMs_ = 0;                                  // at once
}

void Host::plugTurn(int row, int enc, int d) {
    Track &T = tracks_[sel_];
    const PlugDef *df = T.plug ? T.plug->def() : nullptr;
    if (!df || T.prow + row >= df->rows) return;
    const char *nm = df->row[T.prow + row].names[enc];
    if (!*nm) return;
    auto it = T.plug->pval.find(nm);
    const int was = it != T.plug->pval.end() ? it->second : 64;
    const int a = std::abs(d), by = a <= 2 ? 1 : a <= 5 ? 2 : 3;   // as tame() in eps_host_lcx
    const int v = std::clamp(was + (d > 0 ? by : -by), 0, 127);
    T.plug->nowMs = nowMs_;
    if (gfxTurnMs_ < 0 && (df->row[T.prow + row].pics >> enc & 1)) gfxTurnMs_ = nowMs_;
    plugTurned_ = T.plug->name() + ":" + nm;         // (a picture after it: a picture control)
    plugTurnedT_ = ctlTarget_;
    plugTurnedMs_ = nowMs_;
    const auto t0 = std::chrono::steady_clock::now();
    T.plug->param(nm, v);
    T.plug->poll();
    {
        static int n = 0;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms > 1.0 && n++ < 20) { std::printf("epsp: %s %s took %.1f ms (lock held)\n", T.plug->name().c_str(), nm, ms); std::fflush(stdout); }
    }
    T.pset[nm] = v;
    changed();
    auto tx = T.plug->ptext.find(nm);
    pop(df->row[T.prow + row].labels[enc], tx != T.plug->ptext.end() && !tx->second.empty() ? tx->second : std::to_string(v));
}

// every tick: the plugins' clocks and what they report (names, values)
void Host::plugTick(double nowMs) {
    bool any = false;
    for (int k = kPlugFirst; k < kTracks; ++k) any = any || tracks_[k].plug;
    any = any || preview_.plug;
    if (any) {
        std::lock_guard<std::mutex> g(mu_);
        const auto held = std::chrono::steady_clock::now();
        struct Report {                              // how long the lock is held here (log: over 1 ms)
            std::chrono::steady_clock::time_point t;
            ~Report() {
                static int n = 0;
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
                if (ms > 1.0 && n++ < 20) { std::printf("epsp: plugins held the lock %.1f ms\n", ms); std::fflush(stdout); }
            }
        } report{held};
        PdObject::tick(nowMs);
        if (preview_.plug) { preview_.plug->nowMs = nowMs; preview_.plug->poll(); preview_.plug->picNew = false; }
        for (int k = kPlugFirst; k < kTracks; ++k) {
            Track &T = tracks_[k];
            if (!T.plug) continue;
            T.plug->nowMs = nowMs;
            T.plug->poll();
            if (T.plug->picNew) {                   // its own picture (envelope ...) on the display
                T.plug->picNew = false;
                if (gfxTurnMs_ >= 0 && nowMs - gfxTurnMs_ > 150.0) {
                    std::printf("epsp: %.1f s: %s drew its picture %.0f ms after the turn\n", nowMs / 1000.0,
                                T.plug->name().c_str(), nowMs - gfxTurnMs_);
                    std::fflush(stdout);
                }
                if (k == sel_ && lcx_.mode == Lcx3::Edit && !lcx_.cmdOpen && fxSel_ < 0) {
                    // a control not known to draw (PLUG_PICTURES) drew: quiet from now on, its
                    // own text display would lie over the picture (Peter 2026-12-23, tx81z)
                    if (plugTurnedT_ >= 0 && plugTurnedT_ < 64 && nowMs - plugTurnedMs_ < 1000.0 && !ctlPic_[plugTurnedT_]) {
                        plugPicSeen_.insert(plugTurned_);
                        ctlPic_[plugTurnedT_] = true;
                        send(Lcx3::layout(plugTurnedT_, Lcx3::kControlQuiet));
                    }
                    std::memcpy(gfxPlugPic_, T.plug->pic, sizeof gfxPlugPic_);
                    gfxKind_ = 8;
                    gfxPending_ = true;
                }
            }
            if (!T.plug->shown.empty() && T.plug->shown != T.name) {
                T.name = T.plug->shown;
                if (k == sel_ && lcx_.mode == Lcx3::Edit && !lcx_.cmdOpen) plugShow();
            }
        }
    }
    std::vector<std::unique_ptr<Plugin>> trash;
    trash.swap(plugTrash_);                          // freed here, outside the lock
}

// The browser inside PLUGINS: the plugins (folders), in one its presets ('Q', index = preset)
void Host::plugBrowse(std::vector<Item> &out) const {
    const std::string root = plugRoot();
    if (dir_ == root) {
        for (const std::string &n : Plugin::names()) out.push_back({upperOf(n) + "/", root + "/" + n, 'D', -1});
        return;
    }
    std::string p = dir_.substr(root.size() + 1);
    const size_t sl = p.find('/');
    if (sl != std::string::npos) {                   // <plugin>/RANDOM: the kinds ('R', index = kind)
        const std::string nm = p.substr(0, sl);
        if (nm == "poly800" && p.substr(sl + 1) == "USER") { p8Browse(out, true); return; }   // its user bank
        const auto &kinds = Plugin::randomKinds(nm);
        for (size_t i = 0; i < kinds.size(); ++i) out.push_back({kinds[i], nm, 'R', int(i)});
        return;
    }
    out.push_back({"RANDOM/", dir_ + "/RANDOM", 'D', -1});   // first: a patch by chance
    if (p == "poly800") p8Browse(out, false);        // USER/, the tape (eps_host_p8tape.cpp)
    const std::vector<std::string> ps = Plugin::presetList(p);
    for (size_t i = 0; i < ps.size(); ++i) out.push_back({ps[i], p, 'Q', int(i)});
}

}  // namespace eps
