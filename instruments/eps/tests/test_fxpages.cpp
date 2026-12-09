// The FX track's pages of the effect parameters and the bus functions (engine/eps_fxpages.h).
#include "../pd/engine/eps_fxpages.h"
#include "../pd/engine/eps_fxcat.h"
#include <cstdio>
#include <set>
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static std::vector<std::string> split(const char* s) {
    std::vector<std::string> v; std::string cur;
    for (const char* p = s; ; ++p) {
        if (*p == ';' || !*p) { size_t a = cur.find_first_not_of(' '); if (a != std::string::npos) v.push_back(cur.substr(a)); cur.clear(); if (!*p) break; }
        else cur += *p;
    }
    return v;
}
static std::string groups(const char* list) {
    auto n = split(list);
    std::vector<bool> var(n.size(), false);
    if (!n.empty() && n[0] == "VAR") var[0] = true;
    std::string out;
    for (auto& p : eps::fxPages(n, var)) out += p.title + "|";
    return out;
}
static void bus(const char* legend, const char* b1, const char* b2) {
    std::string a, b;
    eps::fxBusSplit(legend, a, b);
    CHECK(a == b1);
    CHECK(b == b2);
    if (a != b1 || b != b2) std::printf("  %s -> [%s] [%s]\n", legend, a.c_str(), b.c_str());
}
int main() {
    // CHORUS+REVERB (ROM): mixes first, the reverb, the chorus, its modulation last
    const char* cr = "VAR; BUS1 REV AFTER CHOR; BUS2 REVERB MIX; REVERB DECAY TIME; LOW FREQ DECAY; DIFFUSION; HI FREQ DAMPING; "
                     "HI FREQ BANDWIDTH; REVERB DETUNE RATE; REVERB DETUNE AMT; EARLY RFLECTION LEV; CHORUS RATE; CHORUS AMT; "
                     "CHORUS MIX; CHORUS FEEDBACK; CHO MIX MOD; CHO MIX MOD 2";
    std::string g = groups(cr);
    std::printf("CHORUS+REVERB: %s\n", g.c_str());
    CHECK(g == "MIX|REVERB|CHORUS|MOD|");
    {
        auto n = split(cr);
        std::vector<bool> var(n.size(), false); var[0] = true;
        auto p = eps::fxPages(n, var);
        CHECK(p[0].cell[0] == 0 && p[0].cell[1] == 1 && p[0].cell[2] == 2 && p[0].cell[3] == 13);   // VAR, the mixes
        CHECK(p[0].cell[4] == -1);
        CHECK(p[1].cell[0] == 3);                     // REVERB DECAY TIME
        CHECK(p[2].cell[0] == 11 && p[2].cell[2] == 14);   // CHORUS RATE AMT FEEDBACK
        std::set<int> all;
        for (auto& q : p) for (int c : q.cell) if (c >= 0) CHECK(all.insert(c).second);
        CHECK(all.size() == n.size());                // each once
    }
    g = groups("VAR; BUS1 DELAY MIX; BUS1 FEEDBACK; BS1 TIME L; BS1 R; BUS2 DELAY MIX; BUS2 FEEDBACK; BS2 TIME L; BS2 R");
    std::printf("LONG DELAY: %s\n", g.c_str());
    CHECK(g == "MIX|BUS 1|BUS 2|");
    g = groups("VAR; BUS1 REV AFTER DIST; BUS2 REVERB MIX; REVERB DECAY TIME; REVERB DAMPING; COMPRESSOR THRESHLD; DIST GAIN IN; "
               "DIST OUT; WAH CENTER; WAH RANGE; SYSTEM FEEDBACK; RANGE MOD; RANGE MOD 2");
    std::printf("WAH+DIST+REV: %s\n", g.c_str());
    CHECK(g == "MIX|REVERB|COMP|DIST|WAH|MOD|");
    g = groups("VAR; \"A\"DRY  VOL; \"A\"DRY PAN; \"A\"TAP1 VOL; \"A\"TAP1 PAN; \"A\" TAP1 DELAY; \"A\" LFO RATE; \"A\" TAP1 LFO DEPTH; "
               "\"A\" TAP1 FEEDBACK; \"A\"TAP2 VOL; \"B\"DRY VOL; \"B\"REV VOL; SRC");
    std::printf("PARALLEFX: %s\n", g.c_str());
    CHECK(g == "MIX|A|A 2|B|MOD|");
    g = groups("VAR; FILTER FREQ; FILTER REZ; ATTACK TIME; DECAY TIME; SUSTAIN LEVEL; RELEASE TIME; FILT LEVEL; FILT PAN");
    std::printf("RESON: %s\n", g.c_str());
    CHECK(g == "MIX|FILTER|");
    // an instrument's own effect (older names: ECHO, CH ..., HF BW, DEFINITION)
    g = groups("VAR; REVERB MIX; ECHO SEND; ECHO REGEN; ECHOTIME L; ECHOTIME R; CH RATE; CH REGEN; CH DRY LEV; CH PAN; "
               "CH WET LEV; CH DELAY; HF BW; DEFINITION; DECAY TIME; PREDELAY TIME; HF DAMPING; DIFFUSION");
    std::printf("DDL+CHOR+REV (instrument): %s\n", g.c_str());
    CHECK(g == "MIX|DELAY|CHORUS|REVERB|");
    // the bus functions of every legend in the table
    bus("1 CHO>REV 2 REV", "CHO>REV", "REV");
    bus("1+2 HALL", "HALL", "HALL");
    bus("1 HALL 2 ROOM X", "HALL", "ROOM");
    bus("1 CHO>REV 2 REV D DDL", "CHO>REV", "REV");
    bus("1 DST", "DST", "-");
    bus("1 2 3 4 OWN", "OWN", "OWN");
    bus("CHO CHO REV REV X", "CHO", "CHO");
    bus("CHO DST DST DST", "CHO", "DST");
    bus("4 CHO", "CHO", "CHO");
    bus("RESONATOR", "RESON", "RESON");
    bus("1 GRAIN X", "GRAIN", "-");
    bus("1+2 REV 44K X", "REV 44K", "REV 44K");
    bus("", "?", "?");
    size_t n = 0;
    const eps::FxCatEntry* t = eps::fxCatTable(n);
    for (size_t i = 0; i < n; ++i) {
        std::string a, b;
        eps::fxBusSplit(t[i].buses, a, b);
        CHECK(a != "?" && b != "?" && !a.empty() && !b.empty());
    }
    std::printf("test_fxpages: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
