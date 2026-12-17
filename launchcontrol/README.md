# Launch Control XL 3

The Novation Launch Control XL 3 (LCXL3) is the second surface of eps~ / epsp, next to the
Launchkey (`launchkey/`). It runs with Novation's stock firmware: the host takes it over in
**DAW mode** on its DAW port, as the programmer's reference describes. Nothing to flash.

**One surface at a time.** eps~ is controlled either by the Launchkey or by the LCXL3, never
by both: `surface launchkey` (default) or `surface lcxl3`. With `lcxl3` the Launchkey is only a
keyboard: eps~ takes its notes, pitch bend and mod wheel and ignores its pads, encoders and
display (no pad colours, no display messages go to it).

Status: planned. Nothing here is built yet.

## The device

| Part | |
|---|---|
| Faders | 8 × 60 mm |
| Encoders | 24 endless, 3 rows of 8, an RGB LED each |
| Buttons | 16 below the faders (2 rows of 8), RGB |
| Others | Shift, Mode, Page ▲ ▼, Track ◄ ►, Play, Record, Solo/Arm, Mute/Select |
| Display | OLED 128 × 64, 1 bit |
| MIDI | USB (ports MIDI, DAW, to DIN Out, to DIN Out 2), DIN In, Out, Out 2/Thru |

## Protocol (programmer's reference v1.0)

All on the **DAW port** (Mac: `LCXL3 DAW In` / `LCXL3 DAW Out`; Bela: the second
subdevice of the card, probably `hw:X,0,1`, opened with `bela_setMidi` – to check).

| What | Message |
|---|---|
| SysEx header | `F0 00 20 29 02 15` + command |
| DAW mode on / off | `9F 0C 7F` / `9F 0C 00` (or SysEx `02 7F` / `02 00`) |
| Faders | CC 5–12, channel 16; pickup is always on in DAW mode |
| Encoders, absolute | CC 13–36, channel 16 (row 1: 13–20, row 2: 21–28, row 3: 29–36) |
| Encoders, relative | on per row: `B6 45 7F` (row 1), `B6 48 7F` (row 2), `B6 49 7F` (row 3); CC 77–84, 85–92, 93–100; 64 = rest, above = clockwise |
| Buttons | channel 1 (numbers: to record from the device); Shift: CC 63 on channel 7 |
| LED, palette | `B0 <index> <colour>` |
| LED, RGB | `F0 00 20 29 02 15 01 53 <index> <r> <g> <b> F7` (buttons and encoder LEDs, not Shift) |
| Display layout | `F0 00 20 29 02 15 04 <target> <config> F7`; target 5–12 faders, 13–36 encoders, 53 stationary, 54 overlay; config bits 0–4 the arrangement (1 name + value, 2 title + name + value, 3 title + 8 encoder names, 4 name + number; 0 off, 31 show), bit 6 / bit 5 automatic display on change / touch |
| Display text | `F0 00 20 29 02 15 06 <target> <field> <ASCII> F7` |
| Display bitmap | `F0 00 20 29 02 15 09 <32 stationary / 33 overlay> <64 rows × 19 bytes, 7 bits each> F7`; the next one only after the answer `… 09 7F` |

No flashing or pulsing in the device: the host blinks an LED by sending its colour and black
in turn (from the same timer that drives the Launchkey's waiting pads).

## Layout in eps~ / epsp (plan)

The faders are **always** the volume of eight tracks: of 1–8 or of 9–16, the group of the
track selected, in TRACK and in EDIT.

**TRACK ↔ EDIT:** *DAW Control* (Solo/Arm) = EDIT of the selected track, *DAW Mixer*
(Mute/Select) = back to TRACK. If the button alone sends nothing in DAW mode, it is Mode + the
button: the device reports its mode as CC 30 on channel 7 (1 DAW Mixer, 2 DAW Control) and
eps~ follows it. eps~ sets the device's mode with the same CC (`B6 1E 01` / `B6 1E 02`) when
it changes the layer itself. A Custom Mode chosen by mistake (CC 30 = 6 and higher) leaves DAW
mode: eps~ shows `DAW MODE?` until Mixer or Control is chosen again. To check on the device:
the encoders and faders send the same CCs in both DAW modes.

### TRACK MODE

The encoders are always the mixer of the tracks, one column per track, never sound
parameters.

| Control | |
|---|---|
| Buttons, top row | select track 1–8: faders and encoders become the columns of tracks 1–8 |
| Buttons, bottom row | select track 9–16: faders and encoders become the columns of tracks 9–16 |
| Display | `TRACK 12` with the instrument's name, small `9–16` (the group under the fingers) |
| Encoders, page 1 | row 1 SEND 1, row 2 SEND 2, row 3 SEND 3 |
| Encoders, page 2 | row 1 PAN, row 2 MIDI IN, row 3 MIDI OUT |
| Encoders, page 3 | row 1 OUTPUT |
| Page ▲ ▼ | encoder page before / after (no wrap) |
| Track ◄ ► | browser `<` `>`: through the folder shown, nothing loads |
| Play | browser OPEN: into a folder, or load the patch into the selected track |
| Shift + Play | browser EXIT: one level up (the top: the library, images as folders) |
| Record | SMPL |

Example: button 3 (`TRACK 3`), ◄ ► to `HD0 / PADS`, Play opens it, ◄ ► to the instrument,
Play loads it into track 3; Shift + Play goes back up.

**Shift layer** (Shift held: the 16 buttons, only those used lit): SAVE, SEL, INIT, PAT < >,
CMD, FX track, LOCAL (exact places: after the recording). SAVE asks twice as before: Shift +
SAVE shows `SAVE TO?`, navigate with ◄ ► / Play / Shift + Play, Shift + SAVE again stores.

### EDIT

| Control | |
|---|---|
| Buttons, top row | INST LAYER WAVE PITCH FILTER AMP LFO ENV1 (as the Launchkey pads 36–43) |
| Buttons, bottom row | ENV2 ENV3 L> FX FX-EDIT CMD SMPL, the last free (as pads 44–50) |
| Encoders | three pages of the area at once: row 1 the page chosen, rows 2 and 3 the next two |
| Page ▲ ▼ | moves the rows by one page |
| Track ◄ ► | the track before / after, staying in EDIT |
| Faders | volume of the group of the track edited |

### Colours

The scheme of the Launchkey (`common/tools/ctpads.py`, the areas' colours), all at full
brightness; unused buttons and encoders dark. The encoder LEDs take the colour of the area
of their row, so the three rows show which pages lie under the fingers.

### Display

Stationary: the context (track, L / WS, area) and the patch or page name. Turning an encoder:
the parameter's name and value large (overlay); in ENV1–3, FILTER and LFO the curve as a
bitmap (the Launchkey's drawings, `common/gfx/lkgfx.h`, converted to rows of 7-bit bytes).

## Measured (Peter's device, 2026-12-16)

| Control | Sends (DAW mode) | LED index (RGB SysEx works) |
|---|---|---|
| Buttons, top row 1–8 | CC 37–44, channel 1, 127 / 0 | 37–44 |
| Buttons, bottom row 1–8 | CC 45–52, channel 1, 127 / 0 | 45–52 |
| Solo/Arm, Mute/Select | CC 65, 66, channel 1 (alone, without Mode) | 65, 66 |
| Page ▲ ▼ | CC 106, 107, channel 1 | 106, 107 |
| Track ◄ ► | CC 103, 102, channel 1 | 103, 102 |
| Play, Record | CC 116, 118, channel 1 | 116, 118 |
| Shift | CC 63, channel 7 | – |
| Mode | nothing | – |
| Encoder rings | – | 13–36, rows red / green / blue ok |
| Faders 1–8 | CC 13–20, channel 16 (DAW Mixer) | |
| Encoders, row 1 absolute | CC 13–20, channel 16: **the same CCs as the faders** | |
| Encoders, rows 1, 2, 3 relative | CC 77–84, 85–92, 93–100, channel 16 (64 = rest) | |

- All button LEDs take RGB in DAW Mixer and DAW Control.
- Device mode: Mode + Solo/Arm reports CC 30 = 2 and CC 31 = 2 (channel 7), Mode + Mute/Select
  1 and 1; `B6 1E 01|02` from the host switches it visibly and is echoed. DAW mode on is echoed
  (`9F 0C 7F`, CC 30). DAW mode off: the device reports CC 30 = 6 (Custom Mode 1).
- Display: arrangements 1, 2, 3 (stationary 53), overlay 54 and an encoder's own text while
  turning (target 13, config 62) all show.
- The top row must therefore always be relative. Row ID 45h works. **Every device mode change
  (DAW Mixer / Control) drops the relative setting of row 1**: the driver sends the three rows
  again about 150 ms after each mode report (CC 30), measured: then row 1 is relative again.
- Device inquiry (`F0 7E 7F 06 01 F7`) answers `F0 7E 00 06 02 00 20 29 48 01 00 01 01 02 0C 1B
  F7` (family 48 01; version bytes 01 02 0C 1B).
- Bitmap with the reference's targets 20h / 21h: nothing (the firmware takes only 53 / 54, see
  below).
- Still to check (in the driver test): the faders in DAW Control (the run captured encoders).

## Firmware (1.2, build 1563.1282)

Captured from Components' reinstall (MIDI Monitor, spy on `LCXL3 BL MIDI In`); same container as
the Launchkey Mini MK4 (`maltepeter2000/launchkey_firmware`, `tools/lkfw.py`): CRC ok, round trip
byte-identical; ARM image at 0x08008000, 131 687 bytes. The image is Novation's and is not in
this repo.

DAW SysEx handler at 0x080238DC (`F0 00 20 29 02 15 <cmd> …`): cmd `04` display layout, `06`
text, `09` bitmap, `6F` bitmap on the stationary display.

**Bitmap** (function 0x0801253C): the target is **53 (`35h`, stationary) or 54 (`36h`,
overlay)**, not 20h / 21h as the reference prints; at least 1216 data bytes, 64 rows of 19
bytes, 7 bits each, bit 6 = the leftmost pixel. `F0 00 20 29 02 15 6F <1216 bytes> F7` is the
same for target 53. The answer `F0 00 20 29 02 15 09 F7` comes once the display has taken the
picture. Test: `python3 launchcontrol/tools/lcxl3_test.py` (step 10).

**Tested on the device (2026-12-17): the picture shows** with `09` to 53, `09` to 54 and `6F`,
the line at the left edge (bit 6 = leftmost pixel). The test picture has no right edge.

## Automated test: tools/lcxl3_test.py

On the Mac, with Pd closed (it would hold the port): `pip3 install mido python-rtmidi`, then
`python3 launchcontrol/tools/lcxl3_test.py`. It finds the DAW port, switches DAW mode on,
names each control to press or move, lights the LEDs and asks y / n, writes texts and a test
picture to the display, measures the picture's answer, and writes `lcxl3-report.txt`,
`lcxl3-report.json` and `lcxl3-log.txt` here (not in git). `--list` shows the ports,
`--steps 5,6` runs only some steps, `--dry` runs without a device.

## First test: lcxl3probe.pd

`lcxl3probe.pd` (from `tools/gen_probe.py`) checks whether the device can be driven as
planned. Pd > Preferences > MIDI: the LCXL3's **DAW** port as the first input and output
device. Then click, top left to right:

1. `daw 1` (DAW mode), `rel 1` (relative encoders). Press every button once, also Shift,
   Page, Track, Play, Record, Solo/Arm, Mute/Select, Mode + Solo/Arm, Mode + Mute/Select; move
   every fader and turn the encoders of each row. Pd's window shows `LCXL3: cc <value>
   <number> <channel>`, `note ...`, `sysex ...`.
2. `mode 1` / `mode 2`: does the device follow (DAW Mixer / DAW Control)?
3. `rgball ...`: which LEDs light, in colour? The index box lights one index white, the palette
   box sets it from the palette.
4. `layout 53 1|2|3`, the field boxes, `layout 53 31`: text on the display.
5. `bitmap`: a frame, bars in the middle and a line at the left edge if the first pixel of a
   byte is its bit 6 (at x 6 if it is bit 0). The device should answer `sysex 240 0 32 41 2 21
   9 127 ...`.
6. `write`: saves everything received as `lcxl3-log.txt` next to the patch.

## To do

1. Record the buttons' numbers (and whether Solo/Arm, Mute/Select, Page, Track, Play, Record
   send in DAW mode alone, and whether these light in colour or only on / off) with a MIDI monitor; CC 30 on channel 7 when switching DAW Mixer / DAW
   Control, and whether the encoders' CCs change between them.
2. eps~: split `eps::Surface` into the logic (areas, pages, commands) and two drivers
   (Launchkey, LCXL3); `surface launchkey|lcxl3`.
3. LCXL3 driver: DAW mode, relative encoders, LEDs, display text and bitmaps.
4. Test on the Mac, then on the Bela (DAW port).
