#!/usr/bin/env python3
"""Generates the plugin side of epsp (the performance version of eps):

  pd/epsp-slot.pd   [epsp-slot <track> <bus>]: one plugin track (9-16). In: the messages of eps~
                    (on <bus>-out, its outlet 3). `plugin <track> <name>` makes the plugin in its subpatch (only
                    what is loaded costs CPU), `plugin <track> -` removes it; `trkbyte <track> b`
                    are the MIDI bytes of the track (into the MIDI inlet of the plugin),
                    `trknote <track> note vel` and `trkctl <track> bend v` the same for a plugin
                    that takes notes as lists (poly800~). `plugctl <track> <message>` goes to
                    the plugin (preset n, bank A 1, presets ...), `plugpre <track> i` to the
                    factory programs of poly800 (p8factory, made beside it). To <bus>: what the
                    plugin reports, as `plugmsg <track> ...` for eps~. Outlets: audio L R.
                    Outlets 1 and 2: the plugin's audio (into eps~'s plugin inlets:
                    volume, pan, sends, the ESP effect).
  pd/epsp.i~.pd     eps~ as an instrument object as eps.i~, plus the eight slots
                    (common/tools/instobj.py, plugins=...).

The plugins (PLUGINS below): the bare externals, their MIDI as the instrument objects take it.
They lie on Pd's path (bela-workstation's folders, or the flat branch pd).
usage: python3 tools/gen_epsp.py   (after gen_eps_inst.py: make gen)
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PD = os.path.join(os.path.dirname(HERE), "pd")
sys.path.insert(1, os.path.join(HERE, "..", "..", "..", "common", "tools"))
import instobj                                   # noqa: E402

# name: (object text, how it takes MIDI: ("raw", inlet) or ("notes",), messages at creation)
PLUGINS = {
    "juno": ("juno~", ("raw", 2), []),
    "tx81z": ("tx81zn~ tx81z-v1.6.bin tx81z.nvram", ("raw", 0), []),
    "poly800": ("poly800~", ("notes",), ["ch1 0", "@ubang bang"]),
    # the two drums of the ESP programs (Peter 2026-12-29): native plugins (instruments/syncussion,
    # instruments/sophie), MIDI as raw bytes
    "syncussion": ("syncussion~", ("raw", 0), []),
    "sophie": ("sophie~", ("raw", 0), []),
    # CHORDS and LOFI CHORDS of the ESP programs (Peter 2026-12-31): instruments/chords
    "chords": ("chords~", ("raw", 0), []),
    "lofichords": ("lofichords~", ("raw", 0), []),
}
BS = chr(92)
SEMI = " " + BS + "; "

# FX3 of the FX track (epsp-fx3): the effect plugins on the FX3 send. name: (object text,
# controls (message name, label), their defaults 0-127, presets (name, messages), pages (title,
# control names)). sverb~: the ranges and send defaults of effects/sverb/pd/sverb~.cpp.
SVERB_TABLE = [("dry", 0, 1, 4, 0), ("wet", 0, 1, 4, 1), ("room", 10, 100, 200, 80), ("decay", 0.01, 2, 30, 1),
               ("early", 0, 1, 2.5, 1.5), ("detune", 0, 5, 50, 2), ("lowcut", 10, 80, 500, 80),
               ("lowdamp", 1, 2, 10, 1.5), ("highcut", 1000, 5000, 20000, 12000), ("highdamp", 1, 2, 10, 2.5)]


def sverb_cc(lo, mid, hi, v):
    """sverb~'s to_cc: the curve through lo / mid (at 64) / hi"""
    m = (mid - lo) / (hi - lo)
    a = m / (1 - m)
    t = min(max((v - lo) / (hi - lo), 0), 1)
    return round(t / (a - t * (a - 1)) * 127)


# vrs23~ (effects/vrs23, Pd vanilla): its controls in the order of its dump (tools/build.py PARAMS)
VRS23_DUMP = ["inp", "regn", "key", "mode", "fine", "swp", "dpth", "tone", "rtrn", "fx", "mix", "vol", "cmpd", "ctau",
              "trck", "nois", "drv", "aafc", "aaq", "rkfc", "rkq", "emph", "clka", "rclk", "rnge", "lfom", "gmax",
              "rvgm", "fxlv", "bias", "iclp", "cclp"]

# SEND 1 / SEND 2 (fx2 / fx3) take the tracks' sends: wet only (sverb dry 0, vrs23 mix 127,
# vrsm dry 0), the dry signal comes through the tracks.
# name: obj (object text), input ("stereo": L R into inlets 1 2, messages into 3; "mono": (L+R)/2
# into inlet 1, messages into 2), ctls [(message name, label, lo, hi, default, place in its dump)],
# presets [(name, messages)], pages [(title, control names)]. The encoders turn 0-127, the effect
# gets lo..hi.
DEP5_MEMORIES = ['01 Natural Reverb', '02 Concert Hall', '03 Cathedral', '04 Bright Room', '05 Space', '06 Plate', '07 Total Balance', '08 Hard Gate', '09 Reverse Gate', '10 Pan Richochet', '11 Panning Bounce', '12 Chorus', '13 Flange', '14 Pan Slaps', '15 Chorus Reverb 1', '16 Chorus Reverb 2', '17 Flanged Non Linear', '18 Bi Phaser', '19 Spinners', '20 Flanged Infinite', '21 Rise & Fall', '22 Sublimation', '23 Sax', '24 Snare', '25 Piano', '26 Guitar', '27 Muted Guitar', '28 Bass', '29 Voice', '30 Concert Hall #1', '31 Concert Hall #2', '32 Long Hall', '33 Almost Infinite', '34 Auditorium', '35 Plate #2', '36 Predelay Long Hall', '37 Small Panning Room', '38 Small #1 Bright Room', '39 Large #1 Bright Room', '40 Tiled Room', '41 Bright Dome', '42 Kitchen #1', '43 Kitchen #2', '44 Pan Gate #1', '45 Long Gate', '46 Pan Gate #2', '47 Dense Gate #1', '48 Modulated Gate', '49 Modulated Pan Gate', '50 Non linear Rm', '51 Pan Slaps #1', '52 Panning Delay #1', '53 Echo #1', '54 Stereo Filtered Delay', "55 EQ'd Slap", '56 1 Second Pan Echo', '57 Chorus 2', '58 Tremolo Leslie', '59 Harmonized Honky Tonk', '60 Chorus 3', '61 Flange #2', '62 Flange + Double', '63 Chorus + Double #1', '64 Flange Small Room 1', '65 Chorus + Long Hall 1', '66 Chorused Long Hall', '67 Tremolo Room', '68 Flange + Big Room', '69 Chorus + Long Hall 2', '70 Harmonized Large Room', '71 Chorused Pan Gate', '72 Flanged Pan Gate', '73 Regeneration Reverse Pan', '74 Flanged Non Linear Pan', '75 Chorused Gate', '76 Chorused #1 Non linear room', '77 Chorused #2 Non linear room', '78 Reverse Bounce 1', '79 Panning Bounce Gate', '80 Reverse Bounce 2', '81 Inverse Room 1', '82 Inverse Room 2', '83 Panning Inverse Room 1', '84 Panning Inverse Room 2', '85 Chorus & Panning Delay 1', '86 Chorus & Stereo Slaps', '87 Vibrato & Echo', '88 Slow Chorus Echo', '89 Thick Chorus & 1 sec Pan Echoes', '90 Flanging & 2 sec Echo', '91 Chorus & 120 BPM Pan Echo', '92 Metallic Tank #1', '93 Metallic Tank #2', '94 Special Room #2', '95 Special #1', '96 Phased Long room', '97 Delay Flanged & Phased long room', '98 Modulated Phased room', '99 Test Parametar']

FX3 = {
    "sverb": {"obj": "sverb~", "input": "stereo",
              "ctls": [(n, lb, 0, 127, sverb_cc(lo, mid, hi, 0 if n == "dry" else d), i) for i, ((n, lb), (_, lo, mid, hi, d)) in enumerate(zip(
                  [("dry", "DRY"), ("wet", "WET"), ("room", "ROOM"), ("decay", "DECAY"), ("early", "EARLY"),
                   ("detune", "DETUNE"), ("lowcut", "LOW CUT"), ("lowdamp", "LOW DAMP"), ("highcut", "HIGH CUT"),
                   ("highdamp", "HIGH DAMP")], SVERB_TABLE))],
              "presets": [("DEFAULT", ["defaults", "dry 0"]), ("AMBIENT", ["defaults", "preset ambient", "dry 0"])],
              "pages": [("REVERB", ["room", "decay", "early", "detune", "wet", "dry"]),
                        ("TONE", ["lowcut", "lowdamp", "highcut", "highdamp"])]},
    "vrs23": {"obj": "vrs23~", "input": "mono",
              "ctls": [(n, lb, lo, hi, d, VRS23_DUMP.index(n)) for n, lb, lo, hi, d in [
                  ("inp", "INPUT", 0, 127, 64), ("regn", "REGEN", 0, 127, 0), ("key", "DELAY KEY", 0, 3, 3),
                  ("mode", "REVERB", 0, 1, 0), ("fine", "FINE", 0, 127, 0), ("swp", "SWEEP", 0, 127, 40),
                  ("dpth", "DEPTH", 0, 127, 0), ("tone", "TONE", 0, 127, 64),
                  ("rtrn", "RETURN", 0, 127, 100), ("mix", "MIX", 0, 127, 127), ("vol", "VOLUME", 0, 127, 100),
                  ("fx", "FX ON", 0, 1, 1), ("fxlv", "FX LEVEL", 0, 127, 64), ("gmax", "ECHO MAX", 0, 127, 100),
                  ("rvgm", "REV MAX", 0, 127, 70), ("emph", "EMPHASIS", 0, 127, 127),
                  ("nois", "NOISE", 0, 127, 50), ("drv", "DRIVE", 0, 127, 64), ("clka", "CLOCK ART", 0, 127, 0),
                  ("bias", "BIAS", 0, 127, 78), ("iclp", "IN CLIP", 0, 127, 58), ("cclp", "COMP CLIP", 0, 127, 54),
                  ("aafc", "AA FILTER", 0, 127, 64), ("rkfc", "RK FILTER", 0, 127, 64)]],
              "presets": [("DEFAULT", ["defaults", "mix 127"]),
                          ("ECHO", ["defaults", "mode 0", "key 2", "regn 70", "mix 127"]),
                          ("REVERB", ["defaults", "mode 1", "key 3", "regn 90", "mix 127"])],
              "pages": [("FRONT", ["inp", "regn", "key", "mode", "fine", "swp", "dpth", "tone"]),
                        ("OUT", ["rtrn", "mix", "vol", "fx", "fxlv", "gmax", "rvgm", "emph"]),
                        ("BBD", ["nois", "drv", "clka", "bias", "iclp", "cclp", "aafc", "rkfc"])],
              "heavy": True},          # far too much for the Bela (underruns at 80 %): Mac only
    # the minimal VRS 23 (effects/vrs23/vrsm-*, from the beladrumrack): about 1/20 - 1/50 of vrs23~
    "vrsecho": {"obj": "vrsm-echo~", "input": "stereo",
                "ctls": [("ctl 0", "TIME", 0, 127, 80, 0), ("ctl 1", "REGEN", 0, 127, 50, 1),
                         ("ctl 2", "TONE", 0, 127, 90, 2), ("ctl 3", "RETURN", 0, 127, 100, 3),
                         ("dry", "DRY", 0, 127, 0, 4)],
                "presets": [("DEFAULT", ["ctl 0 80", "ctl 1 50", "ctl 2 90", "ctl 3 100", "dry 0"]),
                            ("SLAP", ["ctl 0 10", "ctl 1 20", "ctl 2 110", "ctl 3 90", "dry 0"]),
                            ("LONG", ["ctl 0 120", "ctl 1 85", "ctl 2 70", "ctl 3 100", "dry 0"])],
                "pages": [("ECHO", ["ctl 0", "ctl 1", "ctl 2", "ctl 3", "dry"])]},
    "vrshall": {"obj": "vrsm-hall~", "input": "stereo",
                "ctls": [("ctl 0", "SIZE", 0, 127, 90, 0), ("ctl 1", "REGEN", 0, 127, 60, 1),
                         ("ctl 2", "TONE", 0, 127, 90, 2), ("ctl 3", "RETURN", 0, 127, 100, 3),
                         ("dry", "DRY", 0, 127, 0, 4)],
                "presets": [("DEFAULT", ["ctl 0 90", "ctl 1 60", "ctl 2 90", "ctl 3 100", "dry 0"]),
                            ("SMALL", ["ctl 0 30", "ctl 1 45", "ctl 2 100", "ctl 3 90", "dry 0"]),
                            ("LARGE", ["ctl 0 127", "ctl 1 95", "ctl 2 75", "ctl 3 100", "dry 0"])],
                "pages": [("HALL", ["ctl 0", "ctl 1", "ctl 2", "ctl 3", "dry"])]},
    # the Roland DEP-5 (effects/dep5, Gearmulator; the ROM of the unit beside the externals): its own firmware,
    # on a core of its own. The controls in the unit's raw steps (val <name> <raw>), BALANCE 100 (send, wet only);
    # the presets are its 99 factory memories (DEP5_MEMORIES, from Gearmulator's chart)
    "dep5": {"obj": "dep5~", "input": "stereo",
             "ctls": [("val " + n, lb, lo, hi, d, i, say) for i, (n, lb, lo, hi, d, say) in enumerate([
                 ("algo", "ALGORITHM", 0, 10, 1, "Algorithm"), ("type", "REV TYPE", 0, 21, 2, "Reverb Type"),
                 ("nlout", "NL OUTPUT", 0, 2, 0, "NL Output"), ("dlyout", "DLY OUTPUT", 0, 2, 0, "Delay Output"),
                 ("level", "LEVEL", 0, 99, 80, "Output Level"), ("low", "EQ LOW", 0, 255, 128, "EQ Low"),
                 ("mid", "EQ MID", 0, 255, 128, "EQ Mid"), ("high", "EQ HIGH", 0, 255, 128, "EQ High"),
                 ("freq", "EQ FREQ", 0, 127, 64, "EQ Freq"), ("q", "EQ Q", 2, 90, 20, "EQ Q"),
                 ("chfb", "CHO FB", 0, 255, 128, "Chorus FB"), ("chrate", "CHO RATE", 0, 255, 128, "Chorus Rate"),
                 ("chdepth", "CHO DEPTH", 0, 255, 128, "Chorus Depth"), ("predelay", "PREDELAY", 0, 255, 64, "Pre-Delay"),
                 ("time", "REV TIME", 0, 255, 128, "Reverb Time"), ("damp", "HF DAMP", 0, 255, 128, "HF Damp"),
                 ("nltime", "NL TIME", 0, 255, 160, "NL Time"), ("gate", "GATE TIME", 0, 255, 128, "Gate Time"),
                 ("dtime", "DLY TIME", 0, 255, 128, "Delay Time"), ("dfb", "DLY FB", 0, 255, 128, "Delay FB"),
                 ("ddamp", "DLY DAMP", 0, 255, 128, "Delay Damp"), ("input", "INPUT", 0, 100, 34, "Input")])],
             "presets": [(m.upper(), ["send", f"memory {k + 1}"]) for k, m in enumerate(DEP5_MEMORIES)],
             "pages": [("ALGO", ["val algo", "val type", "val nlout", "val dlyout", "val level", "val input"]),
                       ("REVERB", ["val predelay", "val time", "val damp", "val nltime", "val gate"]),
                       ("CHO DLY", ["val chfb", "val chrate", "val chdepth", "val dtime", "val dfb", "val ddamp"]),
                       ("EQ", ["val low", "val mid", "val high", "val freq", "val q"])],
             "heavy": True},          # the Bela Gem: crackles beside eps~ and crashed on selection: Mac only for now
    # the Roland RE-3 (effects/re3, Gearmulator; the ROM beside the externals, re3.nvram written there at the
    # first boot): its firmware's five modes and knobs in the unit's steps, BALANCE 100; presets: its 25 memories
    "re3": {"obj": "re3~", "input": "stereo",
            "ctls": [("val " + n, lb, lo, hi, d, i, say) for i, (n, lb, lo, hi, d, say) in enumerate([
                ("mode", "MODE", 0, 4, 0, "Mode"), ("warmth", "WARMTH", 0, 1023, 205, "Warmth"),
                ("echo", "ECHO", 0, 1023, 359, "Echo Level"), ("rate", "RATE", 0, 1023, 338, "Repeat Rate"),
                ("intensity", "INTENSITY", 0, 1023, 400, "Intensity"), ("reverb", "REVERB", 0, 1023, 195, "Reverb"),
                ("input", "INPUT", 0, 100, 34, "Input")])],
            "presets": [(f"{k + 1:02d} {m} M{k % 5 + 1}", ["send", f"memory {k + 1}"])
                        for k, m in enumerate([md for md in ("SECHO-1", "SECHO-2", "SECHO-3", "RECHO-1", "RECHO-2")
                                               for _ in range(5)])],
            "pages": [("RE-3", ["val mode", "val warmth", "val echo", "val rate", "val intensity", "val reverb",
                                "val input"])],
            "heavy": True},           # as dep5: Mac only for now
    # the reverb of d50~ (effects/d50rev): the 32 D-50 types on the MT-32 Boss core, at 32 kHz; light (Bela too)
    "d50rev": {"obj": "d50rev~", "input": "stereo",
               "ctls": [("type", "TYPE", 1, 32, 1, 0, "Reverb Type"),
                        ("balance", "BALANCE", 0, 100, 100, 1, "Reverb Balance"),
                        ("level", "LEVEL", 0, 127, 100, 2, "Reverb Level")],
               "presets": [(f"{k + 1:02d} {n.upper()}", ["defaults", f"type {k + 1}"]) for k, n in enumerate([
                   "Small Hall", "Medium Hall", "Large Hall", "Chapel", "Box", "Small Metal Room", "Small Room",
                   "Medium Room", "Medium Large Room", "Large Room", "Single Delay 102", "Cross Delay 180",
                   "Cross Delay 224", "Cross Delay 148", "Short Gate", "Long Gate", "Bright Hall", "Large Cave",
                   "Steel Pan", "Delay 248", "Delay 338", "Cross Delay 157", "Cross Delay 252", "Cross Delay 274",
                   "Gate Reverb", "Reverse Gate 360", "Reverse Gate 480", "Slap Back Short", "Slap Back Mid",
                   "Slap Back Long", "Twisted Space", "Space"])],
               "pages": [("D-50", ["type", "balance", "level"])]},
    # Airwindows TapeDelay2 (effects/tapedelay, MIT): a tape echo, the time by the tape speed; light (Bela too)
    "tapedly": {"obj": "tapedelay~", "input": "stereo",
                "ctls": [("time", "TIME", 0, 127, 43, 0, "Delay Time"), ("regen", "REGEN", 0, 127, 64, 1, "Regen"),
                         ("freq", "FREQ", 0, 127, 64, 2, "Tone Freq"), ("reso", "RESO", 0, 127, 0, 3, "Tone Reso"),
                         ("flutter", "FLUTTER", 0, 127, 0, 4, "Flutter"), ("mix", "MIX", 0, 127, 127, 5, "Dry/Wet")],
                "presets": [("DEFAULT", ["defaults"]),
                            ("SLAP", ["defaults", "time 8", "regen 20", "freq 90"]),
                            ("ECHO", ["defaults", "time 50", "regen 75", "freq 60"]),
                            ("DUB", ["defaults", "time 70", "regen 105", "freq 35", "reso 40", "flutter 30"]),
                            ("WOBBLE", ["defaults", "time 45", "regen 80", "flutter 110"]),
                            ("LONG", ["defaults", "time 115", "regen 90", "freq 50"])],
                "pages": [("TAPE", ["time", "regen", "freq", "reso", "flutter", "mix"])]},
}


# the plugins with CV inputs (cvmod.h): their first CV inlet (juno~ 4, poly800~ 3, tx81zn~ 2, counted from 1)
CV_IN = {"juno": 3, "poly800": 2, "tx81z": 1}


def host_fill(host_objs, host_conns, init=(), loadbang=False):
    """the message that fills the host canvas (pd-$1-host, $1 = the slot's $0) and starts it"""
    host = "pd-$1-host"
    parts = [f"{host} clear"]
    parts += [f"{host} obj 10 {10 + 30 * i} {o}" for i, o in enumerate(host_objs)]
    parts += [f"{host} connect {a} {o} {b} {i}" for a, o, b, i in host_conns]
    # init: messages to the plugin, "@<name> ..." to its receive <id>-<name> in the host
    parts += [f"$1-{m[1:]}" if m.startswith("@") else f"$1-ctl {m}" for m in init]
    if loadbang:
        parts += [f"{host} loadbang"]                  # made by messages: its loadbangs (vrs23~)
    return "; " + "; ".join(parts)


def made_in_host(p, names, fills, y0, title):
    """per name a block: [r $0-make] -> [route <name>] -> [f $0] -> the message that fills the host;
    "-" empties it. The host canvas, its audio ([catch~]) and the outlets below."""
    p.note(title, 10, y0)
    y = y0 + 30
    for nm in names + ["-"]:                      # one below the other (the messages are tall)
        rm = p.add("r $0-make", 10, y)
        rw = p.add(f"route {nm}", 10, y + 30); p.con(rm, 0, rw, 0)
        f0 = p.add("f $0", 10, y + 60); p.con(rw, 0, f0, 0)
        mm = p.msg(fills[nm] if nm != "-" else "; pd-$1-host clear", 10, y + 90); p.con(f0, 0, mm, 0)
        y = p._box(mm)[3] + 30
    return y


def host_and_out(p, y, info, prefix, report="outlet"):
    """the host canvas, [catch~] L R -> outlet~ outlet~, what the plugin reports -> outlet 3 (or
    report, e.g. [s $2])"""
    import patchwriter as G
    p.note("the host (filled by the messages above), its audio and what it reports", 10, y)
    host = G.P("\\$0-host", 400, 360)
    p.sub(host, 10, y + 30)
    cl = p.add("catch~ $0-L", 10, y + 70)
    cr = p.add("catch~ $0-R", 120, y + 70)
    ol = p.add("outlet~", 10, y + 110); p.con(cl, 0, ol, 0)
    orr = p.add("outlet~", 120, y + 110); p.con(cr, 0, orr, 0)
    ri = p.add("r $0-info", 250, y + 30)
    last = ri
    if info:
        rf = p.add("route float", 250, y + 60); p.con(ri, 0, rf, 0)
        last, lo = rf, 1                             # what the plugin reports, not its MIDI bytes
    else:
        lo = 0
    l1 = p.add("list prepend $1", 250, y + 90); p.con(last, lo, l1, 0)
    l2 = p.add(f"list prepend {prefix}", 250, y + 120); p.con(l1, 0, l2, 0)
    l3 = p.add("list trim", 250, y + 150); p.con(l2, 0, l3, 0)
    om = p.add(report, 250, y + 180); p.con(l3, 0, om, 0)


def slot_patch():
    """epsp-slot.pd <track> <bus>: one plugin track of epsp.i~ (9-16), clean Pd code (skill
    pd-clean-code): the messages of eps~ for this track (<bus>-out) -> buses ($0-make, $0-in, $0-note,
    $0-ctl, $0-pre, $0-user, $0-uwrite); the plugin is made in the host canvas by a message; what it
    reports goes to <bus>. Outlets: the plugin's audio L R (no message ports: the box sits in a row
    of signal sources above eps~)"""
    import patchwriter as G
    p = G.P(None, 700, 900)
    p.note("epsp-slot <track> <bus>: one plugin track of epsp.i~ (9-16) - plugin <track> <name>|- (on "
           "<bus>-out) makes the plugin in the host canvas; the track's bytes, notes, controls, presets "
           "and user bank go to it over buses; what it reports goes to <bus>. "
           "Generated by tools/gen_epsp.py, do not edit by hand.", 10, 6)
    p.note("in: the messages of eps~ for this track", 10, 60)
    inl = p.add("r $2-out", 10, 90)
    ra = p.add("route plugin trkbyte trknote trkctl", 10, 120); p.con(inl, 0, ra, 0)
    rb_ = p.add("route plugctl plugpre plugusr plugwrite", 300, 150); p.con(ra, 4, rb_, 0)

    # each outlet: [route $1] (this track) right under it, as stairs: the right ones higher, so no
    # line of an outlet runs through the boxes of the ones right of it
    for src, ys, buses in ((ra, 180, ["make", "in", "note", "ctl"]), (rb_, 210, ["ctl", "pre", "user", "uwrite"])):
        for k, bus in enumerate(buses):
            x, y = p.port(src, k, 5), ys + (len(buses) - 1 - k) * 60
            r1 = p.add("route $1", x, y); p.con(src, k, r1, 0)
            p.con(r1, 0, p.add(f"s $0-{bus}", x, y + 30), 0)
    names = list(PLUGINS)
    fills = {}
    for nm in names:
        text, midi, init = PLUGINS[nm]
        # 0 bytes (or notes as lists), 1 messages (bend, presets ...), 2 the plugin
        objs = ["r $1-in" if midi[0] == "raw" else "r $1-note", "r $1-ctl", text]
        conns = [(0, 0, 2, midi[1] if midi[0] == "raw" else 0), (1, 0, 2, 0)]
        objs += ["throw~ $1-L", "throw~ $1-R", "s $1-info"]
        tl = len(objs) - 3
        conns += [(2, 0, tl, 0), (2, 1, tl + 1, 0), (2, 2, tl + 2, 0)]
        if nm in CV_IN:                                 # the CV inputs (s~ epsp-cvs1..8): audio-rate modulation
            for c in range(8):
                objs.append(f"r~ epsp-cvs{c + 1}")
                conns.append((len(objs) - 1, 0, 2, CV_IN[nm] + c))
        if nm == "poly800":                              # its factory programs: plugpre k i
            objs += ["r $1-pre", "p8factory"]
            conns += [(len(objs) - 2, 0, len(objs) - 1, 0), (len(objs) - 1, 0, 2, 0)]
            # its user bank (p8user-bank.txt beside epsp-slot): plugusr k <slot | store n>,
            # plugwrite k write <file>; ufread reads it when made (ubang)
            b = len(objs)
            objs += ["text define $1-ubank", "r $1-ubang",
                     "ufread p8user-bank.txt presets/poly800mk2-factory.txt $1-ubank",
                     "r $1-user", "p8user $1-ubank", "r $1-uwrite"]
            conns += [(b + 1, 0, b + 2, 0), (b + 3, 0, b + 4, 0), (b + 4, 0, 2, 0), (2, 2, b + 4, 1),
                      (b + 5, 0, b, 0)]
        fills[nm] = host_fill(objs, conns, init)
    y = made_in_host(p, names, fills, 480, "the plugins: plugin <name> fills the host (- empties it)")
    host_and_out(p, y, True, "plugmsg", "s $2")
    return p


def fx_patch():
    """epsp-fx.pd <2|3>: an effect of the FX track (SEND 1 / SEND 2), on that bus of eps~ (its outlets
    12-13 / 14-15: the tracks' sends 1 / 2). Inlet 1: the messages of eps~: fxp <2|3>
    load <name>|- (made in the host, removed), ... ctl <message> (to the effect), ... level <gain>
    (its output, smoothed). Inlets 2-3: the bus L R. Outlets 1-2: the effect's output (summed into
    the outputs), 3: what it reports as fxpmsg <2|3> ..."""
    import patchwriter as G
    p = G.P(None, 700, 900)
    p.note("epsp-fx 2|3: the effect SEND 1 / SEND 2 of the FX track (epsp.i~) - fxp <2|3> load <name>|-, "
           "ctl <message>, level <gain>; inlets 2-3: the bus. Generated by tools/gen_epsp.py, "
           "do not edit by hand.", 10, 6)
    p.note("in: the messages of eps~ for this bus, the bus", 10, 60)
    inl = p.add("inlet", 10, 90)
    il = p.add("inlet~", 330, 90)
    ir = p.add("inlet~", 410, 90)
    p.con(il, 0, p.add("s~ $0-inL", 330, 120), 0)
    p.con(ir, 0, p.add("s~ $0-inR", 410, 120), 0)
    rt = p.add("route fxp", 10, 120); p.con(inl, 0, rt, 0)
    rs = p.add("route $1", 10, 150); p.con(rt, 0, rs, 0)
    rw = p.add("route load ctl level", 10, 180); p.con(rs, 0, rw, 0)
    lm = p.msg("$1 30", 88, 210); p.con(rw, 2, lm, 0)             # stairs: the right ones higher
    p.con(lm, 0, p.add("s $0-lvl", 88, 240), 0)
    p.con(rw, 1, p.add("s $0-ctl", 49, 270), 0)
    p.con(rw, 0, p.add("s $0-make", 10, 300), 0)
    names = list(FX3)
    fills = {}
    for nm in names:
        D = FX3[nm]
        objs = ["r~ $1-inL", "r~ $1-inR", "r $1-ctl", D["obj"], "r $1-lvl", "line~", "*~", "*~",
                "throw~ $1-L", "throw~ $1-R", "s $1-info"]
        conns = [(3, 0, 6, 0), (3, 1, 7, 0), (4, 0, 5, 0), (5, 0, 6, 1), (5, 0, 7, 1), (6, 0, 8, 0), (7, 0, 9, 0),
                 (3, 2, 10, 0)]
        if D["input"] == "stereo":
            conns += [(0, 0, 3, 0), (1, 0, 3, 1), (2, 0, 3, 2)]
        else:                                           # mono: (L + R) / 2 into inlet 1
            objs += ["+~", "*~ 0.5"]
            conns += [(0, 0, 11, 0), (1, 0, 11, 1), (11, 0, 12, 0), (12, 0, 3, 0), (2, 0, 3, 1)]
        fills[nm] = host_fill(objs, conns, loadbang=True)
    y = made_in_host(p, names, fills, 340, "the effects: load <name> fills the host (- empties it)")
    host_and_out(p, y, False, "fxpmsg")
    return p


def write_patch(p, out):
    with open(out, "w") as fh:
        fh.write("\n".join(p.lines(top=True)) + "\n")
    print("wrote", out)


def plugin_rows():
    """the CC rows of each plugin's controller layer (its editor rows): EDIT on a plugin track"""
    import importlib.util
    ins = os.path.join(HERE, "..", "..")
    sys.path[:0] = [os.path.join(ins, "juno", "tools"), os.path.join(ins, "tx81z", "tools")]
    import juno_params as J                      # noqa: E402
    import tx81z_params as TX                    # noqa: E402
    sp = importlib.util.spec_from_file_location("p8bela", os.path.join(ins, "poly800mk3", "tools", "gen_bela.py"))
    P8 = importlib.util.module_from_spec(sp)
    sp.loader.exec_module(P8)
    sf = importlib.util.spec_from_file_location("txfmedit", os.path.join(ins, "tx81z", "tools", "gen_fmedit.py"))
    FM = importlib.util.module_from_spec(sf)
    sf.loader.exec_module(FM)
    # tx81z: first the PERFORM page of its FM view (txfm.h: mod A = brightness, feedback, ...;
    # tx81zn~ takes `n <macro> <0-127>` too), then the rows of tx81z_params in Stereoping order
    perform = [n for n, _, pg in FM.MACROS if pg == 0]
    assert len(perform) == 8 and perform[0] == "moda", perform
    # juno in epsp: filter and envelope first, then the rest of the patch, then setup (Peter,
    # 2026-12-22: the order of juno~'s pages of 2026-11-20, without the shared PERFORM page)
    juno = [("VCF / ENV", ["cutoff", "res", "env", "attack", "decay", "sustain", "release", "chorus"]),
            ("DCO", ["range", "pulse", "saw", "sub", "noise", "pwm", "pwmmode", "dcolfo"]),
            ("LFO / VCF / VCA", ["lforate", "lfodelay", "vcflfo", "kybd", "envpol", "hpf", "level", "vcamode"]),
            ("SETUP", ["volume", "tune", "bend", "octave", "vellevel", "velcutoff", "model"]),
            ("VOICES", ["calibrate", "chorusnoise", "assign", "detune"])]
    have = {n for _, ns in J.CC_ROWS for n in ns}
    mine = [n for _, ns in juno for n in ns]
    assert set(mine) == have and len(mine) == len(set(mine)), (have ^ set(mine))
    # syncussion, sophie: the names are those of kParams in their core headers (core_params)
    sync = [("CHANNEL 1", ["mode1", "tune1", "decay1", "width1", "sweep1", "speed1", "lfodepth1", "level1"]),
            ("CHANNEL 2", ["mode2", "tune2", "decay2", "width2", "sweep2", "speed2", "lfodepth2", "level2"]),
            ("COMMON", ["keys", "lfo", "lforate", "spread", "volume"])]
    soph = [("SOUND", ["model", "metal", "color", "fbk", "fold", "sweep", "transpose", "level"]),
            ("ENVELOPE", ["decay", "sustain", "release", "vellevel", "voices"])]
    # chords, lofichords: kParamsChords / kParamsLofi in instruments/chords/pd/chords_core.h
    chd = [("CHORD", ["chord", "inversion", "wave", "spread", "color", "level", "velocity", "transpose"]),
           ("ENVELOPE", ["attack", "decay", "sustain", "release"]),
           ("MOD", ["chordsrc", "chordmod", "invsrc", "invmod", "wavesrc", "wavemod"])]
    lofi = [("CHORD", ["chord", "inversion", "wave", "spread", "color", "level", "detune", "wobble"]),
            ("ENVELOPE", ["attack", "decay", "sustain", "release", "dust"]),
            ("MOD", ["chordsrc", "chordmod", "invsrc", "invmod", "wavesrc", "wavemod"])]
    for nm, rows in (("syncussion", sync), ("sophie", soph), ("chords", chd), ("lofichords", lofi)):
        have = set(core_params(nm))
        mine = [n for _, ns in rows for n in ns]
        assert set(mine) == have and len(mine) == len(set(mine)), (nm, have ^ set(mine))
    return {"juno": juno, "tx81z": [("PERFORM", perform)] + TX.CC_ROWS, "poly800": P8.CC_ROWS,
            "syncussion": sync, "sophie": soph, "chords": chd, "lofichords": lofi}


def core_params(plugin):
    """name -> label of kParams in instruments/<plugin>/pd/<plugin>_core.h (syncussion, sophie;
    chords, lofichords: kParamsChords / kParamsLofi of instruments/chords/pd/chords_core.h)"""
    import re
    if plugin in ("chords", "lofichords"):
        src = open(os.path.join(HERE, "..", "..", "chords", "pd", "chords_core.h")).read()
        arr = "kParamsChords" if plugin == "chords" else "kParamsLofi"
    else:
        src = open(os.path.join(HERE, "..", "..", plugin, "pd", plugin + "_core.h")).read()
        arr = "kParams"
    body = src.split(arr + "[kParamCount]")[1].split("};")[0]
    return dict(re.findall(r'\{"(\w+)", "([^"]+)", [^}]+\}', body))


# Readable names of the plugins' parameters in epsp (encoder display and the row picture; at
# most 10 characters, Peter 2026-12-22: "viele edits sind sehr kryptisch"). The parameter's own
# name stays its message.
PLUG_LABELS = {
    "juno": {"cutoff": "CUTOFF", "res": "RESONANCE", "env": "VCF ENV", "attack": "ATTACK", "decay": "DECAY",
             "sustain": "SUSTAIN", "release": "RELEASE", "chorus": "CHORUS", "range": "DCO RANGE",
             "pulse": "PULSE", "saw": "SAW", "sub": "SUB OSC", "noise": "NOISE", "pwm": "PWM",
             "pwmmode": "PWM SOURCE", "dcolfo": "DCO LFO", "lforate": "LFO RATE", "lfodelay": "LFO DELAY",
             "vcflfo": "VCF LFO", "kybd": "VCF KEYB", "envpol": "ENV POLAR", "hpf": "HIGH PASS",
             "level": "VCA LEVEL", "vcamode": "VCA MODE", "volume": "VOLUME", "tune": "TUNE",
             "bend": "BEND RANGE", "octave": "OCTAVE", "vellevel": "VEL>LEVEL", "velcutoff": "VEL>CUTOFF",
             "model": "MODEL", "calibrate": "CALIBRATE", "chorusnoise": "CHOR HISS", "assign": "ASSIGN",
             "detune": "DETUNE"},
    "tx81z": {"moda": "BRIGHTNESS", "fdbk": "FEEDBACK", "atkc": "ATTACK", "relc": "RELEASE",
              "lpmd": "VIBRATO", "dtun": "DETUNE", "mix": "MIX", "vol": "VOLUME",
              "lfw": "LFO WAVE", "lfs": "LFO SPEED", "amd": "LFO>AMP", "pmd": "LFO>PITCH",
              "rev": "REV RATE", "port": "PORTAMENTO", "alg": "ALGORITHM", "fb": "FEEDBACK",
              "lfd": "LFO DELAY", "sync": "LFO SYNC", "trps": "TRANSPOSE", "pms": "PITCH SENS",
              "ams": "AMP SENS", "pbr": "BEND RANGE", "mwp": "WHEEL>PTCH", "mwa": "WHEEL>AMP"},
    "poly800": {"har1": "TIMBRE 1", "oct1": "OCTAVE 1", "har2": "TIMBRE 2", "oct2": "OCTAVE 2",
               "env1": "ENV 1", "env2": "ENV 2", "lev1": "LEVEL 1", "lev2": "LEVEL 2",
               "cut": "CUTOFF", "res": "RESONANCE", "egi": "ENV>CUTOFF", "kbd": "KEY TRACK",
               "env3": "FILT ENV", "vcut": "VEL>CUTOFF", "drv": "DRIVE", "drvp": "DRIVE POS",
               "intv": "INTERVAL", "detn": "DETUNE", "pw1": "PULSEWID 1", "pw2": "PULSEWID 2",
               "pwm1": "PWM 1", "pwm2": "PWM 2", "drft": "DRIFT", "nois": "NOISE",
               "wsh1": "WALSH 1", "wsh2": "WALSH 2", "wmx1": "WALSH MIX1", "wmx2": "WALSH MIX2",
               "wse": "ENV>WALSH", "wsm": "LFO>WALSH", "ring": "RING MOD", "rmf": "RING SRC",
               "sync": "SYNC", "swp2": "OSC2 PITCH", "swe": "ENV>PITCH2", "swm": "LFO>PITCH2",
               "xmod": "CROSS MOD", "extfm": "EXT FM", "xme": "ENV>XMOD", "xmm": "LFO>XMOD",
               "mgr": "LFO RATE", "mgd": "LFO DELAY", "mgi": "VIBRATO", "mgv": "LFO>CUTOFF",
               "hmg": "LFO>TIMBRE", "mgw": "LFO WAVE", "mgk": "LFO RETRIG",
               "dtim": "DELAY TIME", "dfb": "DLY FDBACK", "dmf": "DLY MOD SP", "dmi": "DLY MOD DP",
               "dlev": "DLY LEVEL", "dgld": "DLY CHANGE", "treb": "TREBLE", "bass": "BASS",
               "port": "PORTAMENTO", "pmod": "GLIDE MODE", "mono": "POLY/MONO", "retr": "RETRIGGER",
               "vamp": "VEL>LEVEL", "bnd": "BEND RANGE", "sprd": "STEREO", "mrph": "SMOOTHING",
               "atk": "ATTACK ALL", "rel": "REL ALL", "vol": "VOLUME", "tone": "OUT STAGE",
               "leak": "LEAK", "pol": "ENV POLAR", "trg": "ENV3 TRIG", "dsyn": "DELAY SYNC"},
}
# tx81z per operator: <name><op 1-4> -> "<label> <op>"
TX_OP_LABELS = {"out": "LEVEL", "osw": "WAVE", "crs": "COARSE", "fin": "FINE", "ar": "ATTACK",
                "d1r": "DECAY1", "d1l": "D1 LEVEL", "kvs": "VEL SENS", "d2r": "DECAY2", "rr": "RELEASE",
                "rs": "RATE SCL", "fix": "FIXED", "ls": "LEVEL SC", "det": "DETUNE", "ame": "AM ON",
                "sh": "EG SHIFT", "ebs": "EG BIAS"}


# The parameters a plugin draws a picture for (its gfx_kind: envelope, wave, filter, LFO): their
# encoders get no text display of their own while turned, the picture shows name and value
# (Peter 2026-12-22: the envelope only came after letting go)
PLUG_PICTURES = {
    "juno": {"attack", "decay", "sustain", "release", "cutoff", "res", "hpf",
             "pulse", "saw", "sub", "pwm", "pwmmode", "noise"},
    # (PERFORM: fdbk draws the algorithm, atkc / relc the carrier's envelope: tx81zn~ gfx_kind_of)
    "tx81z": {"alg", "fb", "fdbk", "atkc", "relc"} | {f"{p}{k}" for p in ("ar", "d1r", "d2r", "rr", "d1l", "osw") for k in "1234"},
    "poly800": {"env1", "env2", "env3", "har1", "har2", "cut", "res", "mgr", "mgd", "mgw", "mgk"},
}


def plug_label(plugin, name):
    """the readable name of a plugin parameter (PLUG_LABELS, tx81z operators TX_OP_LABELS)"""
    if not name:
        return ""
    lab = PLUG_LABELS.get(plugin, {}).get(name)
    if lab is None and plugin in ("syncussion", "sophie", "chords", "lofichords"):
        lab = core_params(plugin).get(name)
    if lab is None and plugin == "tx81z" and name[-1] in "1234" and name[:-1] in TX_OP_LABELS:
        lab = TX_OP_LABELS[name[:-1]] + " " + name[-1]
    assert lab is not None, f"{plugin}: no label for {name}"
    assert len(lab) <= 10, f"{plugin}: label {lab} longer than 10"
    return lab


# The area colours of the plugins' rows, as eps~ EDIT (engine/eps_surface.cpp, palette of
# launchkey_firmware): white PERFORM, yellow oscillator / voice, green filter, amber amp,
# magenta envelopes, sky modulation, cyan effects, teal setup
W, Y, G, A, M, S, C, T = 1, 4, 5, 13, 12, 14, 6, 11
ROW_AREAS = {
    "juno": {"VCF / ENV": G, "DCO": Y, "LFO / VCF / VCA": S, "SETUP": T, "VOICES": T},
    "tx81z": {"PERFORM": W, "LEVEL / WAVE": Y, "COARSE / FINE": Y, "LFO / ATTACK": M, "DECAY 1 / D1 LEVEL": M,
              "VOICE / VELOCITY": T, "DECAY 2 / RELEASE": M, "LFO+ / RATE SCALE": S, "FIXED / LEVEL SCALE": Y,
              "DETUNE / AM": Y, "EG SHIFT / BIAS": M, "MOD / WHEEL": S},
    "poly800": {"PLAY": W, "FILTER": G, "OSC": Y, "WALSH-RING": Y, "SYNC-XMOD": Y, "MG": S, "DELAY-EQ": C,
               "PLAY MODE": T, "MORE": T},
    "syncussion": {"CHANNEL 1": Y, "CHANNEL 2": Y, "COMMON": T},
    "sophie": {"SOUND": Y, "ENVELOPE": M},
    "chords": {"CHORD": Y, "ENVELOPE": M, "MOD": S},
    "lofichords": {"CHORD": Y, "ENVELOPE": M, "MOD": S},
}


def plugin_colours(rows_of):
    """pad colour of each row by its area (ROW_AREAS); every row must have one"""
    out = {}
    for nm, rows in rows_of.items():
        areas = ROW_AREAS[nm]
        missing = [t for t, _ in rows if t not in areas]
        assert not missing, f"{nm}: no area colour for rows {missing}"
        out[nm] = [areas[t] for t, _ in rows]
    return out


def write_rows_header(path):
    rows = plugin_rows()
    colours = plugin_colours({nm: rows[nm][:14] for nm in PLUGINS})
    L = ["// Generated by tools/gen_epsp.py -- do not edit.",
         "// EDIT on a plugin track (epsp): the rows of each plugin's controller layer (pads 1-14),",
         "// eight parameter names each (the names of `n <name> <0-127>`), \"\" = none.",
         "#pragma once",
         "// labels: the readable names (gen_epsp.py PLUG_LABELS), at most 10 characters",
         "// pics: bit e set = parameter e draws a picture (gen_epsp.py PLUG_PICTURES)",
         "struct PlugRow { const char *title; const char *names[8]; const char *labels[8]; int pics; };",
         "// colour: pad colour of each row by its area (palette of launchkey_firmware, ROW_AREAS)",
         "struct PlugDef { const char *name; int rows; PlugRow row[14]; int colour[14]; };",
         "static const PlugDef kPlugDefs[] = {"]
    for nm in PLUGINS:
        rs = rows[nm][:14]
        cells = []
        for title, names in rs:
            ns = list(names) + [None] * (8 - len(names))
            cells.append("{\"" + title + "\", {" + ", ".join(f'"{n or ""}"' for n in ns) + "}, {"
                         + ", ".join(f'"{plug_label(nm, n)}"' for n in ns) + "}, "
                         + str(sum(1 << e for e, n in enumerate(ns) if n and n in PLUG_PICTURES.get(nm, ()))) + "}")
        cs = (colours.get(nm, []) + [0] * 14)[:14]
        L.append(f'    {{"{nm}", {len(rs)}, {{' + ", ".join(cells) + "}, {" + ", ".join(map(str, cs)) + "}},")
    L.append("};")
    L.append(f"constexpr int kPlugDefCount = {len(PLUGINS)};")
    L += ["// FX3 of the FX track (epsp-fx3): an effect plugin on the FX3 send. Controls: the names of",
          "// its messages <name> <0-127> and their labels; presets: messages, ',' between two; pages:",
          "// control indices, -1 = none.",
          "// lo / hi: the range the effect takes (the encoder's 0-127 spread over it), dump: the place of",
          "// the control in the effect's dump.",
          "// say: the title the effect shows a control with (display <title> <text>), \"\" = its name.",
          "struct Fx3Def { const char *name; int n; const char *ctl[24]; const char *label[24]; int def[24];",
          "                int lo[24]; int hi[24]; int dump[24]; const char *say[24];",
          "                int presets; const char *preset[100]; const char *presetMsg[100];",
          "                int pages; const char *pageTitle[4]; int page[4][8]; int heavy; };",
          "static const Fx3Def kFx3Defs[] = {"]
    for nm, D in FX3.items():
        ctls, presets, pages = D["ctls"], D["presets"], D["pages"]
        assert len(ctls) <= 24 and len(pages) <= 4 and len(presets) <= 100
        names = [c[0] for c in ctls]
        # the default as the encoder's place 0-127
        defs = [round((c[4] - c[2]) * 127 / (c[3] - c[2])) if c[3] > c[2] else 0 for c in ctls]
        q = lambda v: "{" + ", ".join(f'"{e}"' for e in v) + "}"
        iv = lambda v: "{" + ", ".join(map(str, v)) + "}"
        pg = []
        for _, cs in pages:
            idx = [names.index(c) for c in cs] + [-1] * (8 - len(cs))
            pg.append("{" + ", ".join(map(str, idx)) + "}")
        L.append(f'    {{"{nm}", {len(ctls)}, {q(names)}, {q([c[1] for c in ctls])}, {iv(defs)},')
        L.append(f'     {iv([c[2] for c in ctls])}, {iv([c[3] for c in ctls])}, {iv([c[5] for c in ctls])},')
        L.append(f'     {q([c[6] if len(c) > 6 else "" for c in ctls])},')
        L.append(f'     {len(presets)}, {q([p for p, _ in presets])}, {q([",".join(m) for _, m in presets])},')
        L.append(f'     {len(pages)}, {q([t for t, _ in pages])}, {{{", ".join(pg)}}}, {1 if D.get("heavy") else 0}}},')
    L.append("};")
    L.append(f"constexpr int kFx3DefCount = {len(FX3)};")
    open(path, "w").write("\n".join(L) + "\n")
    print("wrote", path)


def write_p8factory_header(path):
    """the 64 factory programs of poly800 (presets/poly800mk2-factory.txt) for the native host:
    each sent as `dump <line>` (as p8factory.pd does)"""
    src = os.path.join(HERE, "..", "..", "poly800mk3", "pd", "presets", "poly800mk2-factory.txt")
    lines = [ln.strip().rstrip(";").strip() for ln in open(src) if ln.strip()]
    assert len(lines) == 64, len(lines)
    L = ["// Generated by tools/gen_epsp.py from poly800mk3/pd/presets/poly800mk2-factory.txt / .syx -- do not edit.",
         "// The factory programs of poly800 (11-88), sent as `dump <line>` (p8factory.pd).",
         "#pragma once",
         "static const char *const kP8Factory[64] = {"]
    L += [f'    "{ln}",' for ln in lines]
    L.append("};")
    # the factory dump's memory (presets/poly800mk2-factory.syx): the template of a tape the host
    # writes (sequencer, chord memory, MIDI channel; the user bank's programs go over it)
    syx = open(os.path.join(os.path.dirname(src), "poly800mk2-factory.syx"), "rb").read()
    assert syx[:4] == bytes([0xF0, 0x42, 0x21, 0x0C]), "poly800mk2-factory.syx: no Poly-800 II dump"
    ram = [syx[4 + 2 * k] | syx[5 + 2 * k] << 4 for k in range(0xA80)]
    L.append("// the factory dump's memory (poly800mk2-factory.syx), the template of a tape")
    L.append("static const unsigned char kP8FactoryRam[0xA80] = {")
    L += ["    " + ", ".join(str(v) for v in ram[i:i + 24]) + "," for i in range(0, len(ram), 24)]
    L.append("};")
    open(path, "w").write("\n".join(L) + "\n")
    print("wrote", path)


if __name__ == "__main__":
    write_rows_header(os.path.join(PD, "engine", "epsp_plugins.h"))
    write_p8factory_header(os.path.join(PD, "engine", "epsp_p8factory.h"))
    write_patch(slot_patch(), os.path.join(PD, "epsp-slot.pd"))
    write_patch(fx_patch(), os.path.join(PD, "epsp-fx.pd"))

    instobj.write(os.path.join(PD, "epsp.i~.pd"),
                  obj="epsp.i~", ext="eps~", short="epsp",
                  edit=os.path.join(PD, "epsedit.pd"), edit_title="eps~ editor",
                  cc=None, pads=None, surface=True,
                  arg3=("libarg", "library folder (relative to the patch or ~/...)"),
                  lkdisplay=os.path.join(PD, "lkdisplay.pd"),
                  banks=[],
                  dir_msgs=[("libhome", "eps")],
                  midi=("raw", 2, "sysex"),
                  sig_in=3, adc_in=True, aux_dac=4,
                  plugins=("epsp-slot", 9, 8, 4),
                  cv_in=(20, 8, "epsp-cv"),     # eps~ inlets 21-28: the MOD matrix's CV inputs
                  fx=[("epsp-fx 2", 3 + 2 * 4), ("epsp-fx 3", 3 + 2 * 4 + 2)])
