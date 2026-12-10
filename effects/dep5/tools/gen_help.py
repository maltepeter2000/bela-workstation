#!/usr/bin/env python3
"""Generates pd/dep5~-help.pd (rlfx_help.py, the layout of sverb~ and pd-help-layout). Do not edit the patch.

usage: python3 tools/gen_help.py      (make gen)
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rlfx_help  # noqa: E402

OUT = os.path.join(HERE, "..", "pd", "dep5~-help.pd")

CFG = {
    "obj": "dep5~",
    "short": "dep5",
    "subtitle": "Roland DEP-5 - its own firmware on Gearmulator",
    "memories": 99,
    "util": ["dump", "defaults", "print", "clear", "send", "insert"],
    "main": ["algo", "type", "time", "predelay", "damp", "level", "input", "balance"],
    # (name, text): text = the line under Controls
    "controls": [
        ("algo", "algo 0-10 - 1: the algorithm 1-11: 1 Chorus, 2 Reverb, 3 Reverb + Mod, 4 Chorus on "
         "Reverb, 5 Rev / Chorus parallel, 6 Rev / Chorus serial + parallel, 7 Nonlinear, 8 Nonlinear + "
         "Mod, 9 Nonlinear + Chorus, 10 Chorus / Delay, 11 Low-density NLR + Mod."),
        ("type", "type 0-21 - 2: the reverb type (algorithms 2-6): S1 S2 special, P1 P2 plate, H14 .. H76 "
         "hall, R0.3 .. R76 room (the number: the size in m)."),
        ("nlout", "nlout 0-2 - 0: non-linear output (7-9, 11): normal, pan B > A, pan A > B."),
        ("dlyout", "dlyout 0-2 - 0: delay output (10): normal, inverted phase, panning A/B."),
        ("level", "level 0-99 - 80: output level of the effect."),
        ("low", "low 0-255 - 128: EQ low gain, -12 .. +12 dB."),
        ("mid", "mid 0-255 - 128: EQ middle gain, -12 .. +12 dB."),
        ("high", "high 0-255 - 128: EQ high gain, -12 .. +12 dB."),
        ("freq", "freq 0-127 - 64: EQ middle frequency, 0.3 .. 12 kHz."),
        ("q", "q 2-90 - 20: EQ middle Q, 0.2 .. 9.0."),
        ("chfb", "chfb 0-255 - 128: chorus feedback, 0 .. 100 %."),
        ("chrate", "chrate 0-255 - 128: chorus rate, 0.3 .. 10 Hz."),
        ("chdepth", "chdepth 0-255 - 128: chorus depth, 0 .. 50 cent."),
        ("predelay", "predelay 0-255 - 64: pre-delay of reverb and non-linear, 0 .. 500 ms."),
        ("time", "time 0-255 - 128: reverb time, 0.1 .. 99 s (the firmware limits it per type)."),
        ("damp", "damp 0-255 - 128: HF damp of the reverb, 1.00 (none) .. 0.05."),
        ("nltime", "nltime 0-255 - 160: non-linear time, -0.9 .. 99 s, negative = reverse."),
        ("gate", "gate 0-255 - 128: gate time of the non-linear algorithms, 10 .. 999 ms."),
        ("dtime", "dtime 0-255 - 128: delay time (algorithm 10), 0 .. 2 s."),
        ("dfb", "dfb 0-255 - 128: delay feedback, 0 .. 99.8 %."),
        ("ddamp", "ddamp 0-255 - 128: HF damp of the delay, 1.00 .. 0.05."),
        ("input", "input 0-100 - 34: the INPUT knob in front of the converter. 34 keeps a full-scale "
         "Pd signal at its level through the direct path, more drives the converter harder."),
        ("balance", "balance 0-100 - 100 (send) or 50 (insert): DIRECT < BALANCE > EFFECT, the knob "
         "of the unit. 100 for a send effect: the mixer adds the dry signal."),
    ],
    "blocks": [
        ("EQ", ["low", "mid", "high", "freq", "q"], [], [
            "The parametric EQ of the DEP-5 sits in every algorithm: low and high shelves, a middle "
            "band with frequency and Q."]),
        ("Chorus", ["chfb", "chrate", "chdepth"], [], [
            "The chorus chip of the DEP-5 (algorithms 1, 3-6, 8-11). Feedback makes a flanger of it."]),
        ("Non-linear and gate", ["nlout", "nltime", "gate"], [], [
            "Algorithms 7-9 and 11: gated and reverse reverbs. nltime below 0 runs the envelope "
            "backwards, gate sets how long the gate stays open."]),
        ("Delay", ["dlyout", "dtime", "dfb", "ddamp"], [], [
            "Algorithm 10: chorus and a stereo delay."]),
        ("Values in units and modes", [], [
            "val time 200", "val algo 9", "val q 60", "get time", "mono 1", "mono auto",
            "idle 0", "thread 0", "status"], [
            "val <control> <raw>: sets a control in the unit's own steps (the raw ranges under "
            "Controls). The answers and the display show the value as the unit does.",
            "Each function keeps its own value: pre-delay is the delay time in algorithm 10 on the "
            "unit, here both are kept and the algorithm uses the one it needs.",
            "idle 1 (default): with a silent input and an output that has stood still for a second "
            "the emulation sleeps. thread 1 (default with more than one core): it runs on a core of "
            "its own, one block later. status answers ready, thread, idle, asleep, overruns, cores."]),
    ],
    "inlets": [
        "0: signal left (mono)  ,  messages",
        "1: signal right. Not connected: mono (the left input",
        "  feeds both sides, the DEP-5 sums them anyway)",
        "2: messages (the same as inlet 0)",
    ],
    "outlets": [
        "0: signal left  ,  1: signal right",
        "2: value <control> <0-127> <raw> <text>  ,  dump dep5 ...",
        "  display <title> <text> on every change (lkdisplay)",
        "  memory <n> <name>  ,  entry <n> <name>  ,  ready 1|0",
        "  asleep 1|0  ,  status ...",
    ],
    "messages": [
        "<control> <0-127>: set a control by name, e.g. time 80",
        "val <control> <raw>: in the unit's steps, e.g. val time 200",
        "ctl <index> <0-127>  ,  params v0 .. v22: set by index",
        "get <control>: answers value <control> ...",
        "dump: answers dump dep5 <23 raw values>, which restores it",
        "memory <1-99>  ,  step <+1|-1>  ,  list: factory memories",
        "defaults  ,  reset: the plugin defaults",
        "send  ,  insert: balance 100  /  50",
        "library <folder>: the ROM from another folder (boots again)",
        "clear: the delay memories silent, the tail stops",
        "mono auto|0|1  ,  bypass 0|1  ,  idle 0|1  ,  thread 0|1",
        "status  ,  print",
    ],
    "rom": [
        "dep5~ runs the firmware 1.6 of the DEP-5, and the ROM is not part of it: put the ROM of your "
        "unit beside the patch (or into the folder given as argument: [dep5~ roms] or library roms). "
        "Either dep5_combined_1.6.bin, or the 1.6 image as one 32 KiB file or its two 16 KiB EPROMs "
        "(IC33 the even bytes, IC30 the odd) under any name: they are recognised by their MD5.",
        "The unit boots on a thread of its own (2 s of emulated time, well under a second of real "
        "time). Until it is ready the object passes the direct share of the balance, then outlet 2 "
        "says ready 1. Without a ROM it says ready 0 and stays so.",
        "It starts with factory memory 1. The 99 memories: 1-29 as the firmware's factory reset "
        "writes them, 30-99 from Roland's example chart (they are not in the ROM).",
    ],
    "presets": [
        "Choose slot 0-15: the current slot is stored, the new one loaded. An empty slot takes the "
        "current sound. The values are the raw dump, kept in [text define -k dep5-slots] and saved "
        "with this patch. The same logic as in skandrums, vrs23~ and sverb~.",
    ],
    "algo": ("How it works", [
        "Not a model of the sound but of the unit: Gearmulator (The Usual Suspects, CandyVerb) "
        "emulates the Intel 8097 CPU with the DEP-5's own firmware, the Fujitsu MB87126 reverb chip "
        "running the firmware's DSP program, the MB654119 chorus chip, the 16-bit converters at "
        "32 kHz and the analog circuit around them (input, pre- and de-emphasis, the filters, "
        "BALANCE, the output stage) at 256 kHz.",
        "A control reaches the firmware as the unit's own SysEx (APR) over the emulated MIDI input "
        "at 31.25 kbaud, as from a real editor; the firmware computes and uploads the DSP "
        "coefficients itself. What it clamps comes back as value messages. A new memory, algorithm "
        "or reverb type reprograms the chip: the effect mutes for about 0.35 s and the tail is cut, "
        "then the new sound builds up (as on the unit). Times, levels and EQ change without a break.",
        "The direct signal stays at the Pd rate, only the converter side is resampled. It costs "
        "more CPU than sverb~: on the Bela Gem it is meant to run on a core of its own (thread 1).",
    ]),
    "demo_note": [
        "Right inlet not connected: mono in, stereo out. The clap",
        "also goes dry to the output (right *~), as a mixer does",
        "with a send. The ROM: beside this help, see The ROM.",
    ],
    "credits": [
        "Credits: Modelled on Gearmulator's CandyVerb (The Usual",
        "Suspects, GPL-3.0) with help by Claude. skpreset from",
        "skandrums-pd (CC0). Reference: vrs23-clap.wav",
    ],
}

if __name__ == "__main__":
    rlfx_help.write(OUT, CFG)
