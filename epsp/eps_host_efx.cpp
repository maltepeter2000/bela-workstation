// eps_host_efx — the effects page of TRACK MODE (Shift + DAW MIXER, Peter 2026-12-23):
//   page 1  row 1: FX 1's parameters, row 2: FX 2's (an effect of the host's own: its first
//           page of controls; the EPS effect: its first eight FX EDIT parameters), row 3: TYPE,
//           PRESET, RETURN, BYPASS of FX 1 (E1-E4) and FX 2 (E5-E8)
//           (PRESET with TYPE EPS: the effect, the ROM effects then the effect files)
//   page 2  FX MORE: row 1 / 2 FX 1 / FX 2's parameters 9-16 (the second page of controls),
//           row 3 their parameters 17-20 (FX 1 E1-E4, FX 2 E5-E8)
//   page 3  INSERT 1 (row 1) / INSERT 2 (row 2) of the selected track: E1-E4 its parameters,
//           E5 MIX; row 3 as they sound: E1 OVERDRIVE, E2 the type of INSERT 1, E3 of INSERT 2
// Page down / up between them, a track pad chooses the track (page 2), Shift + DAW MIXER again
// closes it. The rows' colours are the effects' colours on the mixer pages (eps_lcxl3).
#include "eps_host.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace eps {

namespace {
// as the mixer (eps_host_lcx.cpp): one detent one step, fast two, very fast three; amounts doubled at three
int tame(int d) {
    const int a = std::abs(d);
    const int n = a <= 2 ? 1 : a <= 5 ? 2 : 3;
    return d > 0 ? n : d < 0 ? -n : 0;
}
int amtStep(int d) { return d * (std::abs(d) >= 3 ? 2 : 1); }
const char *const kFxSet[4] = {"ttype", "tpre", "tret", "tbyp"};
const char *const kFxSetName[4] = {"TYPE", "PRESET", "RETURN", "BYPASS"};
const char *const kFxIdx[24] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11",
                                "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23"};   // FX EDIT cells
}  // namespace

void Host::efxShow() {
    if (lcx_.efx <= 2)
        show(lcx_.efx == 1 ? "EFFECTS" : "EFFECTS MORE", "FX1 " + fxtName(0), "FX2 " + fxtName(1));
    else {
        const Track &T = tracks_[sel_];
        show("INSERTS TRACK " + std::to_string(sel_ + 1), std::string("I1 ") + insertDef(T.ins[0]).name,
             std::string("I2 ") + insertDef(T.ins[1]).name);
    }
    labelControls();
}

// what an encoder of the page is: (what, a, b): 1 FX a's parameter b (0-23), 2 FX a's setting b,
// 3 INSERT a's parameter b, 4 INSERT a's MIX, 5 INSERT a's type, 6 OVERDRIVE; 0 nothing
namespace {
struct Ec { int what, a, b; };
Ec ecOf(int page, int row, int e) {
    if (page == 1) return row < 2 ? Ec{1, row, e} : Ec{2, e / 4, e % 4};
    if (page == 2) return row < 2 ? Ec{1, row, 8 + e} : Ec{1, e / 4, 16 + e % 4};
    if (row < 2) return e < 4 ? Ec{3, row, e} : e == 4 ? Ec{4, row, 0} : Ec{0, 0, 0};
    return e == 0 ? Ec{6, 0, 0} : e == 1 ? Ec{5, 0, 0} : e == 2 ? Ec{5, 1, 0} : Ec{0, 0, 0};
}
// a native effect's control b: page b / 8, slot b % 8
std::string tpOf(int b) { return "tp" + std::to_string(b / 8) + std::to_string(b % 8); }
}  // namespace

bool Host::efxLive(int row, int e) {
    const Ec c = ecOf(lcx_.efx, row, e);
    const int was = fxSel_;
    bool live = false;
    switch (c.what) {
        case 1: {
            fxSel_ = c.a;
            if (fxt_[c.a].nfx) live = fxtCellName(tpOf(c.b).c_str()) != "-";
            else {
                const FxMachine &m = fxM();
                live = m.loaded() && c.b < int(fxCells().size());
            }
            break;
        }
        case 2:
            live = c.b != 1 || (fxt_[c.a].nfx ? fxt_[c.a].nfx->def().presets > 0 : !romFx_.empty() || !fxFiles_.empty());
            break;
        case 3: {
            const Track &T = tracks_[sel_];
            live = T.ins[c.a] && *insertDef(T.ins[c.a]).param[c.b];
            break;
        }
        case 4: live = tracks_[sel_].ins[c.a] != 0; break;
        case 5: case 6: live = true; break;
        default: break;
    }
    fxSel_ = was;
    return live;
}

std::string Host::efxName(int row, int e) {
    const Ec c = ecOf(lcx_.efx, row, e);
    const std::string fx = "FX" + std::to_string(c.a + 1) + " ", in = "I" + std::to_string(c.a + 1) + " ";
    const int was = fxSel_;
    std::string n = "-";
    switch (c.what) {
        case 1:
            fxSel_ = c.a;
            if (fxt_[c.a].nfx) { const std::string l = fxtCellName(tpOf(c.b).c_str()); if (l != "-") n = fx + l; }
            else {
                const std::vector<int> cells = fxCells();
                const FxMachine &m = fxM();
                if (m.loaded() && c.b < int(cells.size()) && cells[size_t(c.b)] < int(m.params().size()))
                    n = fx + m.params()[size_t(cells[size_t(c.b)])].name;
            }
            break;
        case 2: n = fx + kFxSetName[c.b]; break;
        case 3: {
            const Track &T = tracks_[sel_];
            if (T.ins[c.a] && *insertDef(T.ins[c.a]).param[c.b]) n = in + insertDef(T.ins[c.a]).param[c.b];
            break;
        }
        case 4: n = in + "MIX"; break;
        case 5: n = "INSERT " + std::to_string(c.a + 1); break;
        case 6: n = "OVERDRIVE"; break;
        default: break;
    }
    fxSel_ = was;
    return n;
}

std::string Host::efxText(int row, int e) {
    const Ec c = ecOf(lcx_.efx, row, e);
    const int was = fxSel_;
    std::string v;
    switch (c.what) {
        case 1:
            fxSel_ = c.a;
            if (fxt_[c.a].nfx) v = fxtText(tpOf(c.b).c_str());
            else {
                fxSel_ = was;                        // (efxLive looks itself)
                const bool live = efxLive(row, e);
                fxSel_ = c.a;
                if (live) v = cellText(LcxCell{"", 'f', kFxIdx[c.b]});
            }
            break;
        case 2: fxSel_ = c.a; v = fxtText(kFxSet[c.b]); break;
        case 3: {
            const Track &T = tracks_[sel_];
            if (T.ins[c.a] && *insertDef(T.ins[c.a]).param[c.b]) v = insertText(T.ins[c.a], c.b, T.insp[c.a][c.b]);
            break;
        }
        case 4: if (tracks_[sel_].ins[c.a]) v = std::to_string(tracks_[sel_].insmix[c.a]); break;
        case 5: v = insertDef(tracks_[sel_].ins[c.a]).name; break;
        case 6: v = tracks_[sel_].drive ? std::to_string(tracks_[sel_].drive) : "OFF"; break;
        default: break;
    }
    fxSel_ = was;
    return v;
}

// (the lock held) an encoder of the page turned
void Host::efxTurn(int row, int e, int d) {
    d = tame(d);
    const Ec c = ecOf(lcx_.efx, row, e);
    if (!c.what || !efxLive(row, e)) { pop(efxName(row, e), "-"); return; }
    const int was = fxSel_;
    Track &T = tracks_[sel_];
    switch (c.what) {
        case 1:
            fxSync();
            fxSel_ = c.a;
            if (fxt_[c.a].nfx) fxtStep(tpOf(c.b).c_str(), d);
            else { std::string nm; fxParamStep(c.b, d, nm); }
            break;
        case 2: fxSync(); fxSel_ = c.a; fxtStep(kFxSet[c.b], d); break;
        case 3: T.insp[c.a][c.b] = std::clamp(T.insp[c.a][c.b] + d, 0, 127); changed(); break;
        case 4: T.insmix[c.a] = std::clamp(T.insmix[c.a] + amtStep(d), 0, 127); changed(); break;
        case 5: insSet(T, c.a, T.ins[c.a] + (d > 0 ? 1 : -1)); changed(); break;
        case 6: T.drive = std::clamp(T.drive + amtStep(d), 0, 127); changed(); break;
        default: break;
    }
    fxSel_ = was;
    pop(efxName(row, e), efxText(row, e));
    if (c.what == 2 || c.what == 5) { efxShow(); leds(false); }   // a new effect: its names, its rings
}

}  // namespace eps
