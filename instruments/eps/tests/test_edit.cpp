// test_edit: edits per layer (Editor::allWs, Peter 2026-12-23): a wavesample parameter changes in
// every wavesample of the layer, numbers by the same step, choices to the same value; the root
// key stays per wavesample; off (eps~): the selected wavesample only.
#include <cstdio>

#include "eps_edit.h"

using namespace eps;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

int main() {
    Instrument in;
    in.layers.resize(1);
    for (int k = 0; k < 88; ++k) in.layers[0].keyMap[k] = k < 44 ? 1 : 2;
    in.waveSamples[1].filterCutoff[0] = 100;
    in.waveSamples[2].filterCutoff[0] = 60;
    in.waveSamples[1].rootNote = 48;
    in.waveSamples[2].rootNote = 72;
    Editor ed;
    ed.allWs = true;
    ed.layer = 0;
    ed.ws = 1;
    const int cut = Editor::find("w_cut1"), root = Editor::find("w_root"), wave = Editor::find("w_lwave");
    ed.step(in, cut, -10);
    CHECK(in.waveSamples[1].filterCutoff[0] == 90 && in.waveSamples[2].filterCutoff[0] == 50,
          "cutoff by step: %d %d", in.waveSamples[1].filterCutoff[0], in.waveSamples[2].filterCutoff[0]);
    ed.step(in, cut, -55);
    CHECK(in.waveSamples[2].filterCutoff[0] == 0, "cutoff clamped: %d", in.waveSamples[2].filterCutoff[0]);
    ed.setValue(in, wave, 5);
    CHECK(in.waveSamples[1].lfoWaveform == 5 && in.waveSamples[2].lfoWaveform == 5, "LFO wave the same");
    ed.step(in, root, 2);
    CHECK(in.waveSamples[1].rootNote == 50 && in.waveSamples[2].rootNote == 72, "root per wavesample");
    ed.allWs = false;
    ed.step(in, cut, 5);
    CHECK(in.waveSamples[2].filterCutoff[0] == 0, "off: the selected one only");
    std::printf(fails ? "test_edit: %d failed\n" : "test_edit: ok\n", fails);
    return fails ? 1 : 0;
}
