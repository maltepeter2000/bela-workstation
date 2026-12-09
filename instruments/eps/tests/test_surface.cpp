// The Launchkey surface of eps~ (engine/eps_surface.h): pages, pads, colours.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "../pd/engine/eps_surface.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

using eps::Surface;

static bool has(const Surface::Actions& a, const std::string& m) {
    for (const auto& s : a) if (s == m) return true;
    return false;
}

static int page(const char* id) {
    for (int i = 0; i < eps::kPageCount; ++i)
        if (std::string(eps::kPages[i].id) == id) return i;
    return -1;
}

int main() {
    // the CC pages of the controller layer
    int pg = 0, enc = 0;
    CHECK(Surface::ccPage(20, pg, enc) && pg == 0 && enc == 0);
    CHECK(Surface::ccPage(33, pg, enc) && pg == 1 && enc == 4);      // 32 is left out
    CHECK(!Surface::ccPage(32, pg, enc) && !Surface::ccPage(64, pg, enc) && !Surface::ccPage(120, pg, enc));
    CHECK(Surface::ccOf(1, 4) == 33 && Surface::ccOf(10, 3) == 119 && Surface::ccOf(10, 4) == -1);

    Surface S;
    S.full = false;                        // dimmed / bright, as before
    Surface::Status st;
    bool changed = false;
    // PLAY (TRACK MODE): CC page 1 = T1 TRACK, page 2 = P1, page 3 = P2, the others nothing
    CHECK(S.encoder(21, changed) == 1 && !changed && S.page == page("T1"));   // T1 cell 2: PAN
    CHECK(S.encoder(Surface::ccOf(0, 6), changed) == 6);               // T1 cell 7: FX3 SEND
    CHECK(S.encoder(Surface::ccOf(0, 7), changed) == 7);               // T1 cell 8: OUTPUT
    CHECK(S.encoder(29, changed) == 1 && changed && S.page == page("P1"));
    CHECK(S.encoder(Surface::ccOf(2, 4), changed) == 4 && changed && S.page == page("P2"));   // FX MIX
    CHECK(S.encoder(Surface::ccOf(2, 5), changed) == -1);              // P2 cell 6 is empty
    CHECK(S.encoder(Surface::ccOf(3, 0), changed) == -1 && S.page == page("P2"));
    // pads in PLAY
    CHECK(has(S.pad(36, true, 0, st), "nav step 1"));
    CHECK(has(S.pad(47, true, 0, st), "cycle patch -1"));
    CHECK(has(S.pad(38, true, 0, st), "@ask INIT"));
    CHECK(has(S.pad(38, true, 500, st), "init"));
    CHECK(has(S.pad(38, true, 3000, st), "@ask INIT"));                 // too late: asks again
    // SAVE TO?: navigate, SAVE again saves; another pad cancels
    CHECK(has(S.pad(46, true, 5000, st), "@saveto") && S.saveTo);
    CHECK(has(S.pad(36, true, 5100, st), "nav step 1") && S.saveTo);
    CHECK(has(S.pad(46, true, 5200, st), "save") && !S.saveTo);
    S.pad(46, true, 5300, st);
    CHECK(has(S.pad(39, true, 5400, st), "@cancel") && !S.saveTo);
    // SEL + OPEN: DELETE?, SEL: yes, another pad: no
    S.pad(48, true, 5500, st);
    CHECK(has(S.pad(42, true, 5600, st), "@delask") && S.delAsk);
    S.pad(48, false, 5700, st);
    CHECK(has(S.pad(48, true, 5800, st), "delete") && !S.delAsk);
    S.pad(48, false, 5850, st);
    S.pad(48, true, 5900, st);
    S.pad(42, true, 5950, st);
    S.pad(48, false, 5960, st);
    CHECK(has(S.pad(36, true, 5970, st), "@cancel") && !S.delAsk);
    // the folders: DIR steps, OPEN, UP
    CHECK(has(S.pad(44, true, 6100, st), "nav step -1") && S.pad(40, true, 6150, st).empty());
    CHECK(has(S.pad(37, true, 6160, st), "inststep 1") && has(S.pad(45, true, 6170, st), "inststep -1"));
    CHECK(has(S.pad(42, true, 6200, st), "nav open") && has(S.pad(50, true, 6300, st), "nav up"));
    int col[16];
    S.padColours(st, 9000, col);
    CHECK(col[15] == 7 && col[0] == 22 && col[1] == 19 && col[4] == 16 && col[3] == 25);   // MODE blue, > <, TRK, PAT
    CHECK(col[6] == 21 && col[14] == 16 && col[5] == 18);     // a patch shown, at the top; SMPL
    st.navDir = true;
    st.navTop = false;
    S.padColours(st, 9000, col);
    CHECK(col[6] == 5 && col[14] == 20);
    st.navDir = false;
    st.navTop = true;
    // SEL tapped twice does nothing any more
    S.pad(48, true, 9500, st);
    S.pad(48, false, 9600, st);
    CHECK(S.pad(48, true, 9700, st).empty() && S.mode == Surface::Play);
    // MODE (51): EDIT at HOME, SEL let go after the switch
    CHECK(has(S.pad(51, true, 10000, st), "@mode") && S.mode == Surface::Edit && S.page == page("E0"));
    S.pad(48, false, 10300, st);           // SEL (pad 48 in PLAY) let go, though pad 48 is FX EDIT in EDIT
    CHECK(!S.selHeld);
    CHECK(S.encoder(20, changed) == 0 && S.encoder(21, changed) == -1);   // HOME: encoder 1 the WS
    // areas: FILTER, again: FILTER MOD, again: HOME; INST (one page): again HOME
    CHECK(has(S.pad(40, true, 11000, st), "@page") && S.page == page("E9"));
    CHECK(S.pad(40, true, 11100, st).size() && S.page == page("E10"));
    S.pad(40, true, 11200, st);
    CHECK(S.page == page("E0"));
    S.pad(36, true, 11300, st);
    CHECK(S.page == page("E1"));
    S.pad(36, true, 11350, st);
    CHECK(S.page == page("E1T"));
    // CMD from TRACK: INST's commands, INST flashes; INST again: its first page
    CHECK(has(S.pad(49, true, 11360, st), "@cmdarea 0") && S.page == page("E19"));
    S.padColours(st, 11365, col);
    CHECK(col[0] == 1 + 32 && col[13] == 1);
    S.pad(36, true, 11400, st);
    CHECK(S.page == page("E1"));
    S.pad(40, true, 11500, st);
    // encoders in EDIT: cell n whatever CC page
    CHECK(S.encoder(20, changed) == 0 && S.encoder(29, changed) == 1 && S.fwPage == 1 && S.page == page("E9"));
    CHECK(S.encoder(119, changed) == 3);   // page 11, encoder 4
    // ENV1 ENV2 ENV3: select and page through; L>: the next layer; SEL is gone in EDIT
    st.env = 2;
    CHECK(has(S.pad(43, true, 12000, st), "sel env 1") && S.page == page("E15"));
    st.env = 0;
    CHECK(S.pad(43, true, 12100, st).size() && S.page == page("E16"));
    S.pad(43, true, 12150, st);
    CHECK(S.page == page("E17"));
    S.pad(43, true, 12200, st);
    CHECK(S.page == page("E0"));
    CHECK(has(S.pad(45, true, 12300, st), "sel env 3") && S.page == page("E15"));
    st.env = 2;
    S.padColours(st, 12350, col);
    CHECK(col[7] == 28 && col[8] == 28 && col[9] == 12 && col[10] == 20);   // ENV3 bright, L> yellow
    CHECK(has(S.pad(46, true, 12400, st), "sel layerstep 1") && S.page == page("E15"));
    CHECK(S.pad(44, true, 12500, st).size() && !S.selHeld);                // ENV2, not SEL
    // SMPL: the page and INTO LAYER? at once, then NEW SAMPLE?, then the level display, then record
    CHECK(has(S.pad(50, true, 13000, st), "rec level 1") && S.page == page("E18") && S.smplAsk == 1);
    st.rec = 1;
    CHECK(has(S.pad(50, true, 13110, st), "@smplask") && S.smplAsk == 2);
    CHECK(has(S.pad(50, true, 13120, st), "@smplset") && S.smplAsk == 3);
    S.meterHold = true;                    // a setting turned: shown until SMPL
    CHECK(has(S.pad(50, true, 13130, st), "rec start") && S.smplAsk == 0 && !S.meterHold);
    CHECK(has(S.pad(50, true, 13135, st), "@smplask") && S.smplAsk == 1);   // level, no answers: ask
    CHECK(has(S.pad(40, true, 13160, st), "@smplcancel") && S.smplAsk == 0 && S.page == page("E18"));   // another pad
    st.rec = 3;
    CHECK(has(S.pad(50, true, 13200, st), "rec stop"));
    CHECK(has(S.pad(40, true, 13210, st), "rec cancel"));
    st.rec = 4;                            // ROOT KEY?: SMPL is C3
    CHECK(has(S.pad(50, true, 13220, st), "rec root 60"));
    st.rec = 1;
    CHECK(has(S.pad(36, true, 13300, st), "rec level 0") && S.page == page("E1"));   // leaving SAMPLE
    st.rec = 0;
    // the effect: no ROM / OS, FX and FX EDIT dark and do nothing
    S.padColours(st, 13350, col);
    CHECK(col[11] == 16 && col[12] == 16);
    CHECK(S.pad(47, true, 13360, st).empty() && S.pad(48, true, 13370, st).empty() && S.page == page("E1"));
    st.fxSystem = true;
    // FX: the type page, again: the next type
    CHECK(has(S.pad(47, true, 13400, st), "fxtype show") && S.page == page("E21"));
    CHECK(has(S.pad(47, true, 13410, st), "fxtype step") && S.page == page("E21"));
    S.padColours(st, 13420, col);
    CHECK(col[11] == 5 && col[12] == 16);                 // no effect loaded: FX EDIT dark
    // FX EDIT without an effect: nothing; with one: its pages, then HOME
    CHECK(S.pad(48, true, 13430, st).empty() && S.page == page("E21"));
    st.fxPages = 2;
    CHECK(has(S.pad(48, true, 13450, st), "fxpage 0") && S.page == page("E20"));
    CHECK(has(S.pad(48, true, 13460, st), "fxpage 1") && S.page == page("E20"));
    st.fxPage = 1;
    CHECK(has(S.pad(48, true, 13465, st), "@page") && S.page == page("E0"));
    // CMD after FX / FX EDIT: FX CMD, FX EDIT flashes
    CHECK(has(S.pad(49, true, 13470, st), "@fxcmd") && S.page == page("E22"));
    S.padColours(st, 13475, col);
    CHECK(col[12] == 5 + 32 && col[13] == 1);
    // FX CMD: CMD twice runs the command chosen
    S.fxCmd = 3;
    CHECK(has(S.pad(49, true, 13480, st), "@fxask"));
    CHECK(has(S.pad(49, true, 13490, st), "fxsave"));
    S.fxCmd = 0;
    S.pad(49, true, 13500, st);
    CHECK(has(S.pad(49, true, 13510, st), "fxload"));
    CHECK(has(S.pad(49, true, 16000, st), "@fxask"));                     // too late: asks again
    st.fxPages = 0;
    st.fxPage = 0;
    st.fxSystem = false;
    // CMD: the page, then twice: run; a result: CMD keeps it
    S.pad(36, true, 16900, st);
    S.padColours(st, 16900, col);
    CHECK(col[0] == 1 && col[1] == 20 && col[2] == 22);   // INST shown: bright, the others dimmed
    CHECK(has(S.pad(49, true, 17000, st), "@cmdarea 0") && S.page == page("E19"));
    CHECK(has(S.pad(49, true, 17100, st), "@cmdask"));
    CHECK(has(S.pad(49, true, 17200, st), "cmd do"));
    st.cmd = 3;
    S.padColours(st, 17250, col);
    CHECK(col[13] == 5 && col[15] == 8);                  // CMD green: keep, MODE purple
    CHECK(has(S.pad(49, true, 17300, st), "cmd keep"));
    st.cmd = 0;
    // FILTER, PITCH, ENV have no commands: CMD dark and nothing; AMP: its own
    S.pad(40, true, 17400, st);
    S.padColours(st, 17410, col);
    CHECK(col[13] == 16 && S.pad(49, true, 17420, st).empty());
    S.pad(41, true, 17500, st);
    CHECK(has(S.pad(49, true, 17510, st), "@cmdarea 5"));
    // PLAY again: the page played last
    CHECK(has(S.pad(51, true, 18000, st), "@mode") && S.mode == Surface::Play && S.page == page("P2"));
    S.padColours(st, 18200, col);
    CHECK(col[0] == 22 && col[5] == 18 && col[12] == 17);
    CHECK(has(S.pad(41, true, 18400, st), "rec level 1") && S.page == page("E18"));   // SMPL from PLAY

    // every area has a page, the SAMPLE and COMMAND pages are where the pads go
    CHECK(eps::kPages[eps::kAreas[eps::kAreaSample].first].area == eps::kAreaSample);
    CHECK(std::string(eps::kPages[eps::kAreas[eps::kAreaCommand].first].id) == "E19");

    // full brightness (the default): no dimmed pads, the area shown pulses
    {
        Surface F;
        Surface::Status fs;
        int c[16];
        F.pad(51, true, 1000, fs);                  // EDIT, HOME
        F.pad(40, true, 1100, fs);                  // FILTER
        F.padColours(fs, 1200, c);
        CHECK(c[4] == 10 + 64 && c[0] == 1 && c[10] == 4 && c[15] == 8 && c[11] == 16);
    }
    std::printf("test_surface: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
