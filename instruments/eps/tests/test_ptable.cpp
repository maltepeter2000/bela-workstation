// eps_ptable: pitch tables (EPS commands, equal steps, scales, Scala) and their place in the file.
#include "../pd/engine/eps_ptable.h"
#include "../pd/engine/eps_loader.h"

#include <cmath>
#include <cstdio>

using namespace eps;

static int failures = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } \
    } while (0)
static bool near(double a, double b, double tol = 1.0 / 64.0) { return std::fabs(a - b) <= tol; }

int main() {
    PitchTable t;
    t.standard();
    for (int k = 0; k < 88; ++k) CHECK(t.note(k) == 21 + k);
    // the storage: note and 1/64 semitone (measured: 32/64 = +50 cents)
    t.set(39, 60.5);
    CHECK(t.key[39] == (60 << 9 | 32 << 3));
    // equal steps: 12 of the octave = standard, 24 = quarter tones, 13 of 3/1 = Bohlen-Pierce
    const auto &L = intervalList();
    const int oct = intervalIndex(2, 1), trit = intervalIndex(3, 1), fifth = intervalIndex(3, 2);
    CHECK(oct >= 0 && trit >= 0 && fifth >= 0 && L.size() >= 50);
    for (size_t i = 1; i < L.size(); ++i) CHECK(L[i - 1].cents() <= L[i].cents());
    CHECK(intervalText(fifth) == "3/2 PERFECT FIFTH");
    equalPitchTable(t, 12, L[size_t(oct)].cents(), 60);
    for (int k = 0; k < 88; ++k) CHECK(near(t.note(k), 21 + k));
    equalPitchTable(t, 24, 1200.0, 60);
    CHECK(near(t.note(61 - 21), 60.5) && near(t.note(72 - 21), 66) && near(t.note(48 - 21), 54));
    equalPitchTable(t, 13, L[size_t(trit)].cents(), 60);
    CHECK(near(t.note(73 - 21), 60 + 19.0196));
    // a scale of degrees over the root: 5-limit just major
    const std::vector<double> just = {1200 * std::log2(9.0 / 8), 1200 * std::log2(5.0 / 4), 1200 * std::log2(4.0 / 3),
                                      1200 * std::log2(3.0 / 2), 1200 * std::log2(5.0 / 3), 1200 * std::log2(15.0 / 8), 1200.0};
    scalePitchTable(t, just, 60);
    CHECK(near(t.note(60 - 21), 60) && near(t.note(62 - 21), 63.8631) && near(t.note(67 - 21), 72));
    CHECK(near(t.note(59 - 21), 58.8827) && near(t.note(53 - 21), 48));   // 7 degrees: 7 keys an octave
    // extrapolate: C4..C5 as quarter tones, the rest of the keyboard follows (period: C5 - C4)
    t.standard();
    for (int k = 60; k <= 72; ++k) t.set(k - 21, 60 + (k - 60) * 0.5);
    std::string err;
    CHECK(extrapolatePitchTable(t, 60, 72, err));
    CHECK(near(t.note(84 - 21), 72) && near(t.note(73 - 21), 66.5) && near(t.note(48 - 21), 54));
    CHECK(!extrapolatePitchTable(t, 60, 60, err));
    // Scala: comments, cents, ratios, an integer
    const char *scl = "! test.scl\n!\nfive notes\n 5\n!\n 200.0\n 5/4\n 702.0 fifth\n 7/4\n 2\n";
    std::vector<double> deg;
    std::string desc;
    CHECK(parseScala(scl, deg, desc, err) && deg.size() == 5 && desc == "five notes");
    CHECK(near(deg[0], 200, 1e-6) && near(deg[1], 386.3137, 1e-3) && near(deg[4], 1200, 1e-6));
    CHECK(scalaPitchTable(t, scl, "", 60, err));
    CHECK(near(t.note(60 - 21), 60) && near(t.note(61 - 21), 62) && near(t.note(65 - 21), 72) && near(t.note(55 - 21), 48));
    CHECK(!parseScala("hello\n", deg, desc, err));
    // .kbm: 12-tone equal from the file, A4 = 432 Hz, one key unmapped
    std::string tet = "12-tet\n12\n";
    for (int i = 1; i <= 12; ++i) tet += std::to_string(i * 100) + ".0\n";
    const char *kbm = "! map\n12\n0\n127\n60\n69\n432.0\n12\n0\n1\n2\n3\n4\n5\nx\n7\n8\n9\n10\n11\n";
    CHECK(scalaPitchTable(t, tet, kbm, 60, err));
    const double off = 12 * std::log2(432.0 / 440.0);
    CHECK(near(t.note(69 - 21), 69 + off) && near(t.note(60 - 21), 60 + off) && near(t.note(66 - 21), 66));
    // the commands on an instrument
    Instrument in;
    newInstrument(in);
    for (int i = 1; i <= 3; ++i) in.layers.push_back(newLayer(i));
    int table = -1;
    CHECK(createPitchTable(in, 0, table, err) && table == 0 && in.layers[0].pitchTable == 2);
    int again = -1;
    CHECK(createPitchTable(in, 0, again, err) && again == 0);
    in.pitchTables[0].set(60 - 21, 61.25);
    CHECK(in.pitchOfKey(in.layers[0], 60) == 61.25 && in.pitchOfKey(in.layers[1], 60) == 60);
    in.layers[1].pitchTable = 1;
    CHECK(in.pitchOfKey(in.layers[1], 72) == 60);           // NO PITCH
    in.layers[2].pitchTable = 5;                             // a table it does not have: STANDARD
    CHECK(in.pitchOfKey(in.layers[2], 72) == 72);
    Instrument other;
    newInstrument(other);
    CHECK(copyPitchTable(in, 0, other, table, err) && table == 0 && other.pitchTables[0].note(60 - 21) == 61.25);
    for (int i = 1; i < 8; ++i) other.pitchTables[i].used = true;
    CHECK(!copyPitchTable(in, 0, other, table, err) && err == "NO MORE PITCH TABLES");
    // into the file and back: header offsets at byte 68, the block's name and keys
    WaveSample w = newWaveSample(1);
    w.pcm.assign(1000, 100);
    w.sampleEnd = w.loopEnd = 999; w.rawEnd = w.rawLoopEnd = 999u << 9;
    in.waveSamples[1] = w;
    for (int k = 0; k < 88; ++k) in.layers[0].keyMap[k] = 1;
    in.pitchTables[0].name = "QUARTERS";
    std::vector<uint8_t> file;
    CHECK(buildInstrument(in, file, err));
    Instrument back;
    CHECK(parseInstrument(file.data(), file.size(), "X", back, err));
    CHECK(back.pitchTables[0].used && back.pitchTables[0].name == "QUARTERS" && !back.pitchTables[1].used);
    CHECK(back.layers[0].pitchTable == 2 && back.pitchOfKey(back.layers[0], 60) == 61.25);
    CHECK(back.waveSamples.size() == 1 && back.waveSamples[1].pcm.size() >= 1000);
    // encode with a changed table lays it out anew
    back.pitchTables[0].set(61 - 21, 70);
    back.pitchTablesSet = true;
    std::vector<uint8_t> file2;
    Instrument back2;
    CHECK(encodeInstrument(back, file2, err) && parseInstrument(file2.data(), file2.size(), "X", back2, err));
    CHECK(back2.pitchOfKey(back2.layers[0], 61) == 70);
    // delete: the layer plays STANDARD, the table goes (no other layer plays it)
    CHECK(deletePitchTable(in, 0, err) && in.layers[0].pitchTable == 0 && !in.pitchTables[0].used);
    CHECK(!deletePitchTable(in, 0, err));
    std::printf(failures ? "test_ptable: FAILED\n" : "test_ptable: ok\n");
    return failures ? 1 : 0;
}
