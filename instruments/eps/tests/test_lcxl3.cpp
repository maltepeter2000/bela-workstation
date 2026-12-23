// test_lcxl3 — the Launch Control XL 3 surface (engine/eps_lcxl3): MIDI from the device in,
// messages for eps~ and device MIDI out, as Peter's layout of 2026-12-21 says.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../pd/engine/eps_lcxl3.h"

using eps::Lcx3;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static std::string acts(const Lcx3::Out &o) {
    std::string s;
    for (auto &a : o.acts) s += (s.empty() ? "" : "|") + a;
    return s;
}
static Lcx3::Out cc(Lcx3 &L, int ch, int n, int v, double t = 0) { return L.input(0xB0 | (ch - 1), n, v, t); }
static Lcx3::Out press(Lcx3 &L, int n) { auto o = cc(L, 1, n, 127); cc(L, 1, n, 0); return o; }
static Lcx3::Out pad(Lcx3 &L, int i) { return press(L, 37 + i); }       // i 0-15
static void shift(Lcx3 &L, bool on) { cc(L, 7, 63, on ? 127 : 0); }
static Lcx3::Out turn(Lcx3 &L, int row, int enc, int d) { return cc(L, 16, 77 + row * 8 + enc, 64 + d); }

int main() {
    Lcx3 L;
    // setup and the row re-send after a mode report
    auto st = L.start();
    CHECK(st.size() == 5 && st[0] == Lcx3::Bytes({0x9F, 0x0C, 0x7F}) && st[2] == Lcx3::Bytes({0xB6, 0x45, 0x7F}));
    CHECK(acts(cc(L, 7, 30, 2, 1000)) == "@mode");
    CHECK(L.mode == Lcx3::Edit);
    CHECK(L.poll(1100).empty());
    CHECK(L.poll(1151).size() == 3);
    CHECK(L.poll(1300).empty());
    CHECK(acts(cc(L, 7, 30, 6)) == "@dawlost");

    // TRACK MODE
    cc(L, 7, 30, 1);
    CHECK(L.mode == Lcx3::Track);
    CHECK(acts(pad(L, 11)) == "@track 11" && L.track == 11 && L.group() == 1);
    CHECK(acts(turn(L, 0, 2, 3)) == "@mix 0 10 3");
    CHECK(acts(cc(L, 16, 5, 99)) == "@vol 8 99");
    CHECK(acts(press(L, 107)) == "@mixpage" && L.mixPage == 1);
    CHECK(acts(press(L, 106)) == "@mixpage" && L.mixPage == 0);
    CHECK(acts(press(L, 106)).empty());                       // no wrap
    shift(L, true);
    CHECK(acts(press(L, 106)) == "@patchsel -1");
    CHECK(acts(pad(L, 3)) == "@tracksettings 3" && L.track == 11);
    CHECK(acts(press(L, 116)) == "@up");
    CHECK(acts(press(L, 118)) == "@trkcmd");
    shift(L, false);
    CHECK(acts(press(L, 116)) == "@open");
    CHECK(acts(press(L, 102)) == "@browse 1");
    CHECK(acts(press(L, 118)) == "@save");

    // EDIT: the menus of the pads
    cc(L, 7, 30, 2);
    const char *want[16] = {"PS", "INST", "LAYER", "WAVE", "PITCH", "FILTER", "AMP", "LFO", "ENV", "ENV", "ENV", "FX", "FXEDIT", "MOD", "", ""};
    for (int i = 0; i < 16; i++) {
        const int m = L.padMenu(i);
        CHECK(want[i][0] ? m >= 0 && !std::strcmp(eps::kLcxMenus[m].id, want[i]) : m < 0);
    }
    L.instType = Lcx3::Transwave;
    CHECK(!std::strcmp(eps::kLcxMenus[L.padMenu(0)].id, "PT"));
    L.instType = Lcx3::Standard;

    CHECK(acts(pad(L, 5)) == "@menu" && !std::strcmp(L.current().id, "FILTER"));
    CHECK(acts(pad(L, 5)) == "@legend 1");
    CHECK(acts(pad(L, 5)) == "@legend 2");
    CHECK(acts(pad(L, 5)) == "@legend 3");
    CHECK(acts(pad(L, 5)) == "@menu" && L.legend == 0);
    CHECK(acts(turn(L, 0, 1, -2)) == "@cell 0 1 -2");
    CHECK(!std::strcmp(L.cell(0, 1).target, "w_cut1"));
    CHECK(acts(turn(L, 1, 7, 1)).empty());                    // an empty cell
    CHECK(acts(pad(L, 9)) == "@env 1|@menu" && L.env == 1);   // ENV2
    CHECK(acts(pad(L, 10)) == "@env 2|@menu");                // ENV3: same menu, the new envelope shown
    CHECK(acts(pad(L, 0)) == "@menu" && !std::strcmp(L.current().id, "PS"));
    CHECK(!std::strcmp(L.cell(0, 2).target, "env3type") && L.cell(0, 2).kind == 'm');
    CHECK(acts(cc(L, 16, 6, 50)) == "@vol 9 50");             // faders: volume until pickup is confirmed
    L.faderEdit = true;
    CHECK(acts(cc(L, 16, 6, 50)) == "@fader 1 50");
    L.faderEdit = false;
    CHECK(acts(press(L, 102)) == "@trackstep 1");                 // the host moves the track (and to FX 1 / 2)
    L.fxTrack = 0;                                                // on an effect track: pads 11 / 12 only
    CHECK(L.padMenu(11) == Lcx3::findMenu("FXTRK") && L.padMenu(12) == Lcx3::findMenu("FXEDIT") && L.padMenu(0) < 0);
    L.fxTrack = -1;
    CHECK(acts(press(L, 118)) == "@sample");
    {
        auto o = cc(L, 1, 116, 127);
        CHECK(acts(o) == "@trigger 1");
        CHECK(acts(cc(L, 1, 116, 0)) == "@trigger 0");
    }
    shift(L, true);
    CHECK(acts(press(L, 107)) == "@layer 1");
    CHECK(acts(press(L, 103)) == "@ws -1");
    CHECK(acts(press(L, 118)) == "@recopt");

    // the command flow: Shift + WAVE
    CHECK(acts(pad(L, 3)) == "@menu|@cmd open WAVE" && L.cmdOpen);
    shift(L, false);
    CHECK(acts(turn(L, 0, 0, 1)) == "@cmd pick 1");
    CHECK(acts(turn(L, 1, 3, -1)) == "@cmd arg 1 3 -1");
    CHECK(acts(press(L, 107)) == "@cmd group 1");
    CHECK(acts(press(L, 116)) == "@cmd run");
    L.status.cmd = 2;                                         // NEW plays
    CHECK(acts(press(L, 103)) == "@cmd old");
    CHECK(acts(press(L, 102)) == "@cmd new");
    CHECK(acts(press(L, 116)) == "@cmd keep");
    L.status.cmd = 0;
    shift(L, true);
    CHECK(acts(press(L, 116)) == "@cmd cancel" && !L.cmdOpen);
    CHECK(acts(pad(L, 4)) == "@menu|@cmd open PITCH");
    shift(L, false);
    CHECK(acts(pad(L, 6)) == "@cmd cancel|@menu" && !L.cmdOpen && !std::strcmp(L.current().id, "AMP"));
    shift(L, true);
    pad(L, 1);
    shift(L, false);
    CHECK(L.cmdOpen);
    CHECK(acts(cc(L, 7, 30, 1)) == "@cmd cancel|@mode" && !L.cmdOpen);   // DAW Mixer leaves
    {   // the DAW CONTROL / DAW MIXER buttons alone (Solo/Arm 65, Mute/Select 66): EDIT / TRACK
        auto o = press(L, 65);
        CHECK(acts(o) == "@mode" && L.mode == Lcx3::Edit && o.midi.size() == 1 && o.midi[0] == Lcx3::Bytes({0xB6, 30, 2}));
        o = press(L, 66);
        CHECK(acts(o) == "@mode" && L.mode == Lcx3::Track && o.midi.size() == 1 && o.midi[0] == Lcx3::Bytes({0xB6, 30, 1}));
        CHECK(acts(cc(L, 1, 66, 127)) == "@hold 1" && L.holdKeys);   // already TRACK: held, the pads play notes
        CHECK(acts(L.input(0xB0, 37, 127, 0)) == "@hnote 0 1");
        CHECK(acts(L.input(0xB0, 37, 0, 0)) == "@hnote 0 0");
        CHECK(acts(L.input(0xB0, 66, 0, 0)) == "@hold 0" && !L.holdKeys);
        CHECK(acts(cc(L, 7, 30, 1)) == "");             // the device's report of it: nothing
        // the effects page: DAW MIXER closes it, DAW CONTROL closes it into EDIT (Peter 2026-12-23)
        L.efx = 2;
        CHECK(acts(press(L, 66)) == "@efx" && L.efx == 0 && L.mode == Lcx3::Track);
        L.efx = 1;
        o = press(L, 65);
        CHECK(acts(o) == "@mode|@efx" && L.efx == 0 && L.mode == Lcx3::Edit);
        press(L, 66);
        CHECK(L.mode == Lcx3::Track);
    }

    // LEDs: one SysEx per pad and ring
    Lcx3::Status s;
    auto leds = L.ledBytes(s);
    CHECK(leds.size() == 40 && leds[0].size() == 13 && leds[0][7] == 0x53 && leds[0][8] == 37);
    cc(L, 7, 30, 2);
    pad(L, 1);                                                // INST: R3 E3-E8 empty: dark rings
    Lcx3::Rgb p[16], r[24];
    L.colours(s, p, r);
    CHECK(r[16].r + r[16].g + r[16].b > 0 && r[18].r + r[18].g + r[18].b == 0);
    CHECK(p[14].r + p[14].g + p[14].b == 0);                  // pads 15, 16 free
    {   // TRACK MODE, a track's settings open: only the encoders in use lit
        Lcx3 T = L;
        T.mode = Lcx3::Track;
        T.settingRings = 0xFFu | 3u << 8 | 1u << 16;
        T.colours(s, p, r);
        CHECK(r[7].r > 0 && r[9].g > 0 && r[10].g == 0 && r[16].b > 0 && r[17].b == 0);
    }
    {   // the effects page: its rows in the effects' colours, only the encoders in use
        Lcx3 X = L;
        X.mode = Lcx3::Track;
        X.efx = 1;
        X.efxRings = 0xFFu | 1u << 8;
        X.colours(s, p, r);
        CHECK(r[0].b == Lcx3::kFx1Col.b && r[8].r == Lcx3::kFx2Col.r && r[9].r + r[9].g + r[9].b == 0);
    }
    {   // EDIT: pad 16 (KEYS) lit; cells without a function now (liveCells) dark
        Lcx3 E = L;
        E.liveCells = 0xFFFFFFu & ~1u;
        E.colours(s, p, r);
        CHECK(p[15].r > 0 && r[0].r + r[0].g + r[0].b == 0 && r[1].r + r[1].g + r[1].b > 0);
    }

    // display
    auto t = Lcx3::text(Lcx3::kOverlay, 1, "CUT 1");
    CHECK(t.size() == 6 + 3 + 5 + 1 && t[6] == 0x06 && t[7] == 54 && t.back() == 0xF7);

    std::printf(fails ? "test_lcxl3: %d failed\n" : "test_lcxl3: ok\n", fails);
    return fails ? 1 : 0;
}
