// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Peter
//
// re3~ -- the Roland RE-3 (digital Space Echo: SECHO tape echo modes, RECHO echo with reverb, a spring-like
// reverb) as a Pd object for bela-workstation. Its own firmware 1.0.0 runs on Gearmulator's emulation of the unit
// (DigiSpace: the 8097 CPU, the MB87126 chip, the converters and the analog path, shared with dep5~). The ROM of
// your RE-3 is read at run time; nothing of Roland is part of this object.
//
//   [re3~ <library> <insert>]   library: the folder with the ROM (default: the folder of the patch);
//                               insert: the defaults of an insert effect (balance 50) instead of a send (100)
//
//   inlet 1   signal: left (or mono); any: a message, see below
//   inlet 2   signal: right. Not connected: mono (the left input on both sides), "mono 1|0|auto"
//   inlet 3   any: a message
//   outlet 1  signal, left       outlet 2  signal, right
//   outlet 3  messages: value <control> <0-127> <raw> <text>, display <title> <text>, dump re3 <raw ...>,
//             memory <n> <name>, entry <n> <name> (list), ready 1|0, asleep 1|0, status ...
//
// The ROM: re3_combined_1.0.0.bin, or firmware 1.0.0 as one 32 KiB file or its two 16 KiB EPROMs under any name
// (recognised by MD5). The firmware's factory reset (about 40 s of emulated time, a few seconds of real time) runs
// at the first boot; its battery RAM is kept as re3.nvram beside the ROM and later boots start from it.
//
// Controls (the protocol of sverb~, vrs23~, skandrums: <control> <0-127>, spread over the unit's raw steps):
//   #  name       raw        what
//   0  mode       0-4        SECHO-1, SECHO-2, SECHO-3, RECHO-1, RECHO-2
//   1  warmth     0-1023     the five knobs as their pots' ADC readings; the display shows 0-99 as the unit does
//   2  echo       0-1023     echo level
//   3  rate       0-1023     repeat rate
//   4  intensity  0-1023     intensity (feedback)
//   5  reverb     0-1023     reverb
//   6  input      0-100      input level (34: unity)
//   7  balance    0-100      DIRECT < > EFFECT (send 100, insert 50)
//
// The unit has no SysEx: a mode change is a program change, a knob moves like a quick turn of the real one (about
// half a second for the full sweep), exactly as the unit takes them.
//
// Messages:
//   <control> <0-127>   set a control           <control>             -> value ...
//   val <control> <raw> in the unit's steps     ctl <index> <0-127>
//   params v0 .. v7     all, 0-127              get <control>         -> value ...
//   dump                -> dump re3 <raw x 8>; dump re3 <raw x 8> restores it (lossless)
//   memory <1-25>       factory memory: mode (n-1)/5, memory (n-1)%5+1 (input and balance stay)
//   step <+1|-1>        the next / previous memory      list   -> entry <n> <name> for all 25
//   defaults / reset    the plugin defaults     send / insert         balance 100 / 50
//   library <folder>    another ROM folder (boots again)
//   clear               the delay memory, silent (the echoes stop at once)
//   mono auto|0|1       bypass 0|1      idle 0|1 (default 1)      thread 0|1 (default 1 with more cores)
//   status              -> status <ready> <thread> <idle> <asleep> <overruns> <cores>
//   print               all controls to the Pd window
#include "rlfx.h"
#include "re3_unit.h"
#include "re3_text.h"

#include <cstdio>

namespace {

struct Re3 {
    using Unit = re3::Unit;
    static constexpr const char* kName = "re3~";
    static constexpr const char* kShort = "re3";
    static constexpr int kControls = re3::kParams;
    static constexpr int kMemories = re3::kMemories;
    static constexpr int kBalance = 7;
    static constexpr int kAnalogFirst = 6;
    static const rlfx::Control controls[kControls];

    static std::string text(int c, int v) {
        char b[32];
        if (c == 0) return re3::text_mode[v < 0 ? 0 : (v > 4 ? 4 : v)];
        if (c <= 5) { std::snprintf(b, sizeof b, "%d", int(digiSpaceLib::knobDisplay(unsigned(v < 0 ? 0 : v)))); return b; }
        std::snprintf(b, sizeof b, "%d%%", v);
        return b;
    }
    static std::string memoryName(int k) { return re3::memoryName(k); }
};

// raw ranges and defaults as Gearmulator's patch model and plugin have them (digiSpaceLib/patch.cpp)
const rlfx::Control Re3::controls[kControls] = {
    {"mode", "Mode", 0, 4, 0, 0},
    {"warmth", "Warmth", 0, 1023, 205, 205},
    {"echo", "Echo Level", 0, 1023, 359, 359},
    {"rate", "Repeat Rate", 0, 1023, 338, 338},
    {"intensity", "Intensity", 0, 1023, 400, 400},
    {"reverb", "Reverb", 0, 1023, 195, 195},
    {"input", "Input", 0, 100, 34, 34},
    {"balance", "Balance", 0, 100, 100, 50},
};

}  // namespace

extern "C" {
__attribute__((visibility("default"))) void re3_tilde_setup(void) { rlfx::setup<Re3>("re3~"); }
}
