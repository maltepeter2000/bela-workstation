// eps_fxpages — the parameters of an EPS-16 PLUS effect in pages of eight, grouped by what they
// belong to, as the FX track of epsp shows them (and the editor and FX EDIT): first MIX (the
// variation, the mixes and levels of the buses, BUS 1, the input gain), then the parts of the
// effect in the order they first appear (REVERB, CHORUS, DELAY, DIST ...), the PARALLEFX
// effects by their sections "A" .. "D", MOD (the modulation sources and amounts) last. The
// EPS keeps them in one long list; the names tell where each belongs (checked with the ROM
// effects and the Waveboy disks). A group longer than eight goes on over more pages.
#pragma once

#include <string>
#include <vector>

namespace eps {

struct FxPage {
    std::string title;           // MIX, REVERB, CHORUS 2 (the second page of CHORUS), A ...
    int cell[8];                 // indices into the parameters, -1 = empty
};

// The group of a parameter name (upper case, as the effect says it).
inline std::string fxParamGroup(const std::string& name, bool variation) {
    if (variation) return "MIX";
    auto has = [&](const char* s) { return name.find(s) != std::string::npos; };
    auto starts = [&](const char* s) { return name.compare(0, std::char_traits<char>::length(s), s) == 0; };
    // PARALLEFX & co: "A"DRY VOL, "C"DDL FEEDBACK ... one section each
    if (name.size() >= 3 && name[0] == '"' && name[2] == '"' && name[1] >= 'A' && name[1] <= 'D')
        return std::string(1, name[1]);
    auto ends = [&](const char* s) {
        const size_t n = std::char_traits<char>::length(s);
        return name.size() >= n && name.compare(name.size() - n, n, s) == 0;
    };
    if (has("MOD") || name == "SRC") return "MOD";
    if (has("SUSTAIN")) return "FILTER";
    if (has("MIX") || has("REV AFTER") || starts("BUS 1") || starts("X-BUS1") || has("DRY VOL") ||
        has("OUTPUT LEVEL") || has("SYSTEM FEEDBACK") || has(" VOL") || has("LEVEL") || has("FILT PAN") || has("TO CHOR") || has("TO REV"))
        return "MIX";
    if (has("ECHO")) return "DELAY";                         // the older effects: ECHO SEND, ECHO REGEN ..
    if (starts("CH ")) return "CHORUS";                      // CH RATE, CH WET LEV, CH DELAY ..
    if (starts("HF ") || has("DEFINITION")) return "REVERB";
    if (starts("BUS1 ") || starts("BS1 ")) return "BUS 1";    // LONG DELAY: per bus
    if (starts("BUS2 ") || starts("BS2 ")) return "BUS 2";
    if (has("COMP") || has("GATE")) return "COMP";
    if (has("WAH")) return "WAH";
    if (has("ROTOR") || has("FAST-SLOW") || has("SPEAKER")) return "ROTARY";
    if (has("DIST") || has("DRIVE") || has("BITS") || has("STATION")) return "DIST";
    if (has("FLANGE")) return "FLANGE";
    if (has("PHASE ")) return "PHASER";
    if (has("CHORUS") || has("CHO")) return "CHORUS";
    if (has("PITCH") || has("SEMITONE") || has("DICER") || has("KBD") || has("SHIFT FREQ") || has("TONE BAL"))
        return "PITCH";
    if (has("GRAIN") || has("FREQ SHIFT") || has("SPREAD")) return "GRAIN";
    if (has("FM ")) return "FM";
    if (has("EQ1") || has("EQ2") || has("PRE-EQ") || has("HIGH PASS") || has("BAND LIMIT")) return "EQ";
    if (has("FILT") || has("ATTACK") || has("SUSTAIN") || has("RELEASE TIME") || has("TRIGGER") || has("SAMP+HOLD") ||
        has("ENV AMT") || has("KBOARD"))
        return "FILTER";
    if (has("DDL") || has("DELAY") || has("TIME L") || ends(" R") || has("FEEDBACK") || has("FBACK"))
        return has("PRE-DELAY") || has("PREDELAY") ? "REVERB" : "DELAY";
    if (has("REVERB") || has("DECAY") || has("DIFFUSION") || has("DAMPING") || has("BANDWIDTH") || has("DETUNE") ||
        has("RFLECTION") || has("ROOM"))
        return "REVERB";
    return "MORE";
}

// The pages: MIX first, MOD last, the others in the order of their first parameter.
inline std::vector<FxPage> fxPages(const std::vector<std::string>& names, const std::vector<bool>& variation) {
    std::vector<std::string> order;
    std::vector<std::vector<int>> members;
    auto slot = [&](const std::string& g) {
        for (size_t i = 0; i < order.size(); ++i) if (order[i] == g) return int(i);
        order.push_back(g);
        members.emplace_back();
        return int(order.size() - 1);
    };
    slot("MIX");
    bool env = false;                                  // RESON FILTER: DECAY TIME is its envelope's
    for (const std::string& nm : names) env = env || nm.find("ATTACK TIME") != std::string::npos;
    for (size_t i = 0; i < names.size(); ++i) {
        const bool v = i < variation.size() && variation[i];
        const std::string g = env && names[i] == "DECAY TIME" ? "FILTER" : fxParamGroup(names[i], v);
        members[size_t(slot(g))].push_back(int(i));
    }
    for (size_t i = 0; i < order.size(); ++i)          // MOD to the end
        if (order[i] == "MOD" && i + 1 < order.size()) {
            order.push_back(order[i]); members.push_back(members[i]);
            order.erase(order.begin() + long(i)); members.erase(members.begin() + long(i));
            break;
        }
    std::vector<FxPage> pages;
    for (size_t g = 0; g < order.size(); ++g) {
        const std::vector<int>& m = members[g];
        for (size_t a = 0; a < m.size(); a += 8) {
            FxPage p;
            p.title = order[g] + (a ? " " + std::to_string(a / 8 + 1) : "");
            for (int k = 0; k < 8; ++k) p.cell[k] = a + size_t(k) < m.size() ? m[a + size_t(k)] : -1;
            pages.push_back(p);
        }
    }
    return pages;
}

// What bus 1 and bus 2 of an effect do, from its legend in eps_fxcat.h ("1 CHO>REV 2 REV",
// "1+2 HALL", "1 HALL 2 ROOM X", "CHO DST DST DST" = buses 1-4 of the PARALLEFX effects):
// bus1 / bus2 as the FX track lists them ("-" = nothing, "?" = unknown).
inline void fxBusSplit(const std::string& legend, std::string& bus1, std::string& bus2) {
    std::vector<std::string> t;
    for (size_t a = 0; a < legend.size();) {
        while (a < legend.size() && legend[a] == ' ') ++a;
        size_t b = a;
        while (b < legend.size() && legend[b] != ' ') ++b;
        if (b > a) t.push_back(legend.substr(a, b - a));
        a = b;
    }
    bus1 = bus2 = "?";
    if (t.empty()) return;
    auto words = [&](size_t from, size_t to) {        // tokens [from, to) without the flags
        std::string s;
        for (size_t i = from; i < to && i < t.size(); ++i) {
            if (t[i] == "X" || t[i] == "D") break;    // X: the input on bus 1, D DDL: on DRY
            if (!s.empty()) s += " ";
            s += t[i];
        }
        return s.empty() ? std::string("-") : s;
    };
    for (const std::string& w : t)
        if (w == "OWN") { bus1 = bus2 = "OWN"; return; }     // PARALLEL EFX: each bus its own
    if (t[0] == "1+2") { bus1 = bus2 = words(1, t.size()); return; }
    if (t[0] == "1") {
        size_t two = 1;
        while (two < t.size() && t[two] != "2") ++two;
        bus1 = words(1, two);
        bus2 = two < t.size() ? words(two + 1, t.size()) : "-";
        if (bus1 == "2" ) bus1 = "-";
        return;
    }
    if (t[0] == "4") { bus1 = bus2 = t.size() > 1 ? t[1] : "?"; return; }   // 4 CHO
    if (t[0] == "RESONATOR") { bus1 = bus2 = "RESON"; return; }
    if (t.size() >= 2 && t[0] != "X") { bus1 = t[0]; bus2 = t[1] == "X" ? "-" : t[1]; return; }  // CHO DST ...
    bus1 = t[0];
    bus2 = "-";
}

}  // namespace eps
