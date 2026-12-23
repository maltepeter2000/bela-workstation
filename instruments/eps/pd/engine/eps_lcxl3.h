// eps_lcxl3 — the Launch Control XL 3 surface of eps (EPSP), layout of 2026-12-21
// (tools/eps_lcxl3_pages.py, project doc lcxl3-surface.md). No Pd here: MIDI from the device
// goes in, messages for eps~ and MIDI for the device come out; eps~ resolves the cells,
// reads and writes the values and fills in the value texts.
//
//   TRACK MODE (device: DAW Mixer)
//     pads 1-16       select the track (its group 1-8 / 9-16 under the faders and encoders)
//     Shift + pad     the track's settings
//     encoders        mixer page S1-S4, a column per track of the group; Page ▲▼ the page
//     faders          volume of the group's tracks
//     Track ◄ ►       browser back / on; Play OPEN; Shift + Play UP
//     Record          SAVE; Shift + Record track commands (COPY RENAME DUPLICATE DELETE)
//     Shift + Page    PATCH SELECT (00 0* *0 **)
//   EDIT (device: DAW Control)
//     pads 1-12       INST LAYER WAVE PITCH FILTER AMP LFO ENV1 ENV2 ENV3 FX FXEDIT;
//                     13 PERFORM (STANDARD or TRANSWAVE, as the instrument), 14 MOD;
//                     pressed again: the names of row 1, 2, 3 on the display, then the menu
//     Shift + pad     the menu's commands: R1 E1 the command, the rest its arguments,
//                     Page ▲▼ the command group, Play run, Track ◄ ► OLD / NEW,
//                     Play KEEP, Shift + Play CANCEL, a menu pad or DAW Control leaves (CANCEL)
//     Track ◄ ►       the track; Shift + Track ◄ ► the wavesample; Shift + Page the layer
//     Record          SAMPLE menu; Shift + Record its options; Play the trigger note
//     faders          volume (R1 parameters once pickup in DAW Control is confirmed: faderEdit)
//
// Messages for eps~ (Actions), all starting with '@':
//   @cell <row> <enc> <delta>        a cell of the menu shown (menu()) turned
//   @mix <row> <track> <delta>       TRACK MODE: mixer page mixPage, row, track 0-15
//   @vol <track> <0..127>            a fader
//   @track <n>, @tracksettings <n>   0-15
//   @trackstep <+-1>  @ws <+-1>  @layer <+-1>  @patchsel <+-1>  @env <0..2>
//   @browse <+-1>  @open  @up  @save  @trkcmd  @sample  @recopt  @trigger <0/1>
//   @cmd open <menu id> | pick <delta> | arg <row> <enc> <delta> | group <+-1> | run |
//        old | new | keep | cancel
//   @fader <k> <0..127>              EDIT with faderEdit: R1 encoder k's parameter
//   @mixpage  @dawlost (a Custom Mode was chosen: DAW mode is off)
//   @menu  (the menu changed: show it)   @legend <row>  (show the names of a row)
//   @mode  (TRACK / EDIT changed)
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "eps_lcxl3_pages.h"

namespace eps {

class Lcx3 {
public:
    enum Mode { Track = 0, Edit = 1 };
    enum InstType { Standard = 0, Transwave = 1 };
    using Bytes = std::vector<uint8_t>;
    struct Out {
        std::vector<std::string> acts;   // for eps~
        std::vector<Bytes> midi;         // for the device
    };
    // What eps~ reports.
    struct Status {
        int cmd = 0;              // 0 idle, 1 busy, 2 NEW plays, 3 OLD plays
        bool canSample = true;    // the track can record
    };

    Mode mode = Track;
    InstType instType = Standard;
    int menu = 0;              // kLcxMenus index (EDIT)
    int legend = 0;            // 0 the menu, 1-3 the names of row 1-3 shown
    bool pulse = false;        // the legend's row: white / its colour (the host toggles it)
    int env = 0;               // ENV1..3 for the ENV menu
    int track = 0;             // 0-15
    int fxTrack = -1;          // EDIT on effect track FX 1 / FX 2 (0 / 1): pad 11 FX TRACK, 12 FX EDIT
    // EDIT on a plugin track (9-16): pads 1..plugRows its rows (@plugrow i: rows i..i+2 on the
    // encoders), the encoders @plug <row> <enc> <delta>; 0: an EPS track
    int plugRows = 0;
    int plugRow = 0;
    int plugColour[16] = {};   // each row's area (launchkey palette: 1 white 4 yellow 5 green ...)
    bool plugCell[24] = {};    // the encoders that have a parameter
    int mixPage = 0;           // kLcxMixer index
    bool shift = false;
    bool cmdOpen = false;      // a command page is open
    // TRACK MODE with a track's settings open (Shift + pad): only the encoders in use lit (bit
    // r * 8 + e; Peter 2026-12-23), set by the host; 0 the mixer's rows
    unsigned settingRings = 0;
    // EDIT: the cells that do something now (bit r * 8 + e), set by the host: FX EDIT only as
    // many as the effect has parameters, FX TRACK by its effect's type (Peter 2026-12-23)
    unsigned liveCells = 0xFFFFFFu;
    // TRACK MODE: the effects page (Shift + DAW MIXER, also from EDIT; again: closed; Peter
    // 2026-12-23): 1 FX 1 (row 1) / FX 2 (row 2) and their TYPE PRESET RETURN BYPASS (row 3),
    // 2 FX MORE (their parameters 9-20), 3 INSERT 1 / INSERT 2 of the selected track (row 3: OVERDRIVE, the two types, as they
    // sound); Page down / up between them. Each row in its
    // colour, the same as SEND 1 / SEND 2 / INSERT 1 / INSERT 2 on the mixer pages. 0 closed.
    int efx = 0;
    unsigned efxRings = 0;     // its encoders that do something (bit r * 8 + e), set by the host
    // KEYS (EDIT, pad 16; Peter 2026-12-23): pads 1-15 play the chromatic scale from C3 + 12 * keysOct
    // on the selected track (press = note on, release = off), Page up/down the octave
    bool keys = false;
    int keysOct = 0;
    unsigned keysDown = 0;     // the pads held (their LEDs lit)
    // the button of the mode one is in held (DAW MIXER in TRACK, DAW CONTROL in EDIT; Peter
    // 2026-12-23): the 16 pads play notes from C3 + 12 * keysOct (TRACK: the browser's choice in
    // the preview slot, or the track), Page up/down the octave
    bool holdKeys = false;
    // their colours, set by the host from the track's ROOT / SCALE: pads playing a root, pads
    // playing a black key
    unsigned keysRoot = 1u | 1u << 12, keysBlack = 0x54Au | 0x54Au << 12;
    static constexpr int kKeysPad = 15;
    bool faderEdit = false;    // faders = R1 parameters in EDIT (pickup confirmed)
    Status status;             // eps~ keeps it up to date
    // What the macros remember (eps~ uses them, eps_lcx.inc): the filter mod source
    // (a source of the EPS, 3 = ENV2: the filters' ENV2 amounts), the LFO's and ENV1's
    // destination (0 PITCH 1 FILTER 2 AMP 3 PAN 4 LOOP), the ENV levels shown in R3
    // (0 HARD 1 SOFT 2 BOTH), the patch whose layers INST shows (0 00, 1 0*, 2 *0, 3 **).
    int fmSrc = 3, lfoDest = 0, envDest = 0, envView = 0, patchView = 0;

    // Device setup: DAW mode on, the three rows relative, the mode (Mixer / Control).
    static Bytes dawOn();
    static std::vector<Bytes> relativeRows();
    static Bytes deviceMode(Mode m);
    static Bytes led(int index, int r, int g, int b);           // 0..127 each
    static Bytes layout(int target, int config);                  // display arrangement
    static Bytes text(int target, int field, const std::string &s);
    static constexpr int kStationary = 53, kOverlay = 54;
    // The device's own display of a control while it moves: targets 5-12 faders, 13-36 the
    // encoders (row by row); arrangement 2 (title, name, value), shown on change and touch.
    static constexpr int kFaderTarget = 5, kEncoderTarget = 13, kControlShow = 0x62;
    // config bits (firmware 1.2, handler 0x08023468): 0-4 the arrangement, 6 and 5 "show the
    // control's display by itself on a change" (two event kinds, read at 0x0801B066). Arrangement
    // 0 leaves those bits as they were. kControlQuiet: arrangement 2, never shown by itself
    static constexpr int kControlQuiet = 0x02;
    static constexpr double kRowResendMs = 150.0;

    std::vector<Bytes> start();            // all a fresh device needs
    // One MIDI message from the device (status, data1, data2) at nowMs.
    Out input(int status, int d1, int d2, double nowMs);
    // Called regularly: sends the rows again after a mode report.
    std::vector<Bytes> poll(double nowMs);

    const LcxMenu &current() const { return kLcxMenus[menu]; }
    const LcxCell &cell(int row, int enc) const { return kLcxMenus[menu].cell[row][enc]; }
    static int findMenu(const char *id);   // -1 = none
    int padMenu(int pad) const;            // EDIT: the menu a pad opens (-1 none)
    static int firstEnvPad();              // the pad of ENV1 (ENV2, ENV3 follow)
    int group() const { return track / 8; }
    // LED colours of the 16 pads and the 24 encoder rings, RGB 0..127
    struct Rgb { int r, g, b; };
    // the effects' colours (the effects page, SEND 1 / 2, INSERT 1 / 2)
    static constexpr Rgb kFx1Col = {0, 110, 127}, kFx2Col = {127, 0, 110};
    static constexpr Rgb kIns1Col = {127, 80, 0}, kIns2Col = {40, 127, 0};
    void colours(const Status &st, Rgb pads[16], Rgb rings[24]) const;
    std::vector<Bytes> ledBytes(const Status &st) const;

private:
    double resendAt_ = -1.0;
    double now_ = 0.0;                 // the time of the last input
    int lastPad_ = -1;
    bool efxHeld_ = false;     // Shift + DAW MIXER down: its release is not the end of a hold
    Out modeChange(Mode m);
    Out pad(int i, bool down);
    Out button(int cc, bool down);
    Out encoder(int row, int enc, int delta);
    void openMenu(int m, Out &o);
};

} // namespace eps
