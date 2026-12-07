#!/usr/bin/env python3
"""Generates pd/re3~-help.pd (../dep5/tools/rlfx_help.py, the layout of sverb~ and pd-help-layout).
Do not edit the patch.

usage: python3 tools/gen_help.py      (make gen)
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "dep5", "tools"))
import rlfx_help  # noqa: E402

OUT = os.path.join(HERE, "..", "pd", "re3~-help.pd")

CFG = {
    "obj": "re3~",
    "short": "re3",
    "subtitle": "Roland RE-3 Space Echo - its own firmware on Gearmulator",
    "memories": 25,
    "util": ["dump", "defaults", "print", "clear", "send", "insert"],
    "main": ["mode", "warmth", "echo", "rate", "intensity", "reverb", "input", "balance"],
    "controls": [
        ("mode", "mode 0-4 - 0: SECHO-1, SECHO-2, SECHO-3 (the tape echo modes: taps of a tape loop "
         "with several heads), RECHO-1, RECHO-2 (echo with reverb)."),
        ("warmth", "warmth 0-1023 - 205: the WARMTH knob (the display shows 0-99 as the unit does). "
         "It modulates the sample clock of the DSP."),
        ("echo", "echo 0-1023 - 359: ECHO LEVEL, the level of the repeats."),
        ("rate", "rate 0-1023 - 338: REPEAT RATE, the delay of the first tap (the tape speed)."),
        ("intensity", "intensity 0-1023 - 400: INTENSITY, the feedback: how many repeats."),
        ("reverb", "reverb 0-1023 - 195: REVERB, the reverb section (not in SECHO-3)."),
        ("input", "input 0-100 - 34: the input level in front of the converter. 34 keeps a "
         "full-scale Pd signal at its level through the direct path."),
        ("balance", "balance 0-100 - 100 (send) or 50 (insert): DIRECT < > EFFECT. 100 for a send "
         "effect: the mixer adds the dry signal."),
    ],
    "blocks": [
        ("Values in units and modes", [], [
            "val rate 800", "val intensity 900", "val mode 3", "get rate", "mono 1", "mono auto",
            "idle 0", "thread 0", "status"], [
            "val <control> <raw>: sets a control in the unit's own steps: the knobs as the ADC "
            "reading of their pot, 0-1023 (0-127 gives every eighth step).",
            "The RE-3 has no SysEx. A mode change is a program change, a knob moves like a quick turn "
            "of the real one: about half a second from one end to the other, so a jump of REPEAT "
            "RATE glides as on the unit. REVERB is set at once (its computation takes the firmware "
            "about 150 ms).",
            "idle 1 (default): with a silent input and an output that has stood still for a second "
            "the emulation sleeps. thread 1 (default with more than one core): it runs on a core of "
            "its own, one block later. status answers ready, thread, idle, asleep, overruns, cores."]),
    ],
    "inlets": [
        "0: signal left (mono)  ,  messages",
        "1: signal right. Not connected: mono (the left input",
        "  feeds both sides, the RE-3 sums them anyway)",
        "2: messages (the same as inlet 0)",
    ],
    "outlets": [
        "0: signal left  ,  1: signal right",
        "2: value <control> <0-127> <raw> <text>  ,  dump re3 ...",
        "  display <title> <text> on every change (lkdisplay)",
        "  memory <n> <name>  ,  entry <n> <name>  ,  ready 1|0",
        "  asleep 1|0  ,  status ...",
    ],
    "messages": [
        "<control> <0-127>: set a control by name, e.g. rate 60",
        "val <control> <raw>: in the unit's steps, e.g. val rate 500",
        "ctl <index> <0-127>  ,  params v0 .. v7: set by index",
        "get <control>: answers value <control> ...",
        "dump: answers dump re3 <8 raw values>, which restores it",
        "memory <1-25>  ,  step <+1|-1>  ,  list: factory memories",
        "defaults  ,  reset: the plugin defaults",
        "send  ,  insert: balance 100  /  50",
        "library <folder>: the ROM from another folder (boots again)",
        "clear: the delay memory silent, the echoes stop",
        "mono auto|0|1  ,  bypass 0|1  ,  idle 0|1  ,  thread 0|1",
        "status  ,  print",
    ],
    "rom": [
        "re3~ runs the firmware 1.0.0 of the RE-3, and the ROM is not part of it: put the ROM of your "
        "unit beside the patch (or into the folder given as argument: [re3~ roms] or library roms). "
        "Either re3_combined_1.0.0.bin, or the image as one 32 KiB file or its two 16 KiB EPROMs "
        "under any name: they are recognised by their MD5.",
        "At the first boot the firmware runs its own factory reset, as a technician would (TEST mode, "
        "FACT PSET: about 40 s of emulated time, some seconds of real time on the Bela). Its battery "
        "RAM is then kept as re3.nvram beside the ROM, and later boots start from it (6 s of emulated "
        "time). Delete re3.nvram to reset again. Until it is ready the object passes the direct share "
        "of the balance, then outlet 2 says ready 1.",
        "It starts with factory memory 1. The 25 memories: 5 per mode, read from the ROM as the "
        "factory reset writes them (memory n: mode (n-1)/5, memory (n-1)%5+1).",
    ],
    "presets": [
        "Choose slot 0-15: the current slot is stored, the new one loaded. An empty slot takes the "
        "current sound. The values are the raw dump, kept in [text define -k re3-slots] and saved "
        "with this patch. The same logic as in skandrums, vrs23~ and sverb~.",
    ],
    "algo": ("How it works", [
        "Not a model of the sound but of the unit: Gearmulator (The Usual Suspects, DigiSpace) "
        "emulates the Intel 8097 CPU with the RE-3's own firmware, the Fujitsu MB87126 chip running "
        "the firmware's DSP program, the 16-bit converters at 32 kHz and the analog circuit around "
        "them at 256 kHz. The board is the DEP-5's sister (dep5~ shares the engine).",
        "The knobs reach the firmware as pot positions on its ADC, the mode as a MIDI program "
        "change, exactly as on the unit. WARMTH stretches the DSP frame (the sample clock), so the "
        "wow is the unit's own.",
        "The direct signal stays at the Pd rate, only the converter side is resampled. It costs "
        "more CPU than sverb~: on the Bela Gem it is meant to run on a core of its own (thread 1).",
    ]),
    "demo_note": [
        "Right inlet not connected: mono in, stereo out. The clap",
        "also goes dry to the output (right *~), as a mixer does",
        "with a send. The ROM: beside this help, see The ROM.",
    ],
    "credits": [
        "Credits: Modelled on Gearmulator's DigiSpace (The Usual",
        "Suspects, GPL-3.0) with help by Claude. skpreset from",
        "skandrums-pd (CC0). Reference: vrs23-clap.wav",
    ],
}

if __name__ == "__main__":
    rlfx_help.write(OUT, CFG)
