// eps_surface — see eps_surface.h.
#include "eps_surface.h"

#include <algorithm>
#include <cstdio>

namespace eps {

namespace {

bool reserved(int cc) {
    return cc == 32 || cc == 38 || (cc >= 64 && cc <= 69) || cc == 84 || cc == 88 || (cc >= 96 && cc <= 101);
}

// pad colours (launchkey_firmware cfw/drum_pads.c)
constexpr int kOff = 16;          // black, dimmed: dark (0 would give the pad back to the Launchkey)
[[maybe_unused]] constexpr int kWhite = 1, kRed = 2, kOrange = 3, kYellow = 4, kGreen = 5, kCyan = 6, kBlue = 7,
              kPurple = 8, kPink = 9;
constexpr int kDim = 16, kFlash = 32, kPulse = 64;
// EDIT, top row: a colour of its own for each area (dimmed, bright when its page is shown):
// INST white, LAYER yellow, WAVE cyan, PITCH pink, FILTER lime, AMP amber, LFO sky, ENV magenta
// One colour per job, in eps~ and in every plugin (the same areas):
// white PERFORM / CMD / SEL, yellow oscillator and voice (WAVE, PITCH), green FILTER, amber AMP,
// magenta envelopes, sky modulation (LFO, MOD matrix), cyan effects, teal setup (INST, LAYER);
// actions: green open / load, orange INIT (flashing while it waits for the second press), red
// sampling, purple MODE / back (never dimmed), navigation cyan / orange / pink.
// Order: INST LAYER WAVE PITCH FILTER AMP LFO ENV
constexpr int kTeal = 11, kMagenta = 12, kAmber = 13, kSky = 14;
constexpr int kAreaColour[8] = {kTeal, kTeal, kYellow, kYellow, kGreen, kAmber, kSky, kMagenta};

int sampleColour(int rec) {
    switch (rec) {
        case 1: return kRed;                  // level display
        case 2: return kRed + kFlash;         // armed
        case 3: return kRed + kFlash;         // recording
        case 4: return kRed + kPulse;         // play the root key
        default: return kDim + kRed;
    }
}

}  // namespace

bool Surface::ccPage(int cc, int &pg, int &enc) {
    if (cc < 20 || cc > 119 || reserved(cc)) return false;
    int k = 0;
    for (int c = 20; c < cc; ++c)
        if (!reserved(c)) ++k;
    pg = k / 8;
    enc = k % 8;
    return true;
}

int Surface::ccOf(int pg, int enc) {
    int k = 0;
    for (int c = 20; c < 120; ++c) {
        if (reserved(c)) continue;
        if (k == pg * 8 + enc) return c;
        ++k;
    }
    return -1;
}

int Surface::encoder(int cc, bool &pageChanged) {
    pageChanged = false;
    int pg = 0, enc = 0;
    if (!ccPage(cc, pg, enc)) return -1;
    fwPage = pg;
    if (mode == Play) {
        if (pg > 2) return -1;                   // T1 TRACK, P1, P2 only
        if (page != pg) {
            page = lastPlay_ = pg;
            pageChanged = true;
        }
    }
    return kPages[page].cell[enc].kind ? enc : -1;
}

Surface::Actions Surface::setMode(Mode m) {
    Actions a;
    if (m == mode) return a;
    if (mode == Edit && kPages[page].area == kAreaSample) a.push_back("rec level 0");
    mode = m;
    page = m == Play ? lastPlay_ : lastEdit_;
    a.push_back("@mode");
    return a;
}

Surface::Actions Surface::setPage(int p) {
    Actions a;
    if (p < 0 || p >= kPageCount) return a;
    const bool play = kPages[p].area < 0;
    if (mode == Edit && kPages[page].area == kAreaSample && kPages[p].area != kAreaSample)
        a.push_back("rec level 0");
    mode = play ? Play : Edit;
    if (p != page) cmdArm_ = -1e9;           // CMD asked on another page: asks again
    page = p;
    (play ? lastPlay_ : lastEdit_) = p;
    a.push_back("@page");
    return a;
}

// SMPL: the questions first (INTO LAYER?, NEW SAMPLE?), then the level display with the
// settings, then record, stop, ROOT KEY?
Surface::Actions Surface::smpl(const Status &st) {
    meterHold = false;
    if (mode != Edit || kPages[page].area != kAreaSample) {
        Actions a = setPage(kAreas[kAreaSample].first);
        if (st.rec == 0) a.push_back("rec level 1");
        smplAsk = st.rec <= 1 ? 1 : 0;
        if (smplAsk) a.push_back("@smplask");
        return a;
    }
    switch (st.rec) {
        case 0: smplAsk = 1; return {"rec level 1", "@smplask"};
        case 1:
            if (smplAsk == 1) { smplAsk = 2; return {"@smplask"}; }
            if (smplAsk == 2) { smplAsk = 3; return {"@smplset"}; }   // the answers, then the level
            if (smplAsk == 3) { smplAsk = 0; return {"rec start"}; }
            smplAsk = 1;
            return {"@smplask"};
        case 4: return {"rec root 60"};              // ROOT KEY?: SMPL is C3
        default: return {"rec stop"};             // armed: cancel, recording: stop
    }
}

Surface::Actions Surface::pad(int note, bool down, double now, const Status &st) {
    const int i = note - 36;
    if (i < 0 || i > 15) return {};
    if (!down && note == selNote_) {             // SEL let go (also after the mode changed)
        selHeld = false;
        selNote_ = -1;
        return {};
    }
    const bool smplPad = mode == Play ? i == 5 : i == 14;
    if (down && !smplPad && (smplAsk || st.rec >= 2)) {   // another pad cancels sampling
        if (smplAsk) { smplAsk = 0; return {"@smplcancel"}; }
        return {"rec cancel"};
    }
    const bool sel = mode == Play && i == 12;       // SEL: PLAY only
    if (down && delAsk) {                        // DELETE?: SEL is yes, any other pad no
        delAsk = false;
        if (sel) return {"delete"};
        return {"@cancel"};
    }
    if (sel) {
        if (down) {
            selHeld = true;
            selNote_ = note;
            selUsed_ = false;
        }
        return {};
    }
    if (!down) return {};
    if (saveTo && !(mode == Play && (i == 0 || i == 8 || i == 6 || i == 14 || i == 10))) {
        saveTo = false;                          // SAVE TO?: a pad other than the browser's: no
        saveBank = false;
        if (i != 15) return {"@cancel"};
    }
    if (i == 15) return setMode(mode == Play ? Edit : Play);   // MODE, the same pad in both
    if (selHeld) selUsed_ = true;
    if (mode == Play) {
        switch (i) {
            case 0: return {"nav step 1"};
            case 8: return {"nav step -1"};
            case 6:
                if (selHeld) { delAsk = true; return {"@delask"}; }   // SEL + OPEN: DELETE?
                return {"nav open"};
            case 14: return {"nav up"};
            case 2:
                if (now - initArm_ < kTwiceMs) { initArm_ = -1e9; return {"init"}; }
                initArm_ = now;
                return {"@ask INIT"};
            case 10:                             // SAVE TO? then navigate, SAVE again: save
                if (saveTo) {
                    saveTo = false;
                    const bool b = saveBank;
                    saveBank = false;
                    return {b ? "banksave" : "save"};
                }
                saveTo = true;
                saveBank = selHeld;              // SEL + SAVE: the bank
                return {"@saveto"};
            case 1: return {"inststep 1"};           // TRK>: the next track (location)
            case 9: return {"inststep -1"};          // <TRK
            case 3: return {"cycle patch"};
            case 11: return {"cycle patch -1"};
            case 5: return smpl(st);
            default: return {};
        }
    }
    const int ar = kPages[page].area;
    auto next = [&](int k) {                     // an area: its first page, then the next, then HOME
        const Area &A = kAreas[k];
        if (ar != k) return setPage(A.first);
        if (page + 1 < A.first + A.count) return setPage(page + 1);
        return setPage(kAreas[kAreaHome].first);
    };
    auto join = [](Actions a, const Actions &b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    };
    if (i < 7) { cmdArea = i; return next(i); }
    char b[48];
    if (i <= 9) {                                // ENV1 ENV2 ENV3
        const int e = i - 7;
        cmdArea = 7;
        if (ar == 7 && st.env == e) return next(7);
        std::snprintf(b, sizeof b, "sel env %d", e + 1);
        return join({b}, setPage(kAreas[7].first));
    }
    switch (i) {
        case 10: return {"sel layerstep 1", "@page"};          // L>
        case 11:                                               // FX: the type, again: the next
            if (!st.fxSystem) return {};
            cmdArea = kAreaEffect;
            if (ar != kAreaFxType) return join(setPage(kAreas[kAreaFxType].first), {"fxtype show"});
            return {"fxtype step"};
        case 12:                                               // FX EDIT: the pages, then HOME
            if (!st.fxSystem || st.fxPages <= 0) return {};
            cmdArea = kAreaEffect;
            if (ar == kAreaEffect) {
                if (st.fxPage + 1 < st.fxPages) return {"fxpage 1", "@page"};
                return setPage(kAreas[kAreaHome].first);
            }
            return join({"fxpage 0"}, setPage(kAreas[kAreaEffect].first));
        case 13:                                               // CMD
            if (st.cmd >= 2) return {"cmd keep"};          // a result to keep: CMD keeps it
            if (st.cmd == 1) return {};
            if (ar == kAreaFxCmd) {                        // the effect command shown, twice
                static const char *const kDo[kFxCmds] = {"fxload", "fxcopy bank", "fxcopy inst", "fxsave", "fxdelete"};
                if (now - cmdArm_ < kTwiceMs) { cmdArm_ = -1e9; return {kDo[std::clamp(fxCmd, 0, kFxCmds - 1)]}; }
                cmdArm_ = now;
                return {"@fxask"};
            }
            if (cmdArea == kAreaEffect) {                  // after FX / FX EDIT: the effect's commands
                if (!st.fxSystem) return {};
                return join(setPage(kAreas[kAreaFxCmd].first), {"@fxcmd"});
            }
            if (!hasCommands(cmdArea)) return {};
            if (ar != kAreaCommand) {                      // the commands of the area pressed last
                std::snprintf(b, sizeof b, "@cmdarea %d", cmdArea);
                return join({b}, setPage(kAreas[kAreaCommand].first));
            }
            if (now - cmdArm_ < kTwiceMs) { cmdArm_ = -1e9; return {"cmd do"}; }
            cmdArm_ = now;
            return {"@cmdask"};
        case 14: return smpl(st);
        default: return {};
    }
}

bool Surface::hasCommands(int area) {
    return area == 0 || area == 1 || area == 2 || area == 3 || area == 5 || area == 6 || area == 7;   // all but FILTER
}

bool Surface::armed(double now) const {
    return now - initArm_ < kTwiceMs || now - saveArm_ < kTwiceMs || now - cmdArm_ < kTwiceMs;
}

void Surface::padColours(const Status &st, double now, int out[16]) const {
    colours(st, now, out);
    if (full)                                        // no dimmed pads: the dim LEDs are too dark
        for (int i = 0; i < 16; ++i)
            if (out[i] > kOff && out[i] < kFlash) out[i] -= kDim;
}

void Surface::colours(const Status &st, double now, int out[16]) const {
    for (int i = 0; i < 16; ++i) out[i] = kOff;
    const int avail = kDim + kWhite;
    if (mode == Play) {
        out[0] = out[8] = kDim + kCyan;               // > < through the folder
        out[3] = out[11] = kDim + kPink;              // PAT> PAT<
        out[1] = out[9] = kDim + kOrange;             // TRK> <TRK
        out[2] = now - initArm_ < kTwiceMs ? kOrange + kFlash : kDim + kOrange;   // INIT
        out[10] = saveTo ? kWhite + kFlash : avail;
        if (delAsk) out[12] = kRed + kFlash;          // SEL: yes, delete
        out[6] = st.navDir ? kGreen : kDim + kGreen;  // OPEN: bright on a folder, dim on a patch
        out[14] = st.navTop ? kOff : kDim + kCyan;    // EXIT (up a folder: navigation)
        out[5] = sampleColour(st.rec);
        out[12] = selHeld ? kWhite : avail;
        out[15] = kPurple;                            // MODE
        return;
    }
    const int a = kPages[page].area;
    const int on = full ? kPulse : 0;               // full brightness: the area shown pulses
    for (int i = 0; i < 7; ++i) out[i] = kAreaColour[i] + (a == i ? on : kDim);
    if (a == kAreaCommand && cmdArea < 7) out[cmdArea] = kAreaColour[cmdArea] + kFlash;   // its commands
    for (int e = 0; e < 3; ++e) out[7 + e] = kAreaColour[7] + (a == 7 && st.env == e ? on : kDim);
    if (a == kAreaCommand && cmdArea == 7) out[7 + st.env] = kAreaColour[7] + kFlash;   // ENV's commands
    if (a == kAreaPTable) out[3] = kAreaColour[3] + kFlash;                                // EDIT PITCH TABLE
    out[10] = kDim + kTeal;                          // L> (the layers: setup)
    if (st.fxSystem) {                               // the effect: cyan
        out[11] = a == kAreaFxType ? kCyan + on : kDim + kCyan;
        out[12] = st.fxPages <= 0 && a != kAreaFxCmd ? kOff
                : a == kAreaFxCmd ? kCyan + kFlash : a == kAreaEffect ? kCyan + on : kDim + kCyan;
    }
    out[14] = a == kAreaSample && st.rec == 0 ? kRed : sampleColour(st.rec);
    if (st.cmd == 1) out[13] = kWhite + kPulse;
    else if (st.cmd >= 2) out[13] = kGreen;          // pressed: keep
    else if (now - cmdArm_ < kTwiceMs) out[13] = kWhite + kFlash;
    else if (a == kAreaCommand || a == kAreaFxCmd) out[13] = kWhite;
    else out[13] = hasCommands(cmdArea) || (cmdArea == kAreaEffect && st.fxSystem) ? avail : kOff;
    out[15] = kPurple;
}

} // namespace eps
