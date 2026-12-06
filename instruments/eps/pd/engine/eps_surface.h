// eps_surface — the Launchkey surface of eps~: PLAY and EDIT, the pages of eps_pages.h,
// the pads with fixed meanings and their colours. No Pd here: the surface turns pads and
// encoders into messages for eps~ (the same ones the editor sends) and says which page the
// encoders act on; eps~ reads and writes the values and draws the display.
//
//   PLAY (TRACK MODE)  pads: 36 > 37 TRK> 38 INIT (twice) 39 PAT> 41 SMPL 42 OPEN
//               44 < 45 <TRK 46 SAVE (twice) 47 PAT< 48 SEL 50 EXIT 51 MODE
//         TRK> <TRK: the track (1-16) that loads, plays and is edited.
//         > <: through the folder shown (nothing loads), OPEN: a folder: into it, a patch:
//         load it; EXIT: one level up (the top: the library, images as folders). The display
//         shows where it is after each step. Cyan > <, green OPEN, yellow EXIT, red SMPL.
//         encoders: CC page 1 = T1 TRACK (volume, pan, FX1, FX2, MIDI in, MIDI out, -, output
//         of the track), CC page 2 = P1 PERFORM, CC page 3 = P2 PLAY
//   EDIT  INST: E1, then E1T TRACK (track, MIDI channel, volume, pan, output, effect on),
//         then HOME. CMD: the commands of the area pad pressed last (INST LAYER WAVE AMP LFO
//         ENV1-3, after FX / FX EDIT the effect's: FX CMD); that pad flashes; encoder 1 the
//         command, CMD twice runs it. ENV: TEMPLATE (encoder 2 the template), RESTORE, COPY,
//         PASTE. PITCH: the pitch table commands (EDIT: page E23, a key played is the source
//         key). FILTER: none, CMD dark.
//   EDIT  pads: 36-42 the areas INST LAYER WAVE PITCH FILTER AMP LFO, 43 ENV1
//               44 ENV2 45 ENV3 46 L> 47 FX 48 FX EDIT 49 CMD 50 SMPL 51 MODE
//         An area pad: its first page, again: the next, after the last: HOME (the patch name
//         with L and WS; encoder 1 the wavesample). ENV1-3 select the envelope and page
//         through it. L>: the next layer. A key played selects its wavesample (follow).
//         FX: the type (E21), again: the next, OFF ROM DISK INST; encoder 1 the ROM effect or
//         the folder, encoder 2 the file. FX EDIT: the effect's pages of eight (VAR first),
//         then HOME. CMD after FX / FX EDIT: FX CMD (E22: encoder 1 LOAD, COPY TO BANK, COPY
//         TO INST, SAVE BANK EFFECT, DELETE INST EFFECT; CMD twice runs it).
//         encoders: encoder n = cell n of the page shown, whatever CC page the Launchkey is on
//   SEL (PLAY) held: SEL + OPEN: DELETE?, SEL + SAVE: the bank.
//   MODE (51, bottom right, in both layers): PLAY <-> EDIT; blue in PLAY, purple in EDIT.
//   SMPL: the SAMPLE page and the level display, then record, then stop (PLAY ROOT KEY).
//   CMD:  the COMMAND page, then pressed twice: run the command; encoder 1 old <-> new; with
//         a result to keep CMD is green: pressed, it keeps the one playing.
#pragma once

#include <string>
#include <vector>

#include "eps_pages.h"

namespace eps {

class Surface {
public:
    enum Mode { Play = 0, Edit = 1 };
    // What eps~ reports to the surface.
    struct Status {
        int rec = 0;        // 0 off, 1 level, 2 armed, 3 recording, 4 root key
        int cmd = 0;        // 0 idle, 1 busy, 2 NEW plays, 3 OLD plays
        int env = 2;        // 0..2 = ENV1..ENV3
        bool navDir = false;  // PLAY: the folder browser shows a folder (OPEN lights)
        bool navTop = true;   // PLAY: the browser is at the top (the library): no UP
        int fxPages = 0;      // pages of eight effect parameters (0 = no effect loaded)
        int fxPage = 0;       // the one shown
        int fxSources = 0;    // effect files to load (0: none or no ROM / OS)
        bool fxSystem = false;  // ROM and OS there: the effects work
    };
    // A message for eps~ ("presetstep 1", "rec start" ...) or, starting with '@', for the
    // display: "@page" (show the page's legend), "@mode" (PLAY / EDIT changed: pad legend),
    // "@ask <what>" (pressed once, press again), "@cmdask".
    using Actions = std::vector<std::string>;

    Mode mode = Play;
    int page = 0;           // kPages index
    int fwPage = 0;         // the CC page the Launchkey sent last (feedback goes there)
    bool selHeld = false;

    static constexpr double kTwiceMs = 1500.0;   // INIT, SAVE, CMD: the second press within

    // The controller layer's CC pages (common/tools/ctlayer.py): page and encoder of a CC.
    static bool ccPage(int cc, int &pg, int &enc);
    static int ccOf(int pg, int enc);            // -1 = none

    // An encoder: the cell it acts on (-1 = not for the surface). In PLAY the CC page
    // chooses P1 / P2; pageChanged tells that the page changed with it.
    int encoder(int cc, bool &pageChanged);
    Actions pad(int note, bool down, double nowMs, const Status &st);
    Actions setMode(Mode m);
    Actions setPage(int p);                      // also switches the mode
    void keyUsed() { selUsed_ = true; }          // a key played while SEL is held

    // Velocity of each pad LED (the firmware's palette: colour + 32 flashing + 64 pulsing,
    // 16 + n dimmed); pads 36..51.
    void padColours(const Status &st, double nowMs, int out[16]) const;
    void colours(const Status &st, double nowMs, int out[16]) const;   // dimmed / bright
    // Something waits for its second press (the display and the LEDs need a timer).
    bool armed(double nowMs) const;
    const Page &current() const { return kPages[page]; }
    int area() const { return kPages[page].area; }

private:
    int lastPlay_ = 0, lastEdit_ = kAreas[kAreaHome].first;   // EDIT starts at HOME
    double initArm_ = -1e9, saveArm_ = -1e9, cmdArm_ = -1e9;
public:
    bool saveTo = false;     // PLAY: SAVE pressed, SAVE TO? (navigate, SAVE again: save there)
    bool saveBank = false;   // PLAY: SEL + SAVE: SAVE BANK TO? (the same, the bank)
    bool delAsk = false;     // PLAY: SEL + OPEN pressed, DELETE? (SEL: yes, anything else: no)
    static constexpr int kFxCmds = 5;
    bool full = true;        // pads at full brightness (the area shown pulses), else dimmed / bright
    static constexpr int kTrkCmds = 2;
    int trkCmd = 0;          // (no longer on the TRACK page: INST's commands)
    // CMD: the commands of the area pressed last (as the EPS's COMMAND + page button):
    // 0 INST 1 LAYER 2 WAVE 5 AMP 6 LFO, kAreaEffect the effect's; others have none
    int cmdArea = 2;
    // SMPL, before recording: 1 INTO LAYER?, 2 NEW SAMPLE? (encoder 1 chooses, eps~ fills these),
    // 3 answered: the level display and the settings, SMPL records
    int smplAsk = 0;
    bool meterHold = false;
    // MAKE TRANSWAVE MORPH: SELECT WS (encoder 1 a wavesample, CMD adds it, the fifth or CMD
    // twice runs it); eps~ fills these
    bool morphSel = false;
    int morphPick = 0;
    std::vector<int> morphList;  // a setting turned: its value stays on the display until SMPL
    int smplLayer = 0;       // the layer chosen (0-based)
    bool smplNewLayer = false;
    int smplWs = 0;          // 0 NEW SAMPLE, 1 NEW CHOP, 2 REPLACE CHOP, 2 + k: REPLACE WS k (position)
    int cmdPick = 0;         // the command chosen in that list (eps~ keeps the list)
    static bool hasCommands(int area);
    int fxCmd = 0;           // FX CMD: 0 LOAD 1 COPY TO BANK 2 COPY TO INST 3 SAVE BANK FX 4 DELETE INST FX
private:
    bool selUsed_ = false;
    int selNote_ = -1;            // the pad held as SEL
    Actions smpl(const Status &st);
};

} // namespace eps
