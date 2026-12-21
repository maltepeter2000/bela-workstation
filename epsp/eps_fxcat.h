// The EPS-16 PLUS effects ordered by how they use the two effect buses (FX1, FX2), not by
// where they come from (ROM, disk). The table holds the ROM effects and the Waveboy effects,
// measured with tests/fxanalyze.cpp (which inputs the ESP program reads; reverb, echoes,
// modulation and distortion per bus) and checked by hand. Other effects: OTHER, or a line
// NAME = CATEGORY in FXCAT.TXT in the library (that wins over the table).
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <string>

namespace eps {

enum FxCategory { kFxSingle, kFxPreRev, kFxChain, kFxParallel, kFxSpecial, kFxOther, kFxCategories };

inline const char* fxCategoryName(int c) {
    static const char* const k[kFxCategories] = {"SINGLE", "PRE+REVERB", "CHAIN", "PARALLEL", "SPECIAL", "OTHER"};
    return c >= 0 && c < kFxCategories ? k[c] : "OTHER";
}

// "SINGLE", "single", "EINZEL" ... -> the category (-1: unknown)
inline int fxCategoryParse(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    s.erase(std::remove_if(s.begin(), s.end(), [](char ch) { return ch == ' ' || ch == '_' || ch == '-'; }), s.end());
    static const std::pair<const char*, int> k[] = {
        {"SINGLE", kFxSingle}, {"EINZEL", kFxSingle}, {"PRE+REVERB", kFxPreRev}, {"PRE+REV", kFxPreRev},
        {"VOR+HALL", kFxPreRev}, {"CHAIN", kFxChain}, {"KETTE", kFxChain}, {"PARALLEL", kFxParallel},
        {"SPECIAL", kFxSpecial}, {"SPEZIAL", kFxSpecial}, {"OTHER", kFxOther}, {"ANDERE", kFxOther}};
    for (const auto& e : k) if (s == e.first) return e.second;
    return -1;
}

// The key of an effect name: upper case, without the spaces at its ends.
inline std::string fxKey(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    while (!s.empty() && (s.back() == ' ' || s.back() == '_')) s.pop_back();
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '_')) ++a;
    s = s.substr(a);
    for (char& ch : s) if (ch == '_') ch = ' ';
    return s;
}

struct FxCatEntry { const char* name; int cat; const char* buses; };

// buses: what FX1 / FX2 do, short for the display ("1 CHO>REV 2 REV")
inline const FxCatEntry* fxCatTable(size_t& n) {
    static const FxCatEntry k[] = {
        // ROM 1.00F (the names of the manual and of the ROM blocks)
        {"HALL REVERB", kFxSingle, "1+2 HALL"}, {"JUST REVERB", kFxSingle, "1+2 HALL"},
        {"44KHZ REVERB", kFxSingle, "1+2 REV 44K"}, {"ROOM REVERB", kFxSingle, "1 HALL 2 ROOM"},
        {"REVERB", kFxSingle, "1+2 REV"},
        {"DUAL DELAYS", kFxParallel, "1 DDL 2 SHORT"}, {"44KHZ DELAYS", kFxParallel, "1 DDL 2 SHORT"},
        {"LONG DELAY 44K", kFxParallel, "1 DDL 2 SHORT"}, {"LONG DELAY", kFxParallel, "1 DDL 2 SHORT"},
        {"CHORUS+REVERB", kFxPreRev, "1 CHO>REV 2 REV"}, {"CHORUS+REVRB", kFxPreRev, "1 CHO>REV 2 REV"},
        {"PHASER+REVERB", kFxPreRev, "1 PHA>REV 2 REV"}, {"PHASE+REVERB", kFxPreRev, "1 PHA>REV 2 REV"},
        {"FLANGER+REV", kFxPreRev, "1 FLA>REV 2 REV"}, {"FLANGE+REVRB", kFxPreRev, "1 FLA>REV 2 REV"},
        {"ROT. SPKR+REV", kFxPreRev, "1 ROT>REV 2 REV"}, {"ROT.SPKR+REV", kFxPreRev, "1 ROT>REV 2 REV"},
        {"CHOR+REV+DDL", kFxChain, "1 CHO>REV 2 REV D DDL"}, {"DDL+CHOR+REV", kFxChain, "1 CHO>REV 2 REV D DDL"},
        {"CMP+DIST+REV", kFxChain, "1 CMP>DST>REV 2 REV"}, {"DIST+CHO+REV", kFxChain, "1 DST>CHO>REV 2 CHO"},
        {"WAH+DIST+REV", kFxChain, "1 WAH>DST>REV 2 REV"}, {"DIST INPUT", kFxSpecial, "1 DST"},
        // Waveboy AUDIOIN (X: the input on bus 1 with BUS 1 = EXTERNAL)
        {"HALL RVERB+X", kFxSingle, "1+2 HALL X"}, {"44K REVERB+X", kFxSingle, "1+2 REV 44K X"},
        {"ROOM RVERB+X", kFxSingle, "1 HALL 2 ROOM X"}, {"PLATE-REVERB", kFxSingle, "1+2 PLATE"},
        {"PLATE-VERB+X", kFxSingle, "1+2 PLATE X"},
        {"CHORUS+REV+X", kFxPreRev, "1 CHO>REV 2 REV X"}, {"PHASER+REV+X", kFxPreRev, "1 PHA>REV 2 REV X"},
        {"FLANGE+REV+X", kFxPreRev, "1 FLA>REV 2 REV X"}, {"LESLIE+REV+X", kFxPreRev, "1 ROT>REV 2 REV X"},
        {"TIME-DICER+X", kFxPreRev, "1 DICE>REV 2 REV X"},
        {"CHO+RV+DDL+X", kFxChain, "1 CHO>REV 2 REV D DDL X"}, {"CMP+DST+RV+X", kFxChain, "1 CMP>DST>REV 2 REV X"},
        {"DST+CHO+RV+X", kFxChain, "1 DST>CHO>REV 2 CHO X"}, {"WA+DST+REV+X", kFxChain, "1 WAH>DST>REV 2 REV X"},
        {"DUAL DELAY+X", kFxParallel, "1 DDL 2 SHORT X"}, {"44K DELAYS+X", kFxParallel, "1 DDL 2 SHORT X"},
        {"PARALLEL EFX", kFxParallel, "1 2 3 4 OWN"}, {"2CHO+2REV+X", kFxParallel, "CHO CHO REV REV X"},
        {"PAR-FX GTR+X", kFxParallel, "1 DST 2 CHO X"},
        {"3V HARMONY+X", kFxSpecial, "1 HARMONY X"}, {"NONLIN REV+X", kFxSpecial, "1 NONLIN REV X"},
        // CMPDLYREZ
        {"44K SYNC DDL", kFxSingle, "1+2 SYNC DDL"}, {"SYNCD DELAYS", kFxSingle, "1+2 SYNC DDL"},
        {"44K-COMPRSSR", kFxSingle, "1+2 COMP"}, {"44K-COMPRS+X", kFxSingle, "1+2 COMP X"},
        {"FM+FX", kFxSpecial, "1 FM 2 CHO"}, {"RESON FILTER", kFxSpecial, "RESONATOR"},
        {"RESON2FILTER", kFxSpecial, "RESONATOR"}, {"RESON3FILTER", kFxSpecial, "RESONATOR"},
        // PARALLEFX (up to four buses, each its own effect)
        {"1 CHO +3 DST", kFxParallel, "CHO DST DST DST"}, {"1 CHO +3 REV", kFxParallel, "CHO REV REV REV"},
        {"1 DST +3 REV", kFxParallel, "DST REV REV REV"}, {"2 CHO +2 DST", kFxParallel, "CHO CHO DST DST"},
        {"2 CHO +2 REV", kFxParallel, "CHO CHO REV REV"}, {"2 DST +2 REV", kFxParallel, "DST DST REV REV"},
        {"3 CHO +1 DST", kFxParallel, "CHO CHO CHO DST"}, {"3 CHO +1 REV", kFxParallel, "CHO CHO CHO REV"},
        {"3 DST +1 REV", kFxParallel, "DST DST DST REV"}, {"4 CHORUSERS", kFxParallel, "4 CHO"},
        {"4 DISTORTNS", kFxParallel, "4 DST"}, {"4 REVERBS", kFxParallel, "4 REV"},
        {"CHO+REV+2DST", kFxParallel, "CHO REV DST DST"}, {"CHO+RV+CH+RV", kFxParallel, "CHO REV CHO REV"},
        {"DST+CHO+2REV", kFxParallel, "DST CHO REV REV"}, {"DST+REV+2CHO", kFxParallel, "DST REV CHO CHO"},
        // SONIQDEM, VODER
        {"GRAIN-STORM", kFxSpecial, "1 GRAIN X"}, {"LO-FIDELITY", kFxSpecial, "1 LOFI X"},
        {"PITCH-WARP", kFxSpecial, "1 PITCH X"}, {"-THE VODER-", kFxSpecial, "1 VODER X"},
        {"BASSO VODER", kFxSpecial, "1 VODER X"},
    };
    n = sizeof k / sizeof k[0];
    return k;
}

// The category of an effect: FXCAT.TXT (user), the table, else OTHER. buses: the legend ("" if none).
class FxCategories {
public:
    // NAME = CATEGORY [= legend] per line, # comments; returns the lines taken
    int readUser(const std::string& path) {
        user_.clear();
        FILE* f = std::fopen(path.c_str(), "r");
        if (!f) return 0;
        char line[256];
        int n = 0;
        while (std::fgets(line, sizeof line, f)) {
            std::string s = line;
            if (s.empty() || s[0] == '#') continue;
            const size_t eq = s.find('=');
            if (eq == std::string::npos) continue;
            std::string rest = s.substr(eq + 1), legend;
            const size_t eq2 = rest.find('=');
            if (eq2 != std::string::npos) { legend = fxKey(trimNl(rest.substr(eq2 + 1))); rest.resize(eq2); }
            const int c = fxCategoryParse(trimNl(rest));
            if (c < 0) continue;
            user_[fxKey(s.substr(0, eq))] = {c, legend};
            ++n;
        }
        std::fclose(f);
        return n;
    }
    int category(const std::string& name, std::string* buses = nullptr) const {
        const std::string k = fxKey(name);
        auto u = user_.find(k);
        if (u != user_.end()) {
            if (buses) *buses = u->second.second;
            return u->second.first;
        }
        size_t n = 0;
        const FxCatEntry* t = fxCatTable(n);
        for (size_t i = 0; i < n; ++i)
            if (k == t[i].name) {
                if (buses) *buses = t[i].buses;
                return t[i].cat;
            }
        if (buses) buses->clear();
        return kFxOther;
    }

private:
    static std::string trimNl(std::string s) {
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
        size_t a = 0;
        while (a < s.size() && (s[a] == ' ' || s[a] == '\t')) ++a;
        return s.substr(a);
    }
    std::map<std::string, std::pair<int, std::string>> user_;
};

}  // namespace eps
