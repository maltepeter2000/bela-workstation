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

The faders are **always** the volume of the eight tracks of the group shown (1–8 or 9–16),
in TRACK and in EDIT. The group follows the track selected.

### TRACK MODE

| Control | |
|---|---|
| Track ◄ ► | the track before / after (after 16: the FX track) |
| Buttons, top row | select track 1–8 of the group; the selected track's button again: **EDIT** of that track |
| Buttons, bottom row | `<` `>` OPEN EXIT SAVE SEL CMD **MODE** (browser as on the EPS) |
| Encoders, page 1 | row 1 SEND 1, row 2 SEND 2, row 3 SEND 3 of the 8 tracks |
| Encoders, page 2 | row 1 PAN, row 2 MIDI IN, row 3 MIDI OUT |
| Encoders, page 3 | row 1 OUTPUT |
| Page ▲ ▼ | encoder page |
| Record | SMPL |
| Play | free (proposal: MOD matrix) |

### EDIT

| Control | |
|---|---|
| Buttons, top row | INST LAYER WAVE PITCH FILTER AMP LFO ENV1 (as the Launchkey pads 36–43) |
| Buttons, bottom row | ENV2 ENV3 L> FX FX-EDIT CMD SMPL **MODE** (as pads 44–51) |
| Encoders | three pages of the area at once: row 1 the page chosen, rows 2 and 3 the next two |
| Page ▲ ▼ | moves the rows by one page |
| Track ◄ ► | the track before / after, staying in EDIT |
| Faders | volume, as in TRACK |

**TRACK ↔ EDIT with the device's own modes:** Mode + Mute/Select (*DAW Mixer*) = TRACK,
Mode + Solo/Arm (*DAW Control*) = EDIT. The device reports the mode it is in as CC 30 on
channel 7 (1 DAW Mixer, 2 DAW Control); eps~ follows it. The other way round, eps~ sets the
device's mode with the same CC (`B6 1E 01` / `B6 1E 02`) when it changes the layer itself
(the selected track's button pressed again, MODE). A Custom Mode chosen by mistake (CC 30 = 6
and higher) leaves DAW mode: eps~ shows `DAW MODE?` until Mixer or Control is chosen again.
MODE (bottom right, the same place as the Launchkey's pad 51) stays as a one-press shortcut.
To check on the device: the encoders and faders send the same CCs in both DAW modes.

### Colours

The scheme of the Launchkey (`common/tools/ctpads.py`, the areas' colours), all at full
brightness; unused buttons and encoders dark. The encoder LEDs take the colour of the area
of their row, so the three rows show which pages lie under the fingers.

### Display

Stationary: the context (track, L / WS, area) and the patch or page name. Turning an encoder:
the parameter's name and value large (overlay); in ENV1–3, FILTER and LFO the curve as a
bitmap (the Launchkey's drawings, `common/gfx/lkgfx.h`, converted to rows of 7-bit bytes).

## To do

1. Record the buttons' numbers (and whether Solo/Arm, Mute/Select, Page, Track, Play, Record
   send in DAW mode) with a MIDI monitor; CC 30 on channel 7 when switching DAW Mixer / DAW
   Control, and whether the encoders' CCs change between them.
2. eps~: split `eps::Surface` into the logic (areas, pages, commands) and two drivers
   (Launchkey, LCXL3); `surface launchkey|lcxl3`.
3. LCXL3 driver: DAW mode, relative encoders, LEDs, display text and bitmaps.
4. Test on the Mac, then on the Bela (DAW port).
