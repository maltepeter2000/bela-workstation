#!/usr/bin/env python3
"""Generate the help patch of eps.i~ and eps~ (one patch, written under both names).
Never edit the help patch by hand: change this script and run it again. Names, ranges and
CC pages come from tools/eps_params.py, the drawing helpers from common/tools/helpdraw.py.

    python3 tools/gen_eps_help.py       writes pd/eps.i~-help.pd and pd/eps~-help.pd
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(1, os.path.join(HERE, "..", "..", "..", "common", "tools"))
import ctlayer                                    # noqa: E402
import helpdraw as H                              # noqa: E402
import eps_params as T                            # noqa: E402
import gen_eps_editor as E                        # noqa: E402  (rows and labels of the editor)

OBJ = "eps.i~"
FILES = ("eps.i~-help.pd", "eps~-help.pd", "epsp.i~-help.pd")
TITLE = "eps.i~ and eps~"
SUBTITLE = "Ensoniq EPS / EPS-16 PLUS / ASR-10 instruments"

CC = ctlayer.cc_map(T.CC_ROWS)


def rng(nm):
    return T.CONTROLS[nm][2], T.CONTROLS[nm][3]


OBJECT = [
    "eps.i~ is the whole instrument in one object: eps~, the editor, the Launchkey surface "
    "(encoders, pads and display, see Launchkey), MIDI in and out. Put it in a patch, put your Ensoniq "
    "instruments into a folder eps beside the patch, connect the two left outlets to dac~ "
    "and play. Click it to open the editor, see Editor.",
    "Argument 1 is the MIDI channel (0 or none = 1), argument 2 the channel of the pads "
    "(0 or none = 10, the Drums Channel), argument 3 the library folder (relative to the "
    "patch's folder or ~/..., e.g. [eps.i~ 1 10 ~/Documents/Pd/eps-library]). Several eps.i~ do not get in each other's way, "
    "each has its own editor and plays its own instrument.",
    "eps.i~ samples Pd's audio input 1 (input in the SAMPLE band: none, 1, 2 or both) and "
    "whatever comes into its inlet 2: record new wavesamples with the SAMPLE band of the "
    "editor, see Sampling.",
    "eps~ is the bare engine inside, for patches of your own: inlet 2 takes the velocity of "
    "a note sent as a float, inlet 3 raw MIDI bytes from midiin, inlet 4 the audio to "
    "sample, and the floats of outlet 3 "
    "(MIDI thru) go to midiout. eps~ alone takes the library beside the external, or the "
    "folder given with library. Open eps.i~ to see the wiring.",
]

EDITOR = [
    "The editor is the window of eps.i~. Every change shows up in it, from the controller, "
    "an instrument change or messages. refresh asks for all values again.",
    "Rows of 8 below the PATCH band, titled as in Controls: row k is page k of the "
    "controller layer. Each cell: name and label, a slider and a number box with the value as "
    "from a pot (0 to 127), the box beside it the value itself.",
    "PATCH band. name: the instrument that plays. library N: load instrument N of the "
    "whole library. reload: the instrument again, edits dropped. init: all controls back to "
    "0, the instrument stays. rescan: read the library folder again after adding files.",
    "folder: where you are, as on the EPS: library is the top (disk images and EFE files), "
    "an image and its directories below (DISK1.img/BASSES). up: one folder up. file: the "
    "selected file with the arrows before and after it, a directory ends in a slash. open: "
    "enter the directory or load the instrument. Loading an instrument shows its folder.",
    "Saving always writes the Ensoniq format, so the EPS reads it. The offsets of the "
    "controls (cutoff, attack ...) go into the instrument first and are set back to 0. "
    "replace: over the file the instrument was loaded from. save copy: a new file in the "
    "folder shown, named after the instrument with a number. new name and save as: a new "
    "file of that name in the folder shown (in an image, or an EFE at the top). new folder: "
    "a directory of that name, inside an image. Names: up to 12 characters, A-Z 0-9 space * "
    "- + (what the EPS lets you type), underscore for a space. See Library and saving.",
    "MIDI in: the receive channel, 0 = all. out: the channel of the controller feedback. "
    "thru: see Messages, thru. size: files in the folder, library size: instruments in all.",
    "instrument: the tracks 1-16 (1-8 the INSTRUMENT locations of the EPS and its bank, "
    "9-16 more of them, kept with the performance, not in the bank). Each holds an "
    "instrument and plays on its own MIDI channel (its MIDI ch, location k on channel k at "
    "the start, 0 = only when selected), the selected one also plays on MIDI in (the keys). "
    "Loading, editing, sampling, saving and the controls act on the selected one. All share "
    "the one effect (FX=INST: the selected instrument's). delete instrument: the location "
    "empty. save bank: the locations, their volumes and the bank effect as a bank file into "
    "the folder shown of a disk image (the instruments must be on that disk). A bank in the "
    "folder list loads with open: all locations emptied, the bank's instruments into theirs, "
    "the bank effect (FX=BANK).",
    "The other rows edit the loaded instrument itself (mouse only, see Instrument rows). "
    "SELECT band: the layer and the wavesample the LAYER and WS rows show, with their names "
    "and the key range, root key, rate and length of the wavesample. envelope: which one the "
    "ENV rows show (1 pitch, 2 filter, 3 amp). follow key (on by default): a played key "
    "selects its layer and wavesample, the rows jump to their values, and when several layers "
    "play the key, the layer chosen stays and its wavesample follows. zero crossings (on by "
    "default): sample and loop points move to the nearest rising zero crossing.",
    "SAMPLE band: the wave recorder, see Sampling. rate with its arrows, threshold, pre "
    "ms, input (Pd's audio input: 0 inlet only, 1, 2, 3 = 1+2, 4 RESAMPLE, 5-12 the plugin of track 9-16), into (new WS, replace WS, new layer, new instrument), level: the level display "
    "(the bars and the star of the threshold), rec and stop, then the state and what it "
    "says. root key, low key, high key: the next key you play sets it for the selected "
    "wavesample. monitor: hear the input, on or off whatever the recorder does (off by default, "
    "with a microphone it feeds back).",
    "COMMAND band: the wavesample commands of the EPS for the selected wavesample, see "
    "Wavesample commands. command with its arrows, range (sample, loop, start to loop, loop "
    "to end), do, then old and new to compare, keep or cancel. depth, zone %, scale % (start "
    "and end), rate, smooth, copy to layer and with data are the values the commands take.",
    "AUTO SAMPLE band (epsp, beside EFFECT): source (9-16 a plugin track, 8 an instrument on "
    "MIDI), keys low and high, samples per layer, vel layers, hold and release (1/10 s), zone "
    "(around the root or from the root up), loop, MIDI channel and input for source 8, max size "
    "(MB/10, 20 = 2.0 MB), start and cancel, and what the takes need at most in MB. The rate is "
    "the one of the SAMPLE band. See EPSP.",
    "Sample and loop points have two cells each: the first sets the position coarsely, in "
    "steps of 1/127 of the sample, the second (fine) moves it by -64 to +63 samples from "
    "there. Loop pos moves loop start and end together, the loop keeps its length "
    "(and pitch), as LOOPPOS on the EPS, and shows the loop start. The box shows the sample number. Edits change the playing instrument at once "
    "(the next note, filter, amp, pan, LFO and wave modulation also sounding notes). They "
    "are kept with replace, save copy or save as, a reload or an instrument change drops "
    "them.",
]

INLETS = [
    "eps.i~ 2, eps~ 4 signal: the audio to sample.",
    "1 float: note number, velocity 100.",
    "1 list: note, velocity and, if you like, the MIDI channel.",
    "  MIDI in eps.i~: notes, bend, pressure (channel and poly),",
    "  program change, CC 1 wheel, 2 XCTRL, 4 pedal, 7 volume,",
    "  64 sustain.",
    "1 anything: a message, see Messages.",
    "eps~ 5-20 signal: the plugins of tracks 9-16, left and right",
    "  each (epsp.i~ connects them).",
]

OUTLETS = [
    "1 signal: left output.",
    "2 signal: right output.",
    "3 anything: info, name, 0-127 and value text for every",
    "  change, the instrument that plays, its name, the channels.",
    "3 loaded model layers wavesamples: an instrument is in.",
    "3 display title value: two lines for a display: a control",
    "  (Cutoff, -12), the instrument (Preset 3, CLASSIC_PAD),",
    "  Loading, saving (Saved, PAD_BRIGHT).",
    "4-11 signal: AUX outputs, pairs for tracks with OUTPUT DAC",
    "  3-4 ... 9-10 (eps.i~ sends them straight to those DACs).",
    "3 folder text n, bsel k n kind name: the folder shown,",
    "  its size and the selected file (kind dir or inst).",
    "3 saved: an instrument was written.",
    "3 lkgfx bytes: a picture for the Launchkey display (envelope,",
    "  filter, LFO). lkgfx 0: off, the text line stays.",
    "3 recstate off / level / armed / recording / rootkey, recinfo",
    "  text, recmeter text (level display), recset rate / thresh /",
    "  pre / dest: the recorder. sampled ws layer: a recording is",
    "  in the instrument.",
    "3 cmdstate idle / busy / new / old, cmdinfo text, cmdset",
    "  name value text: the wavesample commands.",
]

MESSAGES = [
    "name v: set a control, see Controls.",
    "name: report it as info.",
    "n name v: set it from a pot or a MIDI CC, 0 to 127.",
    "ninfo name: report it as info.",
    "cycle name [-1]: the next (previous) value, round and round.",
    "dump: every control as info.",
    "e name v: set an instrument parameter (see Instrument",
    "  rows) from 0 to 127. einfo name: report it as info.",
    "edump: the selection (sel) and every instrument parameter.",
    "sel layer N, sel ws N, sel env N (1-3): select what the",
    "  LAYER, WS and ENV rows edit; sel layerstep / wsstep +-1.",
    "  ws N counts within the layer (WS 1..n of it, as on the EPS).",
    "  Answers sel <layer> <ws> <env> <layers> <layer name>",
    "  <ws name> <info> <wavesamples in the layer>.",
    "follow 0/1: a played key selects its layer and wavesample.",
    "zerox 0/1: points snap to zero crossings.",
    "library [dir]: use this folder as the library and read",
    "  its list. Without dir: eps beside the external.",
    "libset <dir>: the library folder (relative to the patch's",
    "  folder or ~/...), kept in eps-library.txt beside the patch.",
    "libhome <dir>, libarg <dir>: from eps.i~ at load (the folder",
    "  eps beside the patch, argument 3). Answer: libdir <dir>.",
    "rescan: read the library folder again.",
    "preset n: load library instrument n (from 0), controls",
    "  back to 0.",
    "presetstep 1 or -1: the next or previous instrument.",
    "open file [k]: load instrument k (from 0) of any file,",
    "  without the library. A name without a path is beside",
    "  the external.",
    "presets: list the library as preset n name.",
    "browse: report the folder shown (folder, bsel).",
    "bstep 1 or -1, bselect k: move the selection in the folder.",
    "benter: enter the selected directory or load the selected",
    "  instrument. bup: the folder above.",
    "userstep 1 or -1: the next or previous instrument in the",
    "  folder of the one playing.",
    "nav step 1 or -1: the next or previous entry of the folder",
    "  shown (an instrument loads, a folder is only shown). nav",
    "  open: into the folder shown. nav up: one level up (the",
    "  Launchkey pads > < OPEN EXIT).",
    "fxmode off / inst / bank / rom n / step 1 or -1: the effect",
    "  as on the EPS's EFFECT/Select page: OFF dry, INST the",
    "  instrument's, BANK the bank effect, ROM 1-13 (global, not",
    "  saved). Outlet: fxmode OFF|INST|BANK|ROM_n name.",
    "fx 0 or 1: FX=OFF, or the mode before. fx: the effect and",
    "  its parameters (outlet: effect name rate count, then",
    "  fxparam k name lo hi value item for each).",
    "fxparam k value: parameter k of the effect.",
    "fxthread 0 or 1: the effect on a core of its own, one block",
    "  late (off by default: it only pays when the effect costs",
    "  less than the voices). fxthread: outlet fxthread <on>",
    "  <late blocks> <cores>.",
    "fxidle 0 or 1: the effect chip sleeps when its input has been",
    "  silent longer than its delay memory and its output stands",
    "  still or within -72 dB (on by default). fxidle: outlet",
    "  fxidle <on> <asleep> <s silent input> <s still output>.",
    "engine eps, classic or mirage: playback engine of the track.",
    "  classic approximates the EPS Classic: 13-bit samples,",
    "  voices at 625 kHz / voices (20: 31.25 kHz, 12: 52.1 kHz),",
    "  at most 20 voices.",
    "  mirage approximates the Mirage: 8-bit samples, no",
    "  interpolation, 29.4 kHz, at most 16 voices, one 4-pole",
    "  low-pass with resonance (wavesample Resonance + message",
    "  resonance -127..127).",
    "  engine: outlet engine <eps|classic|mirage> <voice rate>.",
    "fxcompile 0 or 1: the effect program as native code (on by",
    "  default): compiled in the background into the library's",
    "  esp-cache (the first time some seconds, then from there),",
    "  the same samples at about a third of the time; until then",
    "  the interpreter runs. fxcompile: outlet fxcompile <on>",
    "  <native now> <0 - 1 compiling 2 ready 3 failed>.",
    "fxpage 1 / -1 / 0: the next / previous / first page of eight",
    "  effect parameters, the variation first (outlet: fxpage",
    "  effect page/pages variation on, then fxcell k name 0-127",
    "  value, k 0-7). fxcell k 0-127: parameter k of the page.",
    "fxvar 1 / -1: the next / previous variation (round).",
    "  Editing a ROM effect makes it the bank effect (as the EPS).",
    "fxlist: the effect files (fxsource k name: EFE type 24 in",
    "  the library and its folders, and in the images) and the",
    "  ROM effects (fxrom n name). To load: the ROM effects and",
    "  the files, each once, by category (how they use FX1 / FX2:",
    "  SINGLE, PRE+REVERB, CHAIN, PARALLEL, SPECIAL, OTHER; own",
    "  ones: FXCAT.TXT in the library, NAME = CATEGORY). fxfolder",
    "  1 / -1 the next / previous category, fxsel 1 / -1 the next /",
    "  previous effect in it, fxfolder set k / fxsel set k the k-th",
    "  (outlet fxpick name k/n category), fxsel cancel. fxload [k]:",
    "  a file into the bank effect (LOAD EFFECT, FX=BANK), a ROM",
    "  effect as FX=ROM n.",
    "fxcopy bank: COPY CURRENT EFFECT TO BANK (what plays).",
    "fxcopy inst: the bank effect into the instrument (saved",
    "  with it). fxsave [name]: SAVE BANK EFFECT as an effect",
    "  file into the folder shown (a number added if taken).",
    "fxdelete: DELETE INST EFFECT, the instrument keeps none.",
    "delete: delete the entry selected in the folder shown (an",
    "  instrument, an empty folder, an EFE file).",
    "init: a new instrument in the selected location (CREATE",
    "  NEW INSTRUMENT: one layer, no wavesamples), every control",
    "  back to 0 (the pads' INIT, pressed twice).",
    "reload: the instrument again, edits dropped.",
    "saveas name: write the instrument as a new file into the",
    "  folder shown: into the image, or name.efe at the top.",
    "  Refused if the name is there.",
    "replace: write it over the file it was loaded from.",
    "save: saveas with a free name, the instrument's and a",
    "  number (the pads' save).",
    "mkdir name: a new directory in the folder shown (images).",
    "SysEx with a real EPS-16 PLUS (MIDI both ways, SYS-EX ON in",
    "  its EDIT / System-MIDI page):",
    "epsch n: the EPS's MIDI base channel, 1-16 (default 1).",
    "fetch i: instrument i (1-8) from the EPS's memory into the",
    "  folder shown as a new file, then loaded. The effect does",
    "  not come along (SysEx cannot carry it).",
    "fetchws i l w: wavesample w of layer l as name.wav into the",
    "  library folder.",
    "send i: the instrument that plays into the EPS's empty",
    "  instrument i (1-8; delete it there first). Copies share",
    "  their data as in the file. The effect stays the EPS's.",
    "sendws i l w file.wav: the WAV (library folder) into",
    "  wavesample w of layer l, which must exist. One that has",
    "  copies keeps its old length (the EPS will not cut it).",
    "sxcancel: stop a transfer. Outlet 3: sysex step percent,",
    "  fetched, sent.",
    "  All three write the offsets into the instrument first.",
    "The wave recorder (see Sampling):",
    "rec rate n (0-6: 44.6 29.8 22.3 17.9 14.9 12.8 11.2 kHz),",
    "  rec ratestep 1 or -1.",
    "rec thresh n: 0 (record at once) to 19 (-54 to 0 dB).",
    "rec pre ms: pre-trigger, 0 to 127 ms (default 15).",
    "rec dest n: 0 a new wavesample in the selected layer, 1",
    "  replace the selected wavesample, 2 a new layer, 3 a new",
    "  instrument, 4 NEW CHOP, 5 REPLACE CHOP (in the selected",
    "  layer, rec chopnewlayer 1: the next chop into a new one).",
    "rec chopsens 1-10, rec choplimit 2-32: CHOP's sensitivity",
    "  and the most pieces.",
    "rec level 0/1: the level display (recmeter) without",
    "  recording.",
    "rec start: record (from the threshold). rec stop: stop, then",
    "  the next key is the root key. Stop again: cancel.",
    "rec root n: the root key without playing it.",
    "rec learn root / lo / hi: the next key played sets the root",
    "  key / lowest / highest key of the selected wavesample.",
    "rec monitor 0/1: hear the input (on / off, always).",
    "rec filter 0/1: the input filter (anti-aliasing at the",
    "  sample rate, default on). Off: what lies above half the",
    "  rate folds back - aliasing on purpose.",
    "lkgfx 0/1: the Launchkey pictures off / on (default on).",
    "lkdim 0/1: pads all bright, the area shown pulsing (0,",
    "  default) or dimmed with the one shown bright (1).",
    "lkhold 1/0: the Launchkey screen stays until the next one",
    "  (default) / goes after 2 s.",
    "lkgfxgap ms: ms between the picture's SysEx pieces (0: two",
    "  a ms, the default. Bela: 3, its MIDI out drops faster).",
    "env copy / env paste: the selected envelope of the selected",
    "  wavesample into a buffer / from it (E16 COPY and PSTE).",
    "env pick k: the envelope template (the EPS's 14 from the ROM",
    "  in the library, then PLUCK FILTER DOUBLE HIT SWELL DIP",
    "  DELAY SWELL REVERSE STEP GATE WOBBLE TW CYCLE, RND SOFT",
    "  FAST REPEAT DRIFT). env template [k]: it replaces the",
    "  selected envelope (RND: new values each time). env",
    "  restore: the envelope before it (again: back).",
    "ptable edit: the selected layer's pitch table (a new one if it",
    "  has none). ptable src k / note n / frac f (0-63, 1/64",
    "  semitone): key k plays note n + f/64. ptable key k n cents.",
    "ptable copy [track], ptable delete, ptable restore (the",
    "  tables before the last change, again: back).",
    "ptable extrapolate [lo hi]: keys lo..hi repeat over the",
    "  keyboard, hi a period above lo.",
    "ptable equal [steps interval root]: equal steps of an",
    "  interval (list index; ptable interval k shows it).",
    "ptable degrees n, ptable degree k [interval], ptable scale",
    "  [root]: a scale of n degrees over the root, the last the",
    "  period. ptable files: the .scl files in the library",
    "  folder SCALES (ptfile k name). ptable scala [k root]:",
    "  that file (with its .kbm, if there is one).",
    "lk 0/1: the Launchkey surface off / on (eps.i~: on).",
    "lk edit [0/1], lk mode: EDIT / PLAY. lk page <P1 .. E22, E0>.",
    "fxtype show / step: the FX pad (OFF ROM DISK INST).",
    "lk legend: show the pads. lk sync: colours and values again.",
    "lk pad <note> <velocity>, lk cc <cc> <value>: as from the",
    "  Launchkey. padchannel n: the pads' channel (default 10).",
    "lk status: answers lk <play|edit> <page> <on>; lkscreen",
    "  <small> <line 1> <line 2>: what the display shows.",
    "lcx 0/1: the Launch Control XL 3 surface (EPSP layout).",
    "  lcx in <status> <d1> <d2>: a CC from its DAW port; out:",
    "  lcxmidi <bytes> for the device. lcx faderedit 0/1: EDIT",
    "  faders = row 1. lcx status: lcx <track|edit> <menu> <on>.",
    "rec input n: eps.i~ records Pd's audio input 0 none, 1 in 1",
    "  (default), 2 in 2, 3 both, inlet 2 always. 4 RESAMPLE:",
    "  eps~'s own main out (L+R, with the effect), no monitor.",
    "  5-12: the plugin of track 9-16 (epsp, dry, L+R): while the",
    "  level display shows, armed or recording, the keys play",
    "  that plugin (into the selected EPS track).",
    "autosample src 9-16 (a plugin track) or ext (8: MIDI out),",
    "  ch 1-16 and in 0-3 (EXT: channel, input inlet IN 1 IN 2",
    "  IN 1+2), lo / hi <key 21-108>, count n (samples per",
    "  layer), vel 1-8 (velocity layers), hold / rel n (1/10 s),",
    "  root center|bottom, loop 0/1, size 1-20 (0.1 MB, 2.0 MB",
    "  max), rate 0-6: AUTO SAMPLE settings (see EPSP).",
    "  autosample start, autosample cancel. Outlet 3: autosample",
    "  <key> <value>, autosample need <MB at most> <MB size>.",
    "rec status: report the recorder's settings.",
    "The wavesample commands (see Wavesample commands):",
    "cmd name or cmd n: choose one (truncate crossfade",
    "  reverse_xfade ensemble_xfade bowtie_xfade convert_rate",
    "  normalize fade_in fade_out volume_smooth scale_data",
    "  reverse_data invert_data clear_data new_ws copy_ws",
    "  delete_ws new_layer copy_layer delete_layer copy_params",
    "  bidir_xfade loop_longer synth_loop copy_data add_data",
    "  replicate_data mix merge splice transwave resample_fx),",
    "  cmd step 1 or -1.",
    "cmd range n: 0 sample, 1 loop, 2 start to loop, 3 loop to end.",
    "transwave (MAKE TRANSWAVE): the wavesample becomes waves",
    "  of one length in a row, the loop on the first, wave mod",
    "  TRANSWAV from the WHEEL (it changes the wave at the end",
    "  of the one that plays). cmd frames 8-64: the waves, cmd",
    "  cycle 0-2: 128 256 512 samples each, cmd twmode 0 RAW (a",
    "  real cycle at each place, the pitch found by autocorrela-",
    "  tion), 1 SPECTRAL (its harmonics by FFT, the first wave's",
    "  phases: smooth), 2 MORPH (the loops of the layer's",
    "  wavesamples in key order, up to five, interpolated).",
    "  Launchkey CMD/WAVE: encoder 2 TW MODE, 3 TW WAVES,",
    "  4 WAVE LEN. MORPH: CMD asks SELECT WS 1-5, encoder 1 a",
    "  wavesample of the instrument, CMD adds it, the fifth or CMD",
    "  twice runs it (cmd morphws a b ...: these, any layer).",
    "resample_fx (RESAMPLE WITH EFFECT): the selected wavesample",
    "  plays alone on one key, its output with the effect is",
    "  recorded and replaces the target (as on the EPS: from one",
    "  output, the time incl. the effect's tail, KEEP=OLD NEW",
    "  after it). cmd rskey 21-108 (20: its root key), cmd rstime",
    "  1-300 (1/10 s, default 3.0 s), cmd rsout 0 L+R, 1 left,",
    "  2 right, cmd ws n: into WS n (0: the selected one, NEW WS",
    "  makes one). Root key of the result: that key (NO PITCH:",
    "  C4), rate: the source's. Keys are ignored meanwhile, cmd",
    "  cancel stops it. Launchkey CMD/WAVE: encoder 2 KEY, 3 REC",
    "  TIME, 4 OUTPUT, 5 TO WS.",
    "cmd depth n (0-5: 3.0 3.5 4.0 4.5 5.5 6.0 dB), cmd zone %,",
    "  cmd sstart %, cmd send % (scale data, 0-200), cmd rate n",
    "  (0-6, convert), cmd smooth n (0-4), cmd layer n, cmd data",
    "  0/1 (copy with its data), cmd ws n (copy_params: to WS n).",
    "cmd do: run it on the selected wavesample. cmd old, cmd new:",
    "  hear before and after. cmd keep, cmd cancel: decide.",
    "cmd status: report the settings.",
    "bend f: pitch wheel, -1 to 1, times bend.",
    "mod f: modulation wheel, 0 to 1 (EPS source WHEEL).",
    "pressure f: channel pressure, 0 to 1 (PRESS).",
    "polypressure note f: pressure of one key (PRESS).",
    "pedal f, xctrl f: the sources PEDAL and XCTRL, 0 to 1.",
    "sustain 0/1: hold pedal.",
    "channel n: MIDI receive channel, 0 is all.",
    "inst k: select track k (1-16), inst: all (outlet inst k",
    "  name channel, instsel k, instcur name channel). inststep",
    "  1 / -1. instch k ch: the channel of location k (0: only",
    "  selected), instch ch: of the selected. instdelete [k]:",
    "  DELETE INSTRUMENT (default the selected).",
    "trk pan -64..63, trk out n, trk fx 0/1 [k]: the TRACK of",
    "  the selected location (or k). out 0 WS BUS, 1 FX1 (the",
    "  EPS effect), 2 DRY, 3 AUX, 4.. DAC 3-4 5-6 ... (outlet",
    "  trk k what value). trk send1 / send2 0-127: after volume",
    "  and pan into the FX track's SEND 1 / SEND 2 effects",
    "  (outlets 12-15), trk send3 0-127: into bus 1 of the EPS",
    "  effect (as the EPS-16 PLUS X input, Waveboy +X effects).",
    "trk vol 0-127 (127 = as the instrument plays), trk mout",
    "  0-16: what the track receives also out on that channel",
    "  (outlet 3, 0 off) [k].",
    "fxtrk 0 / 1: the FX track on the Launchkey (after track 16),",
    "  fxtrk slot 0-2: EPS / SEND 1 / SEND 2. fxlevel 1 / 2: bus",
    "  1 / 2 into the EPS effect. fxfollow 0 / 1: INST FX FOLLOW.",
    "fx2 <name> / none: the SEND 1 effect (sverb, vrs23, vrsecho,",
    "  vrshall, dep5, re3, d50rev, tapedly), fx2ctl",
    "  <name> 0-127, fx2preset k, fx2level 0-127, fx2bypass",
    "  0 / 1, fx3 ... the same for SEND 2 (to epsp-fx 2 / 3: fxp",
    "  2|3 load / ctl / level, outlet 3).",
    "banksave [name]: SAVE BANK into the folder shown, of an",
    "  image or of the library (an EFE bank, its instruments",
    "  EFE files in that folder): the locations (a copy",
    "  when two hold the same), volumes, the bank effect.",
    "  bankdevice n: the device written (0 floppy, 1-8 SCSI",
    "  0-7, -1 as loaded or guessed). A bank (type 23, in an",
    "  image or an EFE at the top) loads with benter / nav",
    "  open (outlet bank name).",
    "txchannel n: channel of the controller feedback, 1 to 16.",
    "thru 0/1: MIDI thru, on by default.",
    "status: report instrument, channels, library size and",
    "  sounding voices.",
    "stop, reset: all notes off.",
]

PRESETS = [
    "Where the library is: argument 3 of eps.i~ if there is one, else the folder chosen "
    "with choose in the editor (kept in eps-library.txt beside the patch, so it stays when "
    "the patch is opened again), else the folder eps beside the patch. Keep it apart from "
    "the folder with eps.i~ itself, so an update of eps never touches it.",
    "The library holds Ensoniq disk images (IMG from a floppy, "
    "HDA or IMG images of the hard disk on the SD card of a ZuluSCSI or BlueSCSI, EDE, EDA, "
    "GKH, HFE) and EFE files, also in folders (4 deep, e.g. WAVEBOY/SONIQDEM). The editor shows "
    "it as on the EPS: each folder and each image is a folder with its directories and "
    "files. A bank as an EFE in a folder (exported from a disk) finds its instruments among "
    "the EFE files in the same folder, by their order on the disk (the first block in the "
    "EFE header), when there are as many as the bank names. preset N, presetstep and program changes "
    "go through all instruments, in the order of the file names and the directories. An "
    "instrument is read in the background: notes go on sounding until it is in.",
    "Saving keeps the Ensoniq format: into an image the file goes as the EPS writes it "
    "(checked against the original operating system: it lists and loads what eps~ saved), "
    "at the top level as an EFE. So your library can go back onto the SD card of the "
    "ZuluSCSI as it is. A directory holds 38 files, names have 12 characters.",
    "Before eps~ writes into an image it checks it: the free block count must match the "
    "FAT and every directory its file count, otherwise it refuses and changes nothing. Every "
    "block it changes is first copied to <image>.undo beside the image: build/eps_fs_tool "
    "undo <image> puts the image back as it was before the first change (and deletes the "
    "journal). Delete the .undo file once you are happy, and keep a copy of your SD card "
    "anyway.",
    "There is one library in Pd, not one per object: two eps.i~ in one patch share it. "
    "Save the patch first, an unsaved patch has no folder of its own.",
    "The controls of eps~ are offsets over the instrument while you play. Saving writes "
    "transpose, tune, cutoff, filter 2, filter env, attack, decay and release into the "
    "instrument (into every wavesample) and sets them back to 0. vibrato, wave position, "
    "bend range, patch select and vibrato rate are playing controls, the EPS has no place "
    "for them in an instrument: they stay. volume and voices belong to the instrument "
    "object.",
]

SAMPLING = [
    "As on the EPS (SAMPLE, Musician's Manual section 5): the audio in becomes a wavesample "
    "of the instrument that plays. eps.i~ takes Pd's audio input (input in the SAMPLE band, "
    "1 by default) plus its inlet 2, eps~ its inlet 4. Pd's audio must be on (DSP) with an "
    "input device chosen in the audio settings, on a Mac Pd needs the permission for the "
    "microphone (System Settings, Privacy). level shows whether anything comes in. There is "
    "no waveform display: set the points in the WS POINTS row afterwards, by ear.",
    "Choose the rate (the seven of the EPS-16 PLUS, 44.6 to 11.2 kHz: lower rates hold "
    "longer sounds, they are band-limited as by the EPS's input filter) and where the "
    "recording goes: new WS (a new wavesample in the layer selected in the SELECT band), "
    "replace WS (the selected wavesample: its keys and parameters stay, its loop too if it "
    "fits), new layer (up to 8), new instrument (UNNAMED INST, as the EPS makes it). The "
    "recording uses the free sample memory of the EPS-16 PLUS (1024K words with the "
    "instrument): recinfo shows the seconds left.",
    "level shows the input as bars, the star is the threshold. threshold 0 records at once "
    "on rec, 1 to 19 (-54 to 0 dB in steps of 3) waits until the input crosses it, pre ms "
    "keeps that much from before (10 to 20 ms are usually right). stop ends the recording "
    "(full memory too), then the editor says ROOT KEY?: the next key you play is the "
    "key at which the recording plays back as recorded, it does not sound (the Launchkey's "
    "SMPL pad: C3).",
    "Key range as on the EPS: a new wavesample gets A0 to C8 in its layer (the keys of the "
    "others there go to it), a replaced one keeps its keys and parameters. Change it with "
    "root key, low key and high key (the next key played sets it for the selected "
    "wavesample) or the cells WS key low / high: keys it gives up go to its neighbour.",
    "The recording is in the instrument that plays, not yet on disk: save it with replace, "
    "save copy or save as (a new instrument with save as or save copy). The file is the "
    "EPS's own: the original operating system loads and plays what eps~ recorded.",
]

COMMANDS = [
    "The commands of the EPS's COMMAND/Wave, LFO and Amp pages (Musician's Manual section 6) "
    "for the wavesample selected in the SELECT band. After do the result plays at once, as "
    "KEEP=OLD NEW on the EPS: old and new switch between before and after, keep takes the "
    "new one, cancel the old one. Editing, loading, saving or the next command keep what "
    "plays. The algorithms follow the manual's descriptions, the results are alike, not the "
    "same bits.",
    "truncate: cuts the data before sample start and after sample end (not for a wavesample "
    "with copies, as on the EPS). crossfade: the end of the loop fades into the data before "
    "loop start (zone: % of the loop, depth: 3 dB smooth to 6 dB linear). reverse_xfade: into "
    "the data after loop start, backwards. ensemble_xfade: the whole loop. bowtie_xfade: "
    "around both loop points, zone up to 50 %, needs data after loop end. The messages "
    "INCREMENT LOOPSTART and DECREMENT LOOPEND say there is not enough data before or after "
    "the loop. convert_rate: to one of the seven rates, the pitch stays, all points move.",
    "normalize: the whole data to full level. fade_in, fade_out, scale_data (from scale % "
    "start to end, the depth curve), reverse_data, invert_data, clear_data, volume_smooth "
    "(evens out the level, smooth from very fine to very coarse, at least 256 samples): over "
    "the range. Data commands change the copies that share the data.",
    "new_ws: a small square wave on the keys around C4 in the selected layer. copy_ws: a copy "
    "into copy to layer on the keys the original has (params only: it plays the same data, "
    "with data: its own). delete_ws: not if copies use its data.",
    "new_layer: a new layer (up to 8) with a small square wave on all keys, in patch 00. "
    "copy_layer: the selected layer into a new one, its wavesamples as copies (with data: "
    "their own), in the same patches. delete_layer: the selected layer and its wavesamples, "
    "not the last layer and not if another layer plays copies of them, the patches follow. "
    "copy_params: all parameters of the selected wavesample to WS n (to WS in the editor, "
    "encoder 8 on the Launchkey), not its data, points, loop mode, root key, tuning, rate and "
    "keys. All of them can be heard with old / new before keep.",
    "These follow the descriptions in the EPS-16 PLUS External Command Specification (not "
    "measured in the OS): bidir_xfade makes both loop ends symmetric over the fade zone (at "
    "most 50 % of the loop) for a loop that plays forward and back. loop_longer (Make Loop "
    "Longer): after the loop comes the loop reversed, the faded-out end and the faded-in "
    "reversed copy overlap over the fade zone, the loop becomes twice as long less the zone. "
    "synth_loop: the loop made again from its spectrum with random phases, smooth 0 to 4 "
    "smooths the spectrum (at most 65536 samples).",
    "copy_data / add_data: the range of the selected wavesample written over / added to WS n "
    "from its sample start (to WS, add with clip prevention: the sum scaled to fit). "
    "replicate_data: the range repeated after itself up to the end of the data. mix (Mix "
    "Wavesamples): the selected one, the source, mixed into WS n, balance -127 all source, 0 "
    "half each, 127 all destination. merge: the source, then WS n, crossfaded over the fade "
    "zone (% of the shorter one, before the loop of WS n), into WS n, balance -127 to 127 "
    "turns the destination or the source down. splice: the same without a fade. mix, merge "
    "and splice need the same rate, root key and tuning (else PITCH DIFFERENCE).",
    "alf (row MORE, E5 ALF on the Launchkey): AUTO-LOOP FINDING as on the EPS, on by default. "
    "A moved loop start or end goes to the place nearby where the loop joins best.",
]

ABOUT = [
    "eps~ reads the instruments of the Ensoniq EPS, EPS-16 PLUS and ASR-10 from their own "
    "files: layers, wavesamples with their samples, loops and loop modes, envelopes, filters, "
    "pan, patch select and the wave modulation (transwave). It plays them on a model of the "
    "ES5505 voice chip of the EPS-16 PLUS, taken from MAME: interpolation, the 4-pole filter "
    "in its four arrangements, the 8-bit logarithmic volume, forward, backward and "
    "bidirectional loops, the 2/1024 pitch steps.",
    "What the EPS operating system does is rebuilt on top: voice allocation, layers and patch "
    "select, the three envelopes (pitch, filter, amp) with the two-stage release, attack "
    "velocity, keyboard time scaling and the finite mode, the LFO with its seven waves, delay, "
    "reset and humanize, random pitch, the modulation of pitch, both filters, amp and pan from "
    "the 15 sources (LFO, RANDM, ENV1, ENV2, PR+VL, VEL, VEL1, VEL2, KBD, PITCH, WHEEL, PEDAL, "
    "XCTRL, PRESS, WL+PR, numbered as in the External Command Specification), crossfades, layer glide and all seven wave modulation types "
    "(loop position, sample start, both, loop start, loop end, loop start-X, transwave).",
    "Calibrated against the original operating system (OS 1.30 in an emulator, register "
    "traces of test instruments): cutoff scale of both filters, volume and envelope level law, "
    "pan law, boost, envelope times and shapes, release, LFO speeds and depth, wave "
    "modulation types and range, the pitch, "
    "filter and key amounts, the mod sources 0-11. Still approximations: the soft/hard "
    "velocity levels, amp and pan modulation amounts, crossfade curves, glide (every mode is "
    "mono with glide). Pitch tables: STANDARD, NO PITCH and eight tables per instrument, "
    "as the original OS stores and plays them (measured). The controls of "
    "eps~ are offsets over the instrument, 0 plays it as stored.",
    "Effects: the instrument's effect runs as on the EPS-16 PLUS, with the ROM and OS of your "
    "EPS: put the two ROM dumps (U27 lower, U28 upper, 64 KB each, names ending .u27 / .u28, "
    "or both chips as one file eps16plus-rom.bin) and the OS 1.30 file (eps16plus-os.efe or the OS EFE as it is) into "
    "the library. A 68000 runs the effect's own driver code with the "
    "helpers of ROM and OS and an ES5510 (ESP) the effect program at the effect's rate (29.8, "
    "44.6 or 78.1 kHz). The wavesamples go to the effect by their output bus, bus 3 (aux) stays "
    "dry. Without the two files eps~ plays dry. Mod sources of the effect: bend, wheel, xctrl, "
    "pedal, sustain, pressure. The effects work as on the EPS: FX=INST plays the instrument's "
    "effect (saved with it), FX=BANK the bank effect (effect files load into it, SAVE BANK "
    "EFFECT writes it as a file), FX=ROM 1-13 the effects of the ROM, global and not saved: "
    "HALL REVERB, 44KHZ REVERB, ROOM REVERB, DUAL DELAYS, 44KHZ DELAYS, CHORUS+REVERB, "
    "PHASER+REVERB, FLANGER+REV, ROT. SPKR+REV, CHOR+REV+DDL, CMP+DIST+REV, DIST+CHO+REV, "
    "WAH+DIST+REV. A ROM effect edited becomes the bank effect. COPY CURRENT EFFECT copies "
    "what plays into the bank, or the bank effect into the instrument. FX mix (P2, encoder 5) "
    "blends the effect towards the voices without it: 127 as stored, 0 no effect.",
    "The output runs at Pd's sample rate, not at the 29.76 kHz of the EPS-16 PLUS. Up to 32 "
    "voices, 20 by default.",
]

DATA = [
    "Building needs no data. To play, put Ensoniq instruments into the folder eps beside your "
    "patch: single files (.efe from EpsLin, EnDiskEx or Chicken Translator) or whole disk "
    "images (.img from a floppy, an SD card of a ZuluSCSI or BlueSCSI, .ede and .eda from "
    "Giebler's tools, .gkh, .hfe floppy images of HxC and FlashFloppy, read only). The EPS, the "
    "EPS-16 PLUS and the ASR-10 share the format, tested so far with EPS-16 PLUS instruments.",
    "For eps.i~ two files are enough: eps~ (the external) and eps.i~.pd in a folder on Pd's "
    "search path.",
]

CREDITS = ("Credits: Modelled on the Ensoniq EPS-16 PLUS; ES5505 after MAME's es5506.cpp by "
           "Aaron Giles; file format after ConvertWithMoss by Juergen Mossgraber with help by "
           "Claude")

import eps_pages as PG                             # noqa: E402


def page_line(p):
    pid, title, area, cells = p
    names = " ".join(c[0] if c[2] != "-" else c[0] + "(-)" for c in cells if c)
    return f"{pid} {title}: {names}"


LAUNCHKEY = [
    "eps~ drives the Launchkey Mini MK4 itself (custom firmware, pads in Drum mode): the "
    "encoders, the pads and the display follow two layers, PLAY and EDIT. The pads have fixed "
    "meanings, the display shows what they do. The bottom right pad 51 is MODE in both layers: "
    "pressed, it switches PLAY and EDIT, blue in PLAY, purple in EDIT. On the switch the display shows the pads for 1.5 s.",
    "PLAY pads, as on the EPS: the browser starts at the top level (the library, the images "
    "as folders). 36 > and 44 < (cyan) go through the folder shown, nothing loads. 42 OPEN "
    "(green, bright on a folder): a folder: into it, a patch: load it. 50 EXIT (yellow): one "
    "level up. After each step the display shows where you are (the folder, what is "
    "selected). Also: 38 INIT (twice), 39 PAT> 47 PAT< (patch select, pink), 41 SMPL (red), "
    "46 SAVE (SAVE TO?: go to the folder with > < OPEN EXIT, SAVE again: a copy with a free "
    "name there, another pad: no), 48 SEL (held + OPEN: DELETE? the entry shown, SEL: yes, "
    "another pad: no, a folder only when empty), 51 MODE. 37 TRK> and 45 <TRK (orange): "
    "the track (1-16) that loads, plays on the keys and is edited, as do the Launchkey's Track < "
    "and Track > (CC 103 / 102 on channel 16, the Mini: Shift + Up / Down) in TRACK MODE and EDIT. SEL + SAVE: SAVE BANK TO? (the same, then the "
    "bank). OPEN on a bank loads it. The encoders: CC page 1 of the "
    "Launchkey is T1 TRACK (TRACK MODE: 1 volume, 2 pan, 3 / 4 SEND 1 / SEND 2 into the FX track's effects, 5 MIDI in, "
    "6 MIDI out, 7 SEND 3 into bus 1 of the EPS effect, 8 output: the bus, FX1 shown with what bus 1 does in the EPS effect (as on the TRACK page) of the selected track, the display shows TRK n and its instrument), page 2 is "
    "P1 PERFORM, page 3 is P2 PLAY.",
    "TRACK (INST pressed again, E1T): encoder 1 the track, 2 its MIDI channel (KEYS ONLY: "
    "only when selected), 3 volume, 4 pan, 5 output (WS BUS: as the wavesamples say, FX1: bus 1 of "
    "the EPS effect, DRY: the EPS effect's dry bus, AUX: past "
    "it, DAC 3-4 ...: onto Pd's DACs, as many pairs as Pd has), 6 effect on or off (off: dry, no sends). "
    "The sends (T1 TRACK, epsp) go after volume and pan, the track plays on as well: SEND 1 / SEND 2 into "
    "the FX track's effects (wet only), SEND 3 into bus 1 of the EPS effect, as the X input of the EPS-16 "
    "PLUS: a Waveboy +X effect with BUS 1 = EXTERNAL takes only the sends 3 on bus 1 (the voices on FX1 "
    "not), its BUS1 mix at 127 returns them wet only. Pan and output stay with the track and are saved in "
    "the bank (output: WS, FX1, DRY = BUS1, BUS3, AUX, a DAC pair as WS, a bank's BUS2 plays as WS), "
    "volume, sends and MIDI out with the performance (one of before: OUTPUT FX2 / FX3 become SEND 1 / 2 "
    "127, sends into FX1 / FX2 the output FX1).",
    "CMD: the commands of the area pad pressed last, as the EPS's COMMAND pages (the pad "
    "flashes): INST (SAVE INST, DELETE INST, SAVE BANK, DEL INST FX, AUTO SAMPLE, AUTO SMPL SETUP), LAYER (new, copy, delete "
    "layer), WAVE (new, copy, delete wavesample, truncate, the cross fades, loop longer, synth "
    "loop, convert rate, copy params), AMP (normalize, volume smooth, mix, merge, splice, fade "
    "in, fade out), LFO (clear, copy, replicate, reverse, invert, add, scale data). After FX or "
    "FX EDIT: the effect's (FX CMD). Encoder 1 chooses, CMD twice runs it. FILTER, PITCH and "
    "ENV1-3 have none: CMD dark.",
    "EDIT pads, top row: the areas INST LAYER WAVE PITCH FILTER AMP LFO and ENV1, bottom "
    "row: 44 ENV2, 45 ENV3, 46 L>, 47 FX, 48 FX EDIT, 49 CMD, 50 SMPL, 51 MODE. An area pad "
    "shows its first page, pressed again the next, after the last HOME: the patch name with "
    "the layer and wavesample above (L1 WS2), encoder 1 chooses the wavesample. EDIT starts "
    "at HOME. Colours: white, yellow, cyan, pink, lime, amber, sky, magenta (ENV1-3), bright "
    "while its page is shown. ENV1 ENV2 ENV3 select that envelope and page through it. L>: "
    "the next layer (after the last the first). A key played selects its wavesample (follow "
    "key). The encoders act on the page shown, whatever CC page the Launchkey is on: encoder "
    "n is cell n.",
    "The effect (FX and FX EDIT green, dark without ROM and OS). FX: E21 FX TYPE, pressed "
    "again the next type: OFF, ROM, DISK, INST (INST only if the instrument has an effect). "
    "ROM: encoder 1 chooses ROM 1-13. DISK is the bank effect, where effect files load: "
    "encoder 1 the folder (folders of the library and of images, e.g. WAVEBOY or "
    "PROFXL.HFE/MUSICAL EFX), encoder 2 the file. FX EDIT: E20 EFFECT, the effect's "
    "parameters eight at a time, VAR first, named by the effect loaded (in four letters, CH "
    "WET LEV 2 = CWL2), again: the next eight, then HOME. CMD after FX or FX EDIT: E22 FX CMD, "
    "encoder 1 "
    "chooses LOAD EFFECT (the file chosen on FX TYPE into the bank effect), COPY TO BANK, COPY "
    "TO INST, SAVE BANK EFFECT, DELETE INST EFFECT, CMD pressed twice runs it. The values as "
    "the EPS shows them.",
    "SMPL: the SAMPLE page E18 and INTO LAYER? (encoder 1: the layers, NEW LAYER), again: "
    "NEW SAMPLE? (NEW SAMPLE, NEW CHOP, REPLACE CHOP or "
    "REPLACE WS k of that layer), again: the level display with the settings (a setting "
    "turned stays shown until SMPL), again: record (from the threshold), again: stop, then ROOT "
    "KEY? (a key, or SMPL: C3). Any other pad cancels. Without an instrument it samples a new "
    "one. CHOP: the recording is cut at its transients (CHOP SENS 1-10 on encoder 5, CHOP "
    "LIMIT 2-32 pieces on encoder 6, the strongest cuts kept), the pieces lie on one key each "
    "from the root key up, all from the one sample with their own start and end, no loop. "
    "REPLACE CHOP deletes the layer's copies and what they copy first. After a wavesample command encoder 1 "
    "plays the old (left) or the new version (right), CMD (now green) keeps the one playing.",
    "The display: one small line (page, layer, wavesample), then two big lines of 10, the "
    "chosen option underlined, or a picture (envelope, filters, LFO). After a page change it "
    "shows the names of the 8 encoders. The values of the page go back to the encoders as CC "
    "(the firmware takes them). Pad colours: white = chosen, dimmed = there, dark = no "
    "function, red = sampling (flashing while recording), orange = old, green = new.",
    "The pages, encoders 1 to 8 ((-) = not there yet): " + " | ".join(page_line(p) for p in PG.PAGES) + ".",
    "The bare eps~ has the surface off (lk 1 switches it on). epscc and epspads, the controller "
    "layer and the pads of the other instruments, stay for patches of your own and the Bela.",
]

CONTROLS_INTRO = [
    "In the order of the editor: one heading per row, the same title as the row there, page k "
    "on the controller is row k. Each line: name (the label in the editor), range, CC number "
    "and what it does. Page 2 is P1 PERFORM of the Launchkey: the two filters, the filter "
    "envelope and the amp envelope. Page 3 is P2 PLAY: volume, transpose, wave position, "
    "filter envelope. The row MORE has no CC: the editor and the pads (patch select).",
]

HELP = {nm: T.CONTROLS[nm][6] for nm in T.CONTROLS}


def control_line(nm):
    lo, hi = rng(nm)
    cc = f", CC {CC[nm]}" if nm in CC else ""
    return f"{nm} ({E.label(nm)}) {lo}..{hi}{cc}: {HELP[nm]}"


import eps_edit_params as EP                       # noqa: E402

EDIT_INTRO = [
    "The rows below the controls edit the instrument (mouse only, message e). Each line: "
    "name (label) and range of the value as stored, what it is.",
]


def edit_line(nm):
    _, lbl, scope, _, lo, hi, kind, hlp = EP.P[nm]
    rng_ = "0..127" if scope in "pf" else f"{lo}..{hi}"
    return f"{nm} ({lbl}) {rng_}: {hlp}"


EPSP = [
    "[epsp.i~ <channel> <pads channel> <library>]: the performance version, eps.i~ plus plugins. "
    "16 tracks: 1-8 the EPS bank, 9-16 EPS instruments or plugins (juno, tx81z, poly800). "
    "plugin <name> [track] puts a plugin on track 9-16 (the selected one by default), plugin "
    "none removes it, loading an EPS instrument there replaces it. Each plugin track is an "
    "[epsp-slot k] inside: it makes the plugin only when it is loaded (only what plays costs "
    "CPU) and sends its audio back into eps~, so it has volume, pan, sends, its bus (FX1 DRY AUX) and "
    "the ESP effect like every track. The track's MIDI (its channel, or the keys when it is "
    "selected) goes to the plugin. Outputs: WS BUS and DRY put the plugin onto DRY, FX1 "
    "AUX onto that bus, effect off onto AUX, DAC pairs past the effect.",
    "PLUGINS, the first folder of the library in the browser (not on disk): JUNO, TX81Z, POLY800. "
    "OPEN on one puts it on the selected track (9-16 only) and shows its presets: juno its "
    "factory presets by name, tx81z A01-D32 (ROM) and I01-I32 (battery RAM), poly800 the "
    "programs 11-88. > < play the preset at once (OPEN as well), EXIT goes back. The track shows "
    "the plugin and its preset (TRK 10 JUNO STRINGS 2).",
    "The plugins are the bare externals (juno~, tx81zn~ with the ROM and battery RAM beside it, "
    "poly800~ with p8factory and its presets folder) on Pd's path, as bela-workstation installs "
    "them. EDIT (MODE) on a plugin track: pads 1-n the plugin's rows (as its editor and "
    "controller layer: juno PERFORM DCO ..., tx81z PERFORM (its macros - mod A is the brightness) then LEVEL/WAVE COARSE/FINE ... in the order of the Stereoping Synth Controller 81Z, poly800 PLAY FILTER ...), "
    "encoders 1-8 its parameters (n <name> <0-127>, the display shows the value as the plugin "
    "reports it), pad 15 CMD: INIT pressed twice (juno, tx81z), pad 16 MODE: back to TRACK "
    "MODE. SAVE on a plugin track (SAVE twice): its sound into its own user bank, on the slot "
    "chosen or stored last. The user banks lie in the project folder (the folder of the patch "
    "that holds epsp.i~, as for the instruments on their own: juno junouser-bank.syx, tx81z "
    "txuser-bank.syx, poly800 p8user-bank.txt), read when the plugin is made, written by SAVE, "
    "the first SAVE makes the file. The user slots are listed after the presets (juno USER "
    "11-78, tx81z and poly800 USER 01-64).",
    "Sampling a plugin: SAMPLE with INPUT TRACK 9-16 records that plugin dry (L+R) into the "
    "selected EPS track (1-16 without a plugin), the keys play the plugin meanwhile. AUTO "
    "SAMPLE (CMD after INST) does it by itself, for a plugin or an external instrument: encoder "
    "2 SOURCE (TRK 9-16 a plugin, EXT MIDI an instrument on MIDI), 3 LOW KEY, "
    "4 HIGH KEY, 5 SAMPLES (keys per layer, spread from low to high), 6 VEL LAYERS (1-8, the "
    "velocity range split evenly, each played with the top of its range: 41 84 127 for three), "
    "7 HOLD (key down), 8 RELEASE (the tail), CMD twice starts it. eps~ plays the plugin key by "
    "key, records every take, cuts the silence before and after, normalizes all takes with one "
    "gain (the velocity steps stay) and makes a new instrument on the selected track, named "
    "after the plugin's preset: one layer per velocity range, each sample on its root key and "
    "the keys up to the midpoints to its neighbours (autosample root bottom: from its root up "
    "to the next). AUTO SMPL SETUP (the next command, CMD twice also starts): encoder 2 EXT "
    "MIDI CH (the channel the notes go out on, outlet 3 to MIDI out), 3 EXT INPUT (INLET, IN 1, "
    "IN 2, IN 1+2: the audio of the external instrument), 4 LOOP (ON: a loop in the held part "
    "of every sample, its start where the data is most like its end, cross faded, LOOP UNTIL "
    "RELEASE so the recorded tail plays after the key, none where nothing fits), 5 KEY ZONE "
    "(AROUND the root or FROM ROOT up), 6 MAX SIZE (0.1-2.0 MB, 2.0 MB = the whole 1024K words "
    "of the EPS-16 PLUS: each take gets its share, longer ones are cut and faded), 7 RATE (the "
    "rate of SAMPLE). The display shows L2 C3 14/36, any pad cancels.",
    "The FX track: after track 16 (TRK> or Track >, before track 1 with Track <) the "
    "effects have a track of their own with three slots: TRACK MODE pad 1 EPS, "
    "pad 2 SEND 1, pad 3 SEND 2 (pad 10 <TRK back to track 16, pad 16 MODE). EPS is the EPS-16 PLUS "
    "effect of all EPS instruments (FX1 and FX2 as their wavesamples or OUTPUT say, plus the sends 3). "
    "It is one program with two inputs, the program decides what each bus does (CHORUS+REVERB: "
    "bus 1 chorus into the reverb, bus 2 only the reverb), so it is chosen by that: encoder 1 "
    "BUS 1 (what bus 1 does: CHO>REV, HALL, DDL ...), encoder 2 BUS 2 (only what goes with "
    "bus 1 in a program), encoder 3 the program if several fit (HALL REVERB, 44KHZ REVERB). It "
    "loads when the turning stops (a ROM effect plays as FX=ROM n, a file goes into the bank "
    "effect). The display: the program, 1 and 2 what the buses do. Encoder 4 INST FX: IGNORE "
    "(the effect stays when an instrument with an effect of its own loads) or FOLLOW (FX=INST), "
    "5 / 6 the level of bus 1 / 2 into the effect, 8 BYPASS (FX=OFF). SEND 1 and SEND 2 are an effect of "
    "epsp.i~ each, fed by the tracks' sends 1 / 2: encoder 1 the effect (NONE, "
    "SVERB: sverb~, VRS23: vrs23~ the Dynacord VRS 23 echo / reverb - Mac only - too heavy for the Bela, "
    "VRSECHO / VRSHALL: the minimal VRS 23 echo and reverb vrsm-echo~ / vrsm-hall~, light enough for the Bela, "
    "DEP5: dep5~ the Roland DEP-5 on its own firmware - Mac only for now (Gearmulator, a thread of its own, the ROM of your unit beside the "
    "externals, without it the slot stays silent), RE3: re3~ the Roland RE-3 Space Echo the same way - Mac only for now, D50REV: d50rev~ the reverb of d50~ (the 32 D-50 types), TAPEDLY: tapedelay~ Airwindows TapeDelay2, a tape echo, "
    "made when chosen), 2 its preset (sverb DEFAULT, "
    "AMBIENT, vrs23 DEFAULT, ECHO, REVERB, vrsecho DEFAULT, SLAP, LONG, vrshall DEFAULT, SMALL, LARGE, dep5 its 99 factory memories, re3 its 25, d50rev the 32 types, tapedly DEFAULT SLAP ECHO DUB WOBBLE LONG), 5 its level, 8 BYPASS. "
    "EDIT (pad 16) on the FX track: the pads are the pages of the slot, the encoders their "
    "parameters. EPS: page 1 MIX (the variation, the mixes and levels of the buses), then one "
    "page per part of the program as its parameter names tell (REVERB, CHORUS, DELAY, DIST, "
    "the sections A-D of the PARALLEFX effects ...), MOD (the modulation) last. SEND 1 / 2: their pages "
    "(sverb: REVERB, TONE, vrs23: FRONT, OUT, BBD, vrsecho: ECHO - TIME REGEN TONE RETURN DRY, vrshall: HALL - SIZE ..., dep5: ALGO, REVERB, CHO DLY, EQ - the values in the unit's steps, BALANCE always 100, re3: RE-3 - MODE WARMTH ECHO RATE INTENSITY REVERB INPUT, d50rev: D-50 - TYPE BALANCE LEVEL, tapedly: TAPE - TIME REGEN FREQ RESO FLUTTER MIX). Pad 15 CMD shows a command, encoder 1 chooses (EPS: SAVE EFFECT, "
    "COPY TO INST, INIT - SEND 1 / 2: INIT), CMD again runs it. A performance keeps the FX track (the "
    "EPS program, levels, INST FX, SEND 1 and 2 with their values). The presets are wet only "
    "(sverb dry 0, vrs23 mix 127, vrsecho / vrshall DRY 0): the dry signal comes through the tracks.",
    "PERFS, the other fixed folder at the top of the browser: the performances, text files "
    "<NAME>.PRF in the library's folder PERFS. A performance keeps the bank loaded last (tracks "
    "1-8 and its effect), the instruments of the other tracks, the plugins with their presets, "
    "and every track's volume, pan, MIDI in and out, output, effect on/off, and the track "
    "selected. SAVE TO? -> PERFS, SAVE: a new one (PERF01 ...), OPEN on one loads it. Messages: "
    "perfsave [name], perfload <name>.",
]


def main():
    rows = [(f"{title}  {E.cc_text([n for n in names if n])}".replace(":", ""), [n for n in names if n])
            for title, names in E.ROWS]
    H.write([os.path.normpath(os.path.join(HERE, "..", "pd", f)) for f in FILES],
            title=TITLE, subtitle=SUBTITLE, obj=OBJ, credits=CREDITS,
            sections=[("text", OBJ, OBJECT), ("text", "epsp.i~ (performance)", EPSP), ("text", "Editor", EDITOR),
                      ("text", "Launchkey", LAUNCHKEY),
                      ("lines", "Inlet", INLETS), ("lines", "Outlets", OUTLETS),
                      ("text", "Library and saving", PRESETS),
                      ("text", "Sampling", SAMPLING),
                      ("text", "Wavesample commands", COMMANDS),
                      ("lines", "Messages", MESSAGES), ("text", "The instrument", ABOUT),
                      ("text", "Data files", DATA),
                      ("controls", CONTROLS_INTRO, rows, control_line),
                      ("controls", EDIT_INTRO, [(t, [n for n in ns if n]) for t, ns in EP.ROWS_LEFT + EP.ROWS_RIGHT],
                       edit_line, "Instrument rows")])


if __name__ == "__main__":
    main()
