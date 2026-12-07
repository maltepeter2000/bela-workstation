// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Peter
//
// dep5~ -- the Roland DEP-5 (1986, digital effects processor: reverb, non-linear, delay, chorus, EQ) as a Pd
// object for bela-workstation. Its own firmware 1.6 runs on Gearmulator's emulation of the unit (CandyVerb:
// the 8097 CPU, the MB87126 reverb chip, the MB654119 chorus chip, the converters and the analog path). The ROM
// of your DEP-5 is read at run time; nothing of Roland is part of this object.
//
//   [dep5~ <library> <insert>]   library: the folder with the ROM (default: the folder of the patch);
//                                insert: the defaults of an insert effect (balance 50) instead of a send (100)
//
//   inlet 1   signal: left (or mono); any: a message, see below
//   inlet 2   signal: right. Not connected: mono (the left input on both sides), "mono 1|0|auto"
//   inlet 3   any: a message
//   outlet 1  signal, left       outlet 2  signal, right
//   outlet 3  messages: value <control> <0-127> <raw> <text>, display <title> <text>, dump dep5 <raw ...>,
//             memory <n> <name>, entry <n> <name> (list), ready 1|0, asleep 1|0, status ...
//
// The ROM: dep5_combined_1.6.bin, or firmware 1.6 as one 32 KiB file or as its two 16 KiB EPROMs (IC33 even,
// IC30 odd) under any name: they are recognised by their MD5.
//
// Controls (the protocol of sverb~, vrs23~, skandrums: <control> <0-127>, spread over the unit's raw steps):
//   #  name      raw       what                              #  name      raw      what
//   0  algo      0-10      algorithm 1-11                   12  chdepth   0-255    chorus depth
//   1  type      0-21      reverb type (alg. 2-6)           13  predelay  0-255    pre-delay (reverb, NL)
//   2  nlout     0-2       non-linear output (7-9, 11)      14  time      0-255    reverb time
//   3  dlyout    0-2       delay output (alg. 10)           15  damp      0-255    HF damp
//   4  level     0-99      output level                     16  nltime    0-255    non-linear time
//   5  low       0-255     EQ low gain                      17  gate      0-255    gate time
//   6  mid       0-255     EQ middle gain                   18  dtime     0-255    delay time
//   7  high      0-255     EQ high gain                     19  dfb       0-255    delay feedback
//   8  freq      0-127     EQ middle frequency              20  ddamp     0-255    delay HF damp
//   9  q         2-90      EQ middle Q (x 0.1)              21  input     0-100    INPUT knob (34: unity)
//  10  chfb      0-255     chorus feedback                  22  balance   0-100    DIRECT < > EFFECT
//  11  chrate    0-255     chorus rate                           (send 100, insert 50)
//
// Each function keeps its own value; the algorithm decides which ones the unit uses (Gearmulator's patch model).
// The firmware clamps some values (reverb time per type, Q, level); what it took comes back as value messages.
//
// Messages:
//   <control> <0-127>   set a control           <control>             -> value ...
//   val <control> <raw> in the unit's steps     ctl <index> <0-127>
//   params v0 .. v22    all, 0-127              get <control>         -> value ...
//   dump                -> dump dep5 <raw x 23>; dump dep5 <raw x 23> restores it (lossless)
//   memory <1-99>       factory memory: 1-29 from the ROM, 30-99 from Roland's chart (input and balance stay)
//   step <+1|-1>        the next / previous memory      list   -> entry <n> <name> for all 99
//   defaults / reset    the plugin defaults     send / insert         balance 100 / 50
//   library <folder>    another ROM folder (boots again)
//   clear               the delay memories, silent (the tail stops at once)
//   mono auto|0|1       bypass 0|1      idle 0|1 (default 1)      thread 0|1 (default 1 with more cores)
//   status              -> status <ready> <thread> <idle> <asleep> <overruns> <cores>
//   print               all controls to the Pd window
#include "rlfx.h"
#include "dep5_unit.h"
#include "dep5_text.h"

#include <cstdio>

namespace {

struct Dep5 {
    using Unit = dep5::Unit;
    static constexpr const char* kName = "dep5~";
    static constexpr const char* kShort = "dep5";
    static constexpr int kControls = dep5::kParams;
    static constexpr int kMemories = dep5::kMemories;
    static constexpr int kBalance = 22;
    static constexpr int kAnalogFirst = 21;
    static const rlfx::Control controls[kControls];

    static std::string text(int c, int v) {
        using namespace dep5;
        const auto pick = [v](const char* const* t, int n) { return std::string(t[v < 0 ? 0 : (v >= n ? n - 1 : v)]); };
        char b[32];
        switch (c) {
            case 0: return pick(text_algorithm, text_algorithm_n);
            case 1: return pick(text_reverbType, text_reverbType_n);
            case 2: return pick(text_nonlinearOutput, text_nonlinearOutput_n);
            case 3: return pick(text_delayOutput, text_delayOutput_n);
            case 4: std::snprintf(b, sizeof b, "%d", v); return b;
            case 5: case 6: case 7: return pick(text_eqGain, text_eqGain_n);
            case 8: return pick(text_eqFrequency, text_eqFrequency_n);
            case 9: std::snprintf(b, sizeof b, "%.1f", v * 0.1); return b;
            case 10: return pick(text_feedback, text_feedback_n);
            case 11: return pick(text_rate, text_rate_n);
            case 12: return pick(text_depth, text_depth_n);
            case 13: return pick(text_preDelay, text_preDelay_n);
            case 14: return pick(text_reverbTime, text_reverbTime_n);
            case 15: case 20: return pick(text_hfDamp, text_hfDamp_n);
            case 16: return pick(text_nonlinearTime, text_nonlinearTime_n);
            case 17: return pick(text_gateTime, text_gateTime_n);
            case 18: return pick(text_delayTime, text_delayTime_n);
            case 19: return pick(text_delayFeedback, text_delayFeedback_n);
            case 21: return pick(text_inputDb, text_inputDb_n);
            default: std::snprintf(b, sizeof b, "%d%%", v); return b;
        }
    }
    static std::string memoryName(int k) { return dep5::memoryName(k); }
};

// raw ranges and defaults as Gearmulator's patch model has them (candyVerbLib/patch.cpp)
const rlfx::Control Dep5::controls[kControls] = {
    {"algo", "Algorithm", 0, 10, 1, 1},
    {"type", "Reverb Type", 0, 21, 2, 2},
    {"nlout", "NL Output", 0, 2, 0, 0},
    {"dlyout", "Delay Output", 0, 2, 0, 0},
    {"level", "Output Level", 0, 99, 80, 80},
    {"low", "EQ Low", 0, 255, 128, 128},
    {"mid", "EQ Mid", 0, 255, 128, 128},
    {"high", "EQ High", 0, 255, 128, 128},
    {"freq", "EQ Freq", 0, 127, 64, 64},
    {"q", "EQ Q", 2, 90, 20, 20},
    {"chfb", "Chorus FB", 0, 255, 128, 128},
    {"chrate", "Chorus Rate", 0, 255, 128, 128},
    {"chdepth", "Chorus Depth", 0, 255, 128, 128},
    {"predelay", "Pre-Delay", 0, 255, 64, 64},
    {"time", "Reverb Time", 0, 255, 128, 128},
    {"damp", "HF Damp", 0, 255, 128, 128},
    {"nltime", "NL Time", 0, 255, 160, 160},
    {"gate", "Gate Time", 0, 255, 128, 128},
    {"dtime", "Delay Time", 0, 255, 128, 128},
    {"dfb", "Delay FB", 0, 255, 128, 128},
    {"ddamp", "Delay Damp", 0, 255, 128, 128},
    {"input", "Input", 0, 100, 34, 34},
    {"balance", "Balance", 0, 100, 100, 50},
};

}  // namespace

extern "C" {
__attribute__((visibility("default"))) void dep5_tilde_setup(void) { rlfx::setup<Dep5>("dep5~"); }
}
