// eps_host — the EPS Performance System (EPSP) without Pd: 16 tracks of EPS instruments, the
// library browser, the mixer, the EPS effect, the keyboard's MIDI and the Launch Control XL 3
// surface (eps_lcxl3, menus eps_lcxl3_pages.h). The native programs (Bela Gem, Mac) run it;
// later eps~ becomes a thin Pd shell over it.
//
// Threads: render() runs on the audio thread; everything else on one control thread (MIDI,
// surface, loading). A mutex guards what both touch; heavy work (parsing a file, building a
// sampler) is done outside it, only the swap happens under it. render() only tries the lock:
// held, its block stays silent (missed()), it never waits.
//
// Library: a folder of EPS files (EFE, EDE, EDA, GKH, IMG); a file with several instruments
// opens like a folder. The ROM and OS (for the effects) are the user's files and never part
// of the program.
#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <string>
#include <vector>

#include "eps_edit.h"
#include "eps_envtpl.h"
#include "eps_fxrun.h"
#include "eps_lcxl3.h"
#include "eps_fxcat.h"
#include "eps_insert.h"
#include "eps_loader.h"
#include "eps_nfx.h"
#include "eps_plugin.h"
#include "eps_sampler.h"
#include "eps_wave.h"
#include "es5510_compile.h"

struct p8tape_dec;   // (poly800mk3/pd/p8tape.h: the tape read from the input)

namespace eps {

// The encoders' speed (Peter 2026-12-22 / 23): the device sends a bigger delta the faster it
// turns; one detent is one step, fast two, very fast three (parameters, commands, settings).
inline int encTame(int d) {
    const int a = d < 0 ? -d : d;
    const int n = a <= 2 ? 1 : a <= 5 ? 2 : 3;
    return d > 0 ? n : d < 0 ? -n : 0;
}

struct Bank;                                 // eps_bank.h

// the extension file (.epsx) of an instrument inside an image (eps_host_session.cpp)
std::string imgExtPath(const std::string &img, const std::string &entry);
// an effect block's name (bytes $3C-$47), "" none (eps_host_fx.cpp)
std::string blockName(const std::vector<uint8_t> &b);

struct HostConfig {
    float sampleRate = 44100.f;
    int maxBlock = 1024;
    std::string library;          // the library folder (browser root)
    std::string rom, os;          // EPS-16 PLUS ROM and OS files (effects), optional
    std::string session;          // the session file (written by itself, read by loadSession)
    bool fxThread = true;         // the effect on its own core (one block later)
    bool fxWait = false;          // render waits for it (offline runs: no block dropped)
    bool compileEffects = true;   // the effect's ESP program as native code (<library>/esp-cache)
    bool pictureAck = false;      // the next display picture only after the LCXL3 took the last (lcxAck)
};

// A folder inside an image as the browser names it: <image>/#03/#07 (img: the image, sub "03 07",
// "" its root); false: not inside an image (img = dir). imgFolderName: that folder's name.
bool imgSplit(const std::string &dir, std::string &img, std::string &sub);
std::string imgFolderName(const Disk &d, const std::string &sub);

class Host {
public:
    static constexpr int kTracks = 16;
    enum Out { kOutWs = 0, kOutFx1 = 1, kOutDry = 2, kOutAux = 3 };

    struct Track {
        std::unique_ptr<Sampler> sampler;   // nullptr: empty
        std::string name, file;             // the instrument, the file it came from
        int index = 0;                      // which instrument of the file
        int channel = 0;                    // MIDI IN 1-16, 0: plays when selected
        int vol = 127, pan = 0;             // 0..127, -64..63
        int root = 0, scale = 0;            // the pads' notes (eps_scales.h): ROOT -12..12 around C3 (C2-C4), SCALE
        int oct = 0;                        // ... OCTAVE -3..3 (Page in KEYS / held mode button too)
        std::string bdir, bpick;            // where the browser was on this track: folder, item (Peter
                                            // 2026-12-23: back there when the track is selected again)
        int send[3] = {0, 0, 0};            // 1 / 2: the effect tracks FX 1 / 2, 3: bus 1 of the EPS effect
        int out = kOutWs;
        bool fx = true;                     // off: past the effect (AUX)
        int mout = 0;                       // MIDI OUT channel of its notes, 0 off
        bool msend = true;                  // MIDI SEND: anything out at all (with a channel); also the
                                            // pads (KEYS, held mode button) and Play (Peter 2026-12-23)
        bool local = true;                  // LOCAL: the pads and Play sound the track itself (off: only
                                            // out, an echo from the sequencer plays it once)
        int mport = 0;                      // MIDI PORT: 0 USB, 1 DIN 1, 2 DIN 2, 3 ALL
        int trigger = 1;                    // what Play sounds in EDIT: 0 C2, 1 C3, 2 C4, 3 ARP, 4 CHORD
        int drive = 0;                      // OVERDRIVE 0..127 (0 off): the LXR-02 channel distortion
        int ins[2] = {0, 0};                // INSERT 1 / 2: the type (eps_insert.h), 0 off
        int insp[2][4] = {};                // ... its four parameters 0..127
        int insmix[2] = {127, 127};         // ... its share (MIX, Shift + the INSERT encoder)
        // tracks 9-16: a plugin instead of an EPS instrument (eps_host_plug.cpp)
        std::unique_ptr<Plugin> plug;       // nullptr: none
        int pidx = -1;                      // its preset chosen in the browser, -1 none
        int prkind = -1;                    // a random patch instead (RANDOM/): its kind, -1 none
        unsigned prseed = 0;                // ... and its seed (the same patch again)
        int prow = 0;                       // EDIT: the first of the three rows shown (kPlugDefs)
        std::map<std::string, int> pset;    // the parameters turned since (kept in the session)
        // unsaved edits survive switching off (eps_host_session.cpp): a work copy of the
        // instrument as it plays, beside the session; the file it came from stays its file
        uint64_t cleanHash = 0;             // the instrument as loaded / saved (0: not known)
        uint64_t workHash = 0;              // as the work copy holds it
        std::string work;                   // the work copy, "" none
        const Sampler *seen = nullptr;      // the sampler last looked at
        bool check = false;                 // edited since: compare again
    };
    static constexpr int kPlugFirst = 8;    // tracks 9-16 can hold a plugin

    // an effect file (EFE type 24) of the library, or one inside an image (entry: its index
    // among the image's files, -1 for an EFE); cat: its category (eps_fxcat.h)
    struct FxFile { std::string name, path; int entry = -1; int cat = 5; };

    explicit Host(const HostConfig &c);
    ~Host();

    // ---- control thread ----
    // An instrument from a file into a track: index = which instrument of the file (0 first).
    bool load(int track, const std::string &path, int index, std::string &err);
    void select(int track);
    int selected() const { return sel_; }
    const Track &track(int k) const { return tracks_[size_t(k)]; }
    Editor &editor() { return editor_; }
    Instrument *editInstrument();           // the selected track's, nullptr if empty

    // The keyboard (Launchkey, Cirklon ...): note, CC 1 / 64, bend, by channel.
    void midi(int status, int d1, int d2);
    // The Launch Control XL 3 (its DAW port); nowMs: a steady clock in ms.
    // the LCXL3 answered a picture (F0 00 20 29 02 15 09 ... F7): the next may go
    void lcxAck() { gfxAcked_.store(true); }
    void lcxIn(int status, int d1, int d2, double nowMs);
    void lcxStart();
    // Regularly (every few ms): the surface's timers, the effect's real-time routine.
    void tick(double nowMs);

    // Out: MIDI for the LCXL3, MIDI out of the tracks, messages (errors, what loaded).
    std::function<void(const std::vector<uint8_t> &)> toSurface;
    std::function<void(const std::vector<uint8_t> &)> toMidiOut;
    // MIDI out to a port: 0 USB, 1 DIN 1, 2 DIN 2, 3 all (the track's MIDI PORT); when set, used
    // instead of toMidiOut (epsp.conf: out usb|din1|din2 <port>)
    std::function<void(int port, const std::vector<uint8_t> &)> toMidiPort;
    std::function<void(const std::string &)> log;

    // The browser of the selected track: the folder shown and the item chosen in it.
    struct Item { std::string name, path; char kind; int index; };   // kind 'D' folder, 'F' file of
                                                                      // several, 'I' instrument, 'U' up
    const std::vector<Item> &items() const { return items_; }
    int itemPick() const { return pick_; }
    void browseStep(int d);
    void browseOpen();
    void browseUp();

    // The effect: the selected track's instrument effect (FX = INST).
    bool fxSystem() const { return fx_.m.hasSystem(); }
    const FxMachine &fx() const { return fx_.m; }

    // A plugin (juno, tx81z, poly800; "" none) into track 9-16, and its preset i.
    bool setPlugin(int track, const std::string &name, std::string &err);
    bool plugRandom(int track, int kind, unsigned seed, std::string &err);
    bool plugPreset(int track, int i, std::string &err);
    const Plugin *plugin(int track) const { return tracks_[size_t(track)].plug.get(); }

    // ---- audio thread ----
    // inL / inR: the audio inputs (SAMPLE), may be null
    void render(float *left, float *right, int n, const float *inL = nullptr, const float *inR = nullptr);
    long missed() const { return missed_; }   // blocks left silent (lock held by the control thread)
    long fxOverruns() const { return fxw_ ? fxw_->overruns : 0; }   // effect blocks not done in time

    // What the display shows (tests): the stationary title, name, value and the overlay.
    std::string shownTitle, shownName, shownValue, popName, popValue;

private:
    HostConfig cfg_;
    std::mutex mu_;
    Track tracks_[kTracks];
    int sel_ = 0;
    long missed_ = 0;
    // the inserts' engines, one per stereo pair (the track's four buses), made by tick() when a
    // type is chosen (never in the audio thread); idle: samples without signal, past 2 s it rests
    std::unique_ptr<InsertFx> insFx_[kTracks + 1][2][4];
    int insIdle_[kTracks + 1][2][4] = {};
    void insEnsure();
    void insSet(Track &T, int slot, int type);  // a type with its preset
    float driveK_[kTracks + 1] = {};         // (+ the preview slot)             // the audio thread's smoothed distortion shape per track
    std::atomic<int> audioCpu_{-1};      // the core render() runs on (the control thread keeps off it)
    int controlAvoids_ = -1;
    Editor editor_;
    FxRunner fx_;
    std::vector<uint8_t> fxLoaded_;         // the block in the ESP now
    double fxTickMs_ = 0;
    std::vector<float> ch_[8], tc_[8], tmp_[6], wet_[2], s3_[2];
    std::string dir_;                       // browser: the folder (or file) shown
    std::vector<Item> items_;
    int pick_ = 0;
    bool browseSaid_ = false;               // browseOpen showed something itself
    void browseKeep();                      // (lock held) the browser's place into the selected track
    bool browseBack();                      // ... and back from it (false: it has none, or it is gone)
    double browseMs_ = -1e9;   // last browse step (steady clock, ms): after a pause the folder is read again
    bool autoLoop_ = true;                  // AUTO-LOOP FINDING when loop points move

    // surface
    Lcx3 lcx_;
    std::vector<Lcx3::Bytes> leds_;
    bool popShown_ = false;              // the overlay has its arrangement and name
    int ctlTarget_ = -1;                 // the control that moved (its display target), -1 none
    std::string ctlName_[64];            // the name each control's own display has
    bool ctlPic_[64] = {};               // a control with a picture: no display of its own (the picture shows it)
    bool ctlPicture(int target) const;
    void labelControls();
    // command pages (eps_host_cmd.cpp)
    std::string cmdMenu_;
    int cmdPick_ = 0;
    WaveArgs wargs_;
    std::unique_ptr<Sampler> cmdOld_;    // after a command: the instrument before (OLD / NEW)
    bool cmdShowingOld_ = false;
    int cmdSel_[2] = {0, 1};             // layer and WS before the command
    // a command that asks first ("DELETE WS 2?  PLAY = YES"): which one waits for the second Play
    int cmdAsk_ = -1;
    std::string cmdAskMenu_;
    std::string cmdQuestion();           // the question of the chosen command, "" none (lock held)
    std::vector<std::unique_ptr<Sampler>> trash_;   // freed in tick, outside the lock
    const void *cmdDef() const;
    std::string cmdArgText(int k);
    std::string cmdArgName(int k);
    void cmdArgStep(int k, int d);
    void cmdShow();
    void cmdLabels(const std::function<void(int, const std::string &, const std::string &)> &label);
    void cmd(const std::vector<std::string> &w);
    void cmdRun();
    void cmdEnd(bool keep);
    static std::string up20(const std::string &s);
    void cmdSpecial(int id, const char *name);
    // pitch tables (PITCH commands)
    struct PtArgs {
        int key = 60, lo = 60, hi = 72, steps = 12, interval = 0, root = 60, file = 0;
        std::vector<int> deg;                // MAKE SCALE: the interval (list index) of each degree
        int degPick = 0;                     // the degree shown on E3 (0 = degree 1)
    } pt_;
    std::vector<std::pair<std::string, std::string>> ptFiles_;   // SCALES/*.scl: name, path
    PitchTable ptPrev_[8];
    int ptPrevLayer_ = 0;
    bool ptPrevSet_ = false;
    int snapWhich_ = 2;                      // SNAP TO ZERO: 0 start 1 end 2 both
    bool ptKeyNew_ = false;                  // a key played on the PITCH page: show it
    static std::string ptNoteName(int n);
    PitchTable *ptTable(bool make = false);
    void ptBackup();
    void ptDegrees();                    // MAKE SCALE: the degrees (just 12 at first)
    void ptTouched();
    void ptScanFiles();
    void ptRun(int id, const char *name);
    // TRACK MODE: settings (Shift + pad) and track commands (Shift + Record), eps_host_track.cpp
    int tsTrack_ = -1;                       // the track whose settings are open, -1 none
    bool tcOpen_ = false;
    int tcPick_ = 0, tcTo_ = -1;
  public:
    enum TrackCmd { kTcCopyTo, kTcDuplicate, kTcDeleteTrack, kTcRename, kTcSaveAs, kTcDeleteFile, kTcRenameFile,
                    kTcSaveBank, kTcCreateDir, kTcTwLibrary, kTcCount };
  private:
    // a name being entered (RENAME, SAVE AS, RENAME FILE, SAVE BANK, CREATE DIR)
    bool tcNaming() const {
        return tcPick_ == kTcRename || tcPick_ == kTcSaveAs || tcPick_ == kTcRenameFile || tcPick_ == kTcSaveBank ||
               tcPick_ == kTcCreateDir;
    }
    std::string renameDefault() const;          // RENAME FILE: the chosen item's name
    bool renameChosen(const std::string &name, std::string &done, std::string &err);
    std::string tsText(int e);
    std::string tsName(int e);
    bool cellLive(const LcxCell &c);
    bool fxParamStep(int i, int d, std::string &name);
    // poly800's user bank and the tape (eps_host_p8tape.cpp)
    mutable std::vector<std::string> p8User_;   // 64 preset lines "poly800 ...", "" empty
    mutable std::vector<std::string> p8Names_;  // ... their names ("" none)
    mutable bool p8UserRead_ = false;
    std::unique_ptr<Plugin> p8Conv_;            // a poly800 of its own: memory <-> presets
    std::shared_ptr<::p8tape_dec> p8Dec_;      // listening at the input (shared: deleted where known)
    std::atomic<bool> p8Listen_{false}, p8Got_{false};
    long p8Bytes_ = -1;
    int p8StoreAt_ = -1;
    std::string p8Dir() const;
    void p8UserLoad() const;
    bool p8UserSave();
    std::string p8Name(int i) const;
    void p8Browse(std::vector<Item> &out, bool user) const;
    Plugin *p8Conv(std::string &err);
    bool p8ToUser(const unsigned char *ram, std::string &err);
    bool p8WriteTape(std::string &name, std::string &err);
    void p8Open(const Item &it);
    void p8Feed(const float *inL, const float *inR, int n);
    void p8Tick();
    void p8Store();
    // AUTO SAMPLE (eps_host_auto.cpp): a plugin track or an external instrument sampled key by key
    struct AutoS {
        int src = 9, lo = 36, hi = 84, count = 5, vel = 1, hold = 20, rel = 10, root = 0;   // root 0 CENTER, 1 BOTTOM
        int ch = 1, in = 2, loop = 1, size = 20;   // EXT: MIDI channel, input (0 IN 1, 1 IN 2, 2 IN 1+2); MB / 10
        int phase = 0;                          // a run: 0 idle, 1 key down, 2 the tail
        bool ext = false, on = false;           // on: render writes cur (both under the lock)
        int track = -1, dest = -1, take = 0, rateIndex = 0;
        double untilMs = 0;
        size_t holdN = 0, capN = 0, len = 0;
        std::vector<int> notes, velo, layer;
        std::vector<std::pair<int, int>> ranges;
        std::vector<std::vector<float>> bufs;
        std::vector<float> cur;
        std::string name;
    } as_;
    std::vector<int> asNotes() const;
    std::string asNeed() const;
    void asNote(int note, int vel);
    void asStart();
    void asTake();
    void asCapture(const float *a, const float *b, int n);
    void asCancel();
    void asTick(double nowMs);
    void asFinish();
    // the transwave library (eps_host_twlib.cpp, Peter 2026-12-23): TW LIBRARY (track command 9)
    // writes every transwave layer of the library as its own EFE into <library>/TRANSWAVES/;
    // LOAD LAYER (LAYER commands) takes one of them into the track's instrument
    struct TwLib;
    std::shared_ptr<TwLib> tw_;                 // the scan / write in the background
    std::vector<std::pair<std::string, std::string>> twFiles_;   // LOAD LAYER: name, path
    int twFilePick_ = 0, twMode_ = 0;           // ... the file, ADD / REPLACE
    void twStart();                             // Play on TW LIBRARY: count first
    void twWrite();                             // YES: write them
    void twTick(double nowMs);
    void twScanFiles();
    // (without the lock) layer 1 of a library file into base: appended (at < 0) or in place
    bool twLoadLayer(const std::string &path, Instrument &base, int at, int &selLayer, int &selWs, std::string &err);
    // plugin controls that drew a picture though PLUG_PICTURES does not list them ("juno:attack")
    std::set<std::string> plugPicSeen_;
    std::string plugTurned_;                    // the plugin control turned last, its encoder, when
    int plugTurnedT_ = -1;
    double plugTurnedMs_ = -1e9;
    // the effects page (eps_host_efx.cpp; Lcx3::efx)
    void efxShow();
    void efxTurn(int row, int e, int d);
    bool efxLive(int row, int e);
    std::string efxName(int row, int e);
    std::string efxText(int row, int e);
    void tsOpen(int k);
    void tsShow();
    void tsStep(int e, int d);
    void tsLabels(const std::function<void(int, const std::string &, const std::string &)> &label);
    void tcNext();
    void tcShow();
    void tcTarget(int d);
    std::string tcName_;                     // RENAME: the name being edited
    void tcChar(int k, int d);
    void tcRun();
    int tcAsk_ = -1;                         // a track command that asked first (REPLACE / DELETE)
    // SAVE / SAVE AS (eps_host_session.cpp): over the file it came from or as a new file in its
    // folder; inside a raw image (floppy or SCSI) into the image, else an EFE
    bool saveInstrument(int k, bool asNew, const std::string &name, std::string &where, std::string &err);
    bool deleteChosen(std::string &what, std::string &err);   // DELETE FILE: the browser's choice
    // after a write into an image: the tracks' instrument numbers follow their files
    std::vector<std::pair<int, std::string>> imgHold(const std::string &img);
    void imgFollow(const std::string &img, const std::vector<std::pair<int, std::string>> &held);
    // the work copies (eps_host_session.cpp): kept up to date when the session is written
    std::string workDir() const;
    void workUpdate();
    static uint64_t instHash(const Instrument &in);
    std::string uiState() const;            // mode, menu, selection, mixer page, folder
    std::string uiLast_;
    // Play in EDIT (eps_host_track.cpp): the trigger of the track; ARP runs from tick
    int trigTrack_ = -1;
    int trigNote_ = -1;
    void trigger(bool down);
    void trkNote(int k, int note, int vel);
    void midiOut(const Track &T, int type, int d1, int d2);   // on the track's channel and port   // a note on track k (EPS instrument or plugin)
    // the effect modes, files, FX EDIT (eps_host_fx.cpp)
    int fxMode_ = 1;                         // 0 OFF, 1 INST, 2 BANK, 3.. ROM effect 1..
    std::vector<uint8_t> fxBank_;
    std::string fxBankName_, fxBankFile_;   // the bank effect's name, the file it came from
    bool fxEdited_ = false;                  // the effect playing was edited (FX EDIT)
    bool fxAfter_ = false;                   // the effect to follow once the lock is free
    std::vector<RomEffect> romFx_;
    std::vector<FxFile> fxFiles_;
    int fxFilePick_ = 0;
    int fxCat_ = -1;                         // CATEGORY: -1 all, else the effects of one (FX menu)
    FxCategories fxCats_;                    // the table plus <library>/FXCAT.TXT
    bool fxInCat(const std::string &name) const { return fxCat_ < 0 || fxCats_.category(name) == fxCat_; }
    void fxScanFiles();
    std::string fxCatText() const;
    void fxPark();
    std::string fxModeText() const;
    std::string fxMacro(int d);
    std::string fxSelect(const char *which, int d);
    std::vector<int> fxCells() const;
    bool fxLoadFile(int k, std::string &err);
    bool fxReadFile(int k, std::vector<uint8_t> &d, std::string &err);
    bool fxSaveBank(std::string &err, std::string &path);
    std::vector<uint8_t> rom_;               // the EPS ROM (envelope templates), if in the library
    std::vector<EnvTemplate> envTpls_;
    const std::vector<EnvTemplate> &envTemplates();
    int envTpl_ = 0, toTrack_ = 0, toEnv_ = 2;
    uint32_t envSeed_ = 1;
    Envelope envBuf_, envPrev_;
    bool envBufSet_ = false, envPrevSet_ = false;
    // the ESP program as native code (es5510_compile), cache <library>/esp-cache
    std::unique_ptr<EspCompiler> espc_;
    bool espTold_ = false;
    double espAskMs_ = 0, espAskMs2_ = 0;
    std::mutex outMu_;
    std::vector<Lcx3::Bytes> outbox_;   // MIDI for the LCXL3, written by flush() outside the lock
    void flush();
    // pictures (eps_host_gfx.cpp)
    bool gfxPending_ = false, gfxShowing_ = false;
    std::atomic<bool> gfxAcked_{true};
    double tempShownMs_ = -1e9;             // when a temporary display (a control's, the overlay) last came up
    double gfxOverlayMs_ = -1e9;            // the last picture sent into the overlay
    bool gfxStatDirty_ = false;             // the stationary display still lacks the last picture      // (cfg_.pictureAck) the device took the last picture
    int gfxKind_ = 0, gfxEnvNow_ = 2;
    std::string gfxTitle_;
    double gfxSentMs_ = 0;
    double gfxTurnMs_ = -1;                 // when the control behind the next picture turned (log)
    int gfxLogs_ = 0;                       // the first pictures after the start: their delay logged
    int gfxKind(const LcxCell &c) const;
    int gfxEnv(const LcxCell &c) const;
    void gfxDraw(int kind, int env, const std::string &title, Lcx3::Bytes &out);
    void gfxCell(const LcxCell &c, const std::string &name, const std::string &value);
    void gfxTick(double nowMs);
    void gfxMenu();
    float gfxLevelDb_ = -99.f;
    int gfxLegendRow_ = 1;
    std::string gfxNames_[8];               // kind 7: a plugin row's 8 parameter names
    uint8_t gfxPlugPic_[6][128] = {};      // kind 8: a plugin's own picture (Plugin::pic)
    double pulseMs_ = 0;
    std::string gfxLine2_;
    // the effect tracks FX 1 / FX 2 (eps_host_fxtrk.cpp): SEND 1 / 2 of every track into bus 1
    // of an EPS effect of their own (a ROM effect or an effect file), its output back to the
    // main out at RETURN; in EDIT after track 16 (Track >), menus FX TRACK and FX EDIT
  public:
    static constexpr int kFxTracks = 2;
    struct FxTrack {
        FxRunner run;
        std::vector<uint8_t> loaded;             // the block in its ESP
        int rom = -1;                            // the ROM effect playing, -1: none or a file
        int file = -1;                           // the effect file (fxFiles_), when rom is -1
        std::string fileName, filePath;          // that file (kept for the session)
        int ret = 100;                           // RETURN 0..127
        bool bypass = false;
        bool espTold = false;
        bool edited = false;                     // FX EDIT changed its EPS effect (kept as a work copy)
        int type = 0;                            // 0 the EPS effect, else NativeFx (D50 REV, SVERB, VRS ...)
        std::unique_ptr<NativeFx> nfx;
        bool on() const { return (nfx || run.m.loaded()) && !bypass; }
    };
    const FxTrack &fxTrack(int k) const { return fxt_[k]; }
    int fxTrackSelected() const { return fxSel_; }
  private:
    FxTrack fxt_[kFxTracks];
    int fxSel_ = -1;                             // EDIT on FX track k, -1: an instrument track
    std::vector<float> fs_[kFxTracks][2], twet_[kFxTracks][2], zero_;
    FxMachine &fxM() { return fxSel_ >= 0 ? fxt_[fxSel_].run.m : fx_.m; }   // what FX EDIT edits
    const FxMachine &fxM() const { return fxSel_ >= 0 ? fxt_[fxSel_].run.m : fx_.m; }
    void fxtSelect(int k);                       // EDIT: FX track k (-1: back to the instrument track)
    void fxtLoad(int k, const std::vector<uint8_t> &block);
    std::string fxtStep(const char *which, int d);
    std::string fxtText(const char *which) const;
    std::string fxtName(int k) const;
    std::string fxtCellName(const char *which) const;   // TYPE's own control names (tp<page><slot>)
    void fxtSetType(int k, int type);             // the lock held
    void fxtProcess(int k, const float *const *in, int n, float *l, float *r);
    // the effect's worker thread (its own core)
    struct FxWorker {
        std::thread th;
        std::atomic<int> state{0};               // 0 idle, 1 a block to do, 2 done
        std::atomic<bool> quit{false};
        std::atomic<int> audioCpu{-1};           // the audio thread's core (the worker avoids it)
        std::vector<float> in[6], out[2];
        bool mainOn = false;                     // the block has the main effect
        bool tOn[kFxTracks] = {false, false};    // ... and the FX tracks
        std::vector<float> tin[kFxTracks][2], tout[kFxTracks][2];
        int n = 0;
        long overruns = 0;
    };
    std::unique_ptr<FxWorker> fxw_;
    void fxWorkerLoop();
    void fxSync();
    // session and SAVE (eps_host_session.cpp)
    bool sessionDirty_ = false;
    double dirtyMs_ = -1, nowMs_ = 0;
    void changed();
    void saveAsk(double nowMs, bool fromCmd = false);   // fromCmd: Play confirms, not Record
  public:
    void saveSession();
    void loadSession();                      // at the start: the tracks of the last run back
    // performances (eps_host_perf.cpp): <library>/PERFS/<NAME>.PRF in the session's format;
    // the browser's PERFS/ shows INIT and them
    std::string perfRoot() const { return cfg_.library + "/:PERFS"; }
    std::string perfDir() const { return cfg_.library + "/PERFS"; }
    bool perfLoad(const std::string &path, std::string &err);   // "" = INIT: everything as at the start
    bool perfSave(std::string &name, std::string &err);         // a new PERFnn
    bool bankLoad(const std::string &path, int index, std::string &err);   // tracks 1-8, the bank effect
    // (tests) the browser into a folder / an image ("<image>" or "<image>/#03"), an item chosen by name
    void browseTo(const std::string &dir) { std::lock_guard<std::mutex> g(mu_); dir_ = dir; listDir(); }
    bool browsePick(const std::string &name) {
        std::lock_guard<std::mutex> g(mu_);
        auto up = [](std::string t) { for (char &c : t) c = char(std::toupper(static_cast<unsigned char>(c))); return t; };
        for (size_t i = 0; i < items_.size(); ++i) if (up(items_[i].name) == up(name)) { pick_ = int(i); browseMs_ = nowMs_; return true; }
        return false;
    }
  private:
    // SAMPLE (eps_host_rec.cpp)
    enum { kRecOff = 0, kRecLevel = 1, kRecArmed = 2, kRecRecording = 3, kRecRootKey = 4, kRecPlacing = 5 };
    static constexpr double kRecSeconds = 60.0;      // the longest take
    struct Rec {
        std::atomic<int> state{0};
        std::vector<float> buf, pre;             // made once (the audio thread never allocates)
        std::atomic<size_t> len{0};
        size_t preW = 0;
        std::atomic<float> peak{0.f};
        float shownPeak = 0;
        int rate = 1, thresh = 0, preMs = 10, input = 2, chopSens = 5, chopLimit = 16, dest = 0, root = 60, rsOut = 0;
        bool monitor = true, filter = true;
        double shownMs = 0;
        int shownState = 0;
        bool settings = false;              // a setting turned at the level: the settings alone shown
                                            // (Record: back to the level, again: armed)
    } rec_;
    std::vector<float> recIn_;
    void recInit();
    struct Resample { bool on = false; int key = 60; double endMs = 0; int saved[4] = {}; } rs_;
    void rsStart(int key, int tenths, int out);
    void rsTick(double nowMs);
    void recBlock(const float *in, int n);
    void recPress();
    void recOff();
    void recShow(bool force);
    bool recRootKey(int note);
    void recPlace();
    std::string recText(const char *n);
    void recStep(const char *n, int d);
    // ENV TYPE / SCALE (eps_host_env.cpp): the morph position (-1 EIGENE) and scale per envelope
    int envPos_[3] = {-1, -1, -1}, envScale_[3] = {0, 0, 0};
    static int envFormCount();
    void envWrite(int env, int pos, int s);
    std::string envType(int env, int d, std::string &name);
    std::string envScaleStep(int env, int d, std::string &name);
    void send(const Lcx3::Bytes &b);
    void send(const std::vector<Lcx3::Bytes> &v);
    void lcxDo(const Lcx3::Out &o);
    void show(const std::string &title, const std::string &name, const std::string &value);
    void pop(const std::string &name, const std::string &value);
    void showMenu();
    void showLegend(int row);
    void leds(bool force);
    void fit();
    void cell(int row, int enc, int d, bool fine = false);
    void mix(int row, int track, int d, bool shift = false);
    std::string macro(const std::string &m, int d, std::string &name);
    std::string cellText(const LcxCell &c);
    int get(const char *name);
    void set(const char *name, int v);
    std::string text(const char *name);
    int routeStep(int dest, int src, int d);
    int velStep(int env, int d);
    int levelStep(int env, int d);

    void listDir();
    // plugin tracks (eps_host_plug.cpp); the browser's folder PLUGINS is not on disk
    std::string plugRoot() const { return cfg_.library + "/:PLUGINS"; }
    std::string plugDir() const;             // where a plugin finds its files (the TX81Z ROM)
    std::vector<std::unique_ptr<Plugin>> plugTrash_;   // freed in tick, outside the lock
    double plugTickMs_ = -1e9;
    void plugDrop(int k);                    // the track's plugin out (lock held)
    void plugSurface();                      // the surface's plugin rows for the selected track
    void plugShow();
    void plugLabels(const std::function<void(int, const std::string &, const std::string &)> &label);
    void plugRowSel(int i);
    void plugTurn(int row, int enc, int d);
    void plugTick(double nowMs);
    void plugBrowse(std::vector<Item> &out) const;
    void perfBrowse(std::vector<Item> &out) const;
    void perfReset();                        // every track empty, mixer, FX tracks and effect as at the start
    // banks (eps_host_bank.cpp): an image's file (index) or an EFE bank (index -1)
    bool bankRead(const std::string &path, int index, std::vector<uint8_t> &d, std::string &err);
    bool bankSave(const std::string &name, std::string &saved, std::string &err);   // (lock held)
    bool createDir(const std::string &name, std::string &made, std::string &err);   // (lock held)
    std::unique_ptr<Bank> bank_;             // the bank loaded or saved last (its header kept)
    std::string bankName_;
    std::string bankReqPath_;               // OPEN twice on a bank: loaded by tick (no lock held)
    int bankReqIndex_ = -1;
    bool bankReq_ = false;
    // preview and KEYS (eps_host_preview.cpp)
    Track preview_;                          // the slot the browser's choice is heard in (not a track)
    std::string previewKey_;                 // what it holds
    bool usePreview_ = false;               // the held pads play the preview slot (else the track)
    void previewPrepare();
    void holdNote(int pad, bool on);         // (lock held) pad 0-15
    void keysNote(int pad, bool on);         // (lock held) KEYS
    void holdEnd();                          // (lock held)
    bool keysOn_ = false;
    int padNote_[16];                        // the note each pad started (its off goes there)
    void keysColours();                      // the pads' root / black-key colours from the track's scale
    int padNoteOf(int pad) const;
    void trackReset(int k);                  // (lock held) empty, settings as at the start
    // fxPrefix: where the effects' copies go (the session: <work dir>/, a performance:
    // <PERFS>/<NAME>.); they are written after the state is read
    std::string sessionText(const std::map<int, std::string> *work, const std::string &fxPrefix);
    std::map<std::string, uint64_t> fxCopyHash_;   // the effect copies written last (unchanged: not again)
    bool fxBankDirty_ = false;               // the bank effect differs from its file (edited, a ROM effect, a bank's)
    void loadState(const std::string &path, bool perf);
    // A question waiting for its answer (Peter 2026-12-23: no double clicks): the first press
    // asks ("… YES?"), Play answers yes (Record too for SAVE), Shift + Play no; anything else
    // drops it. The key says what was asked: "perf:<path>", "bank:<path>#<i>", ":save" (a new
    // performance), "save" (the track's instrument).
    std::string askKey_;
    bool perfSaveReq_ = false;              // Record twice in PERFS: saved by tick (no lock held)
    void fxFollow();                        // the effect of the selected instrument into the ESP
  public:
    bool fxNative() { return fx_.m.loaded() && fx_.m.esp().usingCompiled(); }
  private:
    void say(const std::string &s) { if (log) log(s); }
};

}  // namespace eps
