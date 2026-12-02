#include "eps_ptable.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace eps {

int layerPitchTable(const Instrument &in, int layer) {
    if (layer < 0 || layer >= int(in.layers.size())) return -1;
    const int t = in.layers[size_t(layer)].pitchTable - 2;
    return t >= 0 && t < 8 && in.pitchTables[t].used ? t : -1;
}

bool createPitchTable(Instrument &in, int layer, int &table, std::string &err) {
    if (layer < 0 || layer >= int(in.layers.size())) { err = "NO LAYER"; return false; }
    table = layerPitchTable(in, layer);
    if (table >= 0) return true;
    for (int t = 0; t < 8; ++t) {
        if (in.pitchTables[t].used) continue;
        PitchTable &p = in.pitchTables[t];
        p = PitchTable();
        p.used = true;
        p.name = "PITCH TBL " + std::to_string(t + 1);
        p.standard();
        in.layers[size_t(layer)].pitchTable = t + 2;
        in.pitchTablesSet = true;
        table = t;
        return true;
    }
    err = "NO MORE PITCH TABLES";
    return false;
}

bool deletePitchTable(Instrument &in, int layer, std::string &err) {
    const int t = layerPitchTable(in, layer);
    if (t < 0) { err = "NO EDIT PITCH TABLE"; return false; }
    in.layers[size_t(layer)].pitchTable = 0;
    bool other = false;
    for (const Layer &l : in.layers) other = other || l.pitchTable == t + 2;
    if (!other) in.pitchTables[t] = PitchTable();
    in.pitchTablesSet = true;
    return true;
}

bool copyPitchTable(const Instrument &from, int layer, Instrument &to, int &table, std::string &err) {
    const int t = layerPitchTable(from, layer);
    if (t < 0) { err = "NO EDIT PITCH TABLE"; return false; }
    for (int k = 0; k < 8; ++k) {
        if (to.pitchTables[k].used) continue;
        to.pitchTables[k] = from.pitchTables[t];
        to.pitchTablesSet = true;
        table = k;
        return true;
    }
    err = "NO MORE PITCH TABLES";
    return false;
}

bool extrapolatePitchTable(PitchTable &t, int lo, int hi, std::string &err) {
    if (lo > hi) std::swap(lo, hi);
    if (lo < 21 || hi > 108 || hi - lo < 1) { err = "SOURCE RANGE TOO SMALL"; return false; }
    const int n = hi - lo;
    double src[89];
    for (int i = 0; i <= n; ++i) src[i] = t.note(lo - 21 + i);
    const double period = src[n] - src[0];
    for (int k = 21; k <= 108; ++k) {
        const int j = k - lo;
        const int q = int(std::floor(double(j) / n));
        const int r = j - q * n;
        t.set(k - 21, src[r] + q * period);
    }
    return true;
}

double NamedInterval::cents() const { return 1200.0 * std::log2(double(num) / double(den)); }

const std::vector<NamedInterval> &intervalList() {
    static const std::vector<NamedInterval> kList = [] {
        std::vector<NamedInterval> v = {
            {531441, 524288, "PYTHAGOREAN COMMA"}, {81, 80, "SYNTONIC COMMA"},
            {50, 49, "TRITONIC DIESIS"}, {49, 48, "SLENDRO DIESIS"}, {36, 35, "SEPTIMAL DIESIS"},
            {128, 125, "MINOR DIESIS"}, {25, 24, "CLASSIC CHROMATIC SEMITONE"},
            {256, 243, "LIMMA"}, {16, 15, "MINOR DIATONIC SEMITONE"},
            {2187, 2048, "APOTOME"}, {15, 14, "MAJOR DIATONIC SEMITONE"},
            {13, 12, "TRIDECIMAL 2/3-TONE"}, {12, 11, "UNDECIMAL NEUTRAL SECOND"},
            {11, 10, "PTOLEMY'S SECOND"}, {10, 9, "MINOR WHOLE TONE"}, {9, 8, "MAJOR WHOLE TONE"},
            {8, 7, "SEPTIMAL WHOLE TONE"}, {7, 6, "SEPTIMAL MINOR THIRD"},
            {32, 27, "PYTHAGOREAN MINOR THIRD"}, {6, 5, "MINOR THIRD"},
            {11, 9, "UNDECIMAL NEUTRAL THIRD"}, {5, 4, "MAJOR THIRD"},
            {81, 64, "PYTHAGOREAN MAJOR THIRD"}, {14, 11, "UNDECIMAL DIMINISHED FOURTH"},
            {9, 7, "SEPTIMAL MAJOR THIRD"}, {21, 16, "NARROW FOURTH"}, {4, 3, "PERFECT FOURTH"},
            {11, 8, "UNDECIMAL SEMI-AUGMENTED FOURTH"}, {7, 5, "SEPTIMAL TRITONE"},
            {45, 32, "DIATONIC TRITONE"}, {64, 45, "2ND TRITONE"}, {10, 7, "EULER'S TRITONE"},
            {3, 2, "PERFECT FIFTH"}, {14, 9, "SEPTIMAL MINOR SIXTH"},
            {11, 7, "UNDECIMAL AUGMENTED FIFTH"}, {8, 5, "MINOR SIXTH"},
            {13, 8, "TRIDECIMAL NEUTRAL SIXTH"}, {5, 3, "MAJOR SIXTH"},
            {27, 16, "PYTHAGOREAN MAJOR SIXTH"}, {12, 7, "SEPTIMAL MAJOR SIXTH"},
            {7, 4, "HARMONIC SEVENTH"}, {16, 9, "PYTHAGOREAN MINOR SEVENTH"},
            {9, 5, "JUST MINOR SEVENTH"}, {11, 6, "UNDECIMAL NEUTRAL SEVENTH"},
            {13, 7, "16/3-TONE"}, {15, 8, "CLASSIC MAJOR SEVENTH"},
            {243, 128, "PYTHAGOREAN MAJOR SEVENTH"}, {2, 1, "OCTAVE"}, {9, 4, "MAJOR NINTH"},
            {5, 2, "MAJOR TENTH"}, {3, 1, "TRITAVE"}, {4, 1, "TWO OCTAVES"}};
        std::stable_sort(v.begin(), v.end(), [](const NamedInterval &a, const NamedInterval &b) {
            return a.cents() < b.cents();
        });
        return v;
    }();
    return kList;
}

int intervalIndex(int num, int den) {
    const auto &l = intervalList();
    for (size_t i = 0; i < l.size(); ++i)
        if (l[i].num == num && l[i].den == den) return int(i);
    return -1;
}

std::string intervalText(int k) {
    const auto &l = intervalList();
    if (k < 0 || k >= int(l.size())) return "--";
    return std::to_string(l[size_t(k)].num) + "/" + std::to_string(l[size_t(k)].den) + " " + l[size_t(k)].name;
}

void equalPitchTable(PitchTable &t, int steps, double periodCents, int root) {
    steps = std::max(1, steps);
    for (int k = 21; k <= 108; ++k) t.set(k - 21, double(root) + double(k - root) * periodCents / steps / 100.0);
}

void scalePitchTable(PitchTable &t, const std::vector<double> &deg, int root, double offsetCents) {
    if (deg.empty()) { t.standard(); return; }
    const int n = int(deg.size());
    const double period = deg.back();
    for (int k = 21; k <= 108; ++k) {
        const int j = k - root;
        const int q = int(std::floor(double(j) / n));
        const int r = j - q * n;
        const double c = q * period + (r ? deg[size_t(r - 1)] : 0.0) + offsetCents;
        t.set(k - 21, double(root) + c / 100.0);
    }
}

namespace {

// The lines of a Scala file without comments (lines starting with '!'), trimmed.
std::vector<std::string> scalaLines(const std::string &text) {
    std::vector<std::string> out;
    std::istringstream s(text);
    std::string line;
    while (std::getline(s, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line[0] == '!') continue;
        size_t a = line.find_first_not_of(" \t");
        size_t b = line.find_last_not_of(" \t");
        out.push_back(a == std::string::npos ? std::string() : line.substr(a, b - a + 1));
    }
    return out;
}

std::string firstToken(const std::string &l) {
    std::istringstream s(l);
    std::string w;
    s >> w;
    return w;
}

bool pitchOf(const std::string &w, double &cents) {
    if (w.empty()) return false;
    char *end = nullptr;
    if (w.find('.') != std::string::npos) {
        cents = std::strtod(w.c_str(), &end);
        return end && *end == 0;
    }
    const size_t sl = w.find('/');
    const std::string num = w.substr(0, sl), den = sl == std::string::npos ? "1" : w.substr(sl + 1);
    const double a = std::strtod(num.c_str(), &end);
    if (!end || *end) return false;
    const double b = std::strtod(den.c_str(), &end);
    if (!end || *end) return false;
    if (a <= 0 || b <= 0) return false;
    cents = 1200.0 * std::log2(a / b);
    return true;
}

} // namespace

bool parseScala(const std::string &scl, std::vector<double> &deg, std::string &description, std::string &err) {
    deg.clear();
    const std::vector<std::string> l = scalaLines(scl);
    if (l.size() < 2) { err = "NOT A SCALA FILE"; return false; }
    description = l[0];
    const int n = std::atoi(firstToken(l[1]).c_str());
    if (n < 1 || n > 1000 || l.size() < size_t(2 + n)) { err = "NOT A SCALA FILE"; return false; }
    for (int i = 0; i < n; ++i) {
        double c = 0;
        if (!pitchOf(firstToken(l[size_t(2 + i)]), c)) { err = "BAD PITCH IN SCALA FILE"; return false; }
        deg.push_back(c);
    }
    if (deg.back() <= 0) { err = "BAD SCALA PERIOD"; return false; }
    return true;
}

bool scalaPitchTable(PitchTable &t, const std::string &scl, const std::string &kbm, int root, std::string &err) {
    std::vector<double> deg;
    std::string desc;
    if (!parseScala(scl, deg, desc, err)) return false;
    if (kbm.empty()) {
        scalePitchTable(t, deg, root);
        return true;
    }
    const std::vector<std::string> l = scalaLines(kbm);
    if (l.size() < 7) { err = "NOT A KEYBOARD MAPPING"; return false; }
    const int size = std::atoi(firstToken(l[0]).c_str());
    const int first = std::atoi(firstToken(l[1]).c_str()), last = std::atoi(firstToken(l[2]).c_str());
    const int middle = std::atoi(firstToken(l[3]).c_str()), ref = std::atoi(firstToken(l[4]).c_str());
    const double freq = std::strtod(firstToken(l[5]).c_str(), nullptr);
    int octDeg = std::atoi(firstToken(l[6]).c_str());
    if (size < 0 || freq <= 0) { err = "NOT A KEYBOARD MAPPING"; return false; }
    std::vector<int> map;                           // -1 = unmapped (x)
    for (int i = 0; i < size; ++i) {
        const std::string w = 7 + size_t(i) < l.size() ? firstToken(l[size_t(7 + i)]) : "x";
        map.push_back(w == "x" || w.empty() ? -1 : std::atoi(w.c_str()));
    }
    const int n = int(deg.size());
    auto degCents = [&](int d) {                    // any degree, through the periods
        const int q = int(std::floor(double(d) / n));
        const int r = d - q * n;
        return q * deg.back() + (r ? deg[size_t(r - 1)] : 0.0);
    };
    if (octDeg <= 0) octDeg = size > 0 ? n : n;
    const double octCents = degCents(octDeg);
    // cents above the middle note of a key, or false (unmapped)
    auto keyCents = [&](int k, double &c) {
        const int i = k - middle;
        if (size == 0) { c = degCents(i); return true; }
        const int q = int(std::floor(double(i) / size));
        const int r = i - q * size;
        if (map[size_t(r)] < 0) return false;
        c = q * octCents + degCents(map[size_t(r)]);
        return true;
    };
    double refC = 0;
    if (!keyCents(ref, refC)) { err = "REFERENCE KEY UNMAPPED"; return false; }
    const double refNote = 69.0 + 12.0 * std::log2(freq / 440.0);
    for (int k = 21; k <= 108; ++k) {
        double c = 0;
        if (k < first || k > last || !keyCents(k, c)) { t.set(k - 21, double(k)); continue; }
        t.set(k - 21, refNote + (c - refC) / 100.0);
    }
    return true;
}

} // namespace eps
