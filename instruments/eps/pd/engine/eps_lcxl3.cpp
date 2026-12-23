// eps_lcxl3 — the Launch Control XL 3 surface of eps; see eps_lcxl3.h.
#include "eps_lcxl3.h"

#include <algorithm>
#include <cstring>

namespace eps {

namespace {
const uint8_t kHdr[] = {0xF0, 0x00, 0x20, 0x29, 0x02, 0x15};
Lcx3::Bytes sysex(std::initializer_list<int> body) {
    Lcx3::Bytes b(kHdr, kHdr + sizeof kHdr);
    for (int v : body) b.push_back(uint8_t(v & 0x7F));
    b.push_back(0xF7);
    return b;
}
std::string num(int v) { return std::to_string(v); }

// CCs of the device (DAW mode)
constexpr int kPadTop = 37;                      // channel 1, the bottom row follows at 45
constexpr int kPageUp = 106, kPageDown = 107, kTrackLeft = 103, kTrackRight = 102;
constexpr int kPlay = 116, kRecord = 118;
constexpr int kShift = 63, kModeReport = 30;     // channel 7
// the buttons under the DAW CONTROL / DAW MIXER labels (Solo/Arm, Mute/Select): one press each
constexpr int kDawControl = 65, kDawMixer = 66;
constexpr int kFader = 5, kRel = 77;             // channel 16 (faders CC 5-12, measured on the Bela 2026-12-21)
}  // namespace

Lcx3::Bytes Lcx3::dawOn() { return {0x9F, 0x0C, 0x7F}; }
std::vector<Lcx3::Bytes> Lcx3::relativeRows() { return {{0xB6, 0x45, 0x7F}, {0xB6, 0x48, 0x7F}, {0xB6, 0x49, 0x7F}}; }
Lcx3::Bytes Lcx3::deviceMode(Mode m) { return {0xB6, uint8_t(kModeReport), uint8_t(m == Edit ? 2 : 1)}; }
Lcx3::Bytes Lcx3::led(int index, int r, int g, int b) { return sysex({0x01, 0x53, index, r, g, b}); }
Lcx3::Bytes Lcx3::layout(int target, int config) { return sysex({0x04, target, config}); }
Lcx3::Bytes Lcx3::text(int target, int field, const std::string &s) {
    Bytes b(kHdr, kHdr + sizeof kHdr);
    b.push_back(0x06);
    b.push_back(uint8_t(target));
    b.push_back(uint8_t(field));
    for (char c : s) b.push_back(uint8_t(c >= 32 && c < 127 ? c : '?'));
    b.push_back(0xF7);
    return b;
}

std::vector<Lcx3::Bytes> Lcx3::start() {
    std::vector<Bytes> v{dawOn(), deviceMode(mode)};
    for (auto &r : relativeRows()) v.push_back(r);
    return v;
}

std::vector<Lcx3::Bytes> Lcx3::poll(double nowMs) {
    if (resendAt_ < 0 || nowMs < resendAt_) return {};
    resendAt_ = -1;
    return relativeRows();
}

int Lcx3::findMenu(const char *id) {
    for (int i = 0; i < kLcxMenuCount; i++)
        if (!std::strcmp(kLcxMenus[i].id, id)) return i;
    return -1;
}

int Lcx3::firstEnvPad() {
    for (int i = 0; i < 16; ++i)
        if (!std::strcmp(kLcxPads[i], "ENV")) return i;
    return 0;
}

int Lcx3::padMenu(int pad) const {
    if (pad < 0 || pad >= 16) return -1;
    if (fxTrack >= 0) {                              // an effect track: the FX pad = FX TRACK, FX EDIT
        const char *q = kLcxPads[pad];
        return !std::strcmp(q, "FX") ? findMenu("FXTRK") : !std::strcmp(q, "FXEDIT") ? findMenu("FXEDIT") : -1;
    }
    const char *p = kLcxPads[pad];
    if (!*p) return -1;
    if (!std::strcmp(p, "PERFORM")) return findMenu(instType == Transwave ? "PT" : "PS");
    return findMenu(p);
}

void Lcx3::openMenu(int m, Out &o) {
    if (m < 0) return;
    menu = m;
    legend = 0;
    o.acts.push_back("@menu");
}

Lcx3::Out Lcx3::modeChange(Mode m) {
    Out o;
    if (cmdOpen) {
        cmdOpen = false;
        o.acts.push_back("@cmd cancel");
    }
    if (m != mode) {
        mode = m;
        if (m != Track) efx = 0;
        if (keys) { keys = false; keysDown = 0; o.acts.push_back("@keys 0"); }   // (KEYS belongs to EDIT)
        o.acts.push_back("@mode");
    }
    return o;
}

Lcx3::Out Lcx3::pad(int i, bool down) {
    Out o;
    if (holdKeys && i >= 0 && i < 16) {               // the mode's button held: the pads are keys
        if (down) keysDown |= 1u << i; else keysDown &= ~(1u << i);
        o.acts.push_back("@hnote " + num(i) + (down ? " 1" : " 0"));   // (the host: its note in the track's scale)
        return o;
    }
    if (mode == Edit && !shift && !cmdOpen && i == kKeysPad) {   // KEYS on / off
        if (!down) return o;
        keys = !keys;
        keysDown = 0;
        o.acts.push_back(std::string("@keys ") + (keys ? "1" : "0"));
        return o;
    }
    if (mode == Edit && keys && !shift && i >= 0 && i < kKeysPad) {   // a key: note on / off
        if (down) keysDown |= 1u << i; else keysDown &= ~(1u << i);
        o.acts.push_back("@key " + num(i) + (down ? " 1" : " 0"));
        return o;
    }
    if (!down) return o;
    if (mode == Track) {
        o.acts.push_back((shift ? "@tracksettings " : "@track ") + num(i));
        if (!shift) track = i;
        return o;
    }
    if (plugRows > 0) {                              // a plugin track: the pads are its rows
        if (!shift && i < plugRows) {
            plugRow = i;
            o.acts.push_back("@plugrow " + num(i));
        }
        return o;
    }
    const int m = padMenu(i);
    if (m < 0) return o;
    if (cmdOpen) {                                   // a menu pad leaves the command page
        cmdOpen = false;
        o.acts.push_back("@cmd cancel");
        if (!shift) {
            openMenu(m, o);
            lastPad_ = i;
            return o;
        }
    }
    const char *p = kLcxPads[i];
    const bool isEnv = !std::strcmp(p, "ENV");
    if (isEnv) {
        const int e = i - firstEnvPad();             // the three ENV pads = ENV1-3
        if (e != env || m != menu) {
            env = e;
            o.acts.push_back("@env " + num(e));
            lastPad_ = -1;                           // a new envelope: its menu first
        }
    }
    if (shift) {
        if (m != menu) openMenu(m, o);
        cmdOpen = true;
        o.acts.push_back(std::string("@cmd open ") + kLcxMenus[m].id);
        lastPad_ = i;
        return o;
    }
    if (m == menu && lastPad_ == i) {                // again: row 1, 2, 3, then the menu
        legend = (legend + 1) % 4;
        o.acts.push_back(legend ? "@legend " + num(legend) : "@menu");
    } else {
        openMenu(m, o);
    }
    lastPad_ = i;
    return o;
}

Lcx3::Out Lcx3::button(int cc, bool down) {
    Out o;
    const bool up = cc == kPageUp, left = cc == kTrackLeft;
    const int d = (up || left) ? -1 : 1;
    if (cc == kDawMixer && (down ? shift : efxHeld_)) {   // Shift + DAW MIXER: the effects page
        if (!down) { efxHeld_ = false; return o; }
        efxHeld_ = true;
        if (mode != Track) {
            o = modeChange(Track);
            o.midi.push_back(deviceMode(Track));
            resendAt_ = now_ + kRowResendMs;
            efx = 1;
        } else efx = efx ? 0 : 1;
        o.acts.push_back("@efx");
        return o;
    }
    if (efx && (cc == kDawMixer || cc == kDawControl)) {   // the effects page: either closes it
        if (!down) return o;                         // (Peter 2026-12-23), DAW CONTROL into EDIT
        if (cc == kDawControl) {
            o = modeChange(Edit);
            o.midi.push_back(deviceMode(Edit));
            resendAt_ = now_ + kRowResendMs;
        }
        efx = 0;
        o.acts.push_back("@efx");
        return o;
    }
    if ((cc == kDawMixer && mode == Track) || (cc == kDawControl && mode == Edit)) {
        // the button of the mode one is in: held, the pads play notes (TRACK: the browser's
        // choice heard in the preview slot)
        holdKeys = down;
        keysDown = 0;
        o.acts.push_back(std::string("@hold ") + (down ? "1" : "0"));
        return o;
    }
    if (cc == kPlay) {
        if (mode == Edit && !cmdOpen) {
            o.acts.push_back(std::string("@trigger ") + (down ? "1" : "0"));
            return o;
        }
        if (!down) return o;
        if (mode == Track) o.acts.push_back(shift ? "@up" : "@open");
        else if (shift) {
            cmdOpen = false;
            o.acts.push_back("@cmd cancel");
        } else o.acts.push_back(status.cmd >= 2 ? "@cmd keep" : "@cmd run");
        return o;
    }
    if (!down) return o;
    switch (cc) {
        case kPageUp: case kPageDown:
            if (mode == Track && holdKeys) {         // the keys' octave
                keysOct = std::clamp(keysOct - d, -3, 3);
                o.acts.push_back("@keysoct " + num(keysOct));
            } else if (mode == Track && efx && !shift) {   // the effects page: FX 1/2, INSERT 1/2
                const int p = std::clamp(efx + d, 1, 3);
                if (p != efx) { efx = p; o.acts.push_back("@efx"); }
            } else if (mode == Track) {
                if (shift) o.acts.push_back("@patchsel " + num(d));
                else {
                    const int p = std::clamp(mixPage + d, 0, kLcxMixerCount - 1);
                    if (p != mixPage) {
                        mixPage = p;
                        o.acts.push_back("@mixpage");
                    }
                }
            } else if (cmdOpen) o.acts.push_back("@cmd group " + num(d));
            else if ((keys || holdKeys) && !shift) { // KEYS: the octave
                keysOct = std::clamp(keysOct - d, -3, 3);
                o.acts.push_back("@keysoct " + num(keysOct));
            }
            else if (shift) o.acts.push_back("@layer " + num(d));
            break;
        case kTrackLeft: case kTrackRight:
            if (mode == Track) o.acts.push_back("@browse " + num(d));
            else if (cmdOpen) o.acts.push_back(left ? "@cmd old" : "@cmd new");
            else if (shift) o.acts.push_back("@ws " + num(d));
            else o.acts.push_back("@trackstep " + num(d));   // the host keeps track (and FX 1 / 2)
            break;
        case kDawControl: case kDawMixer: {         // EDIT / TRACK with one press (no Mode button)
            const Mode m = cc == kDawControl ? Edit : Track;
            Out c = modeChange(m);
            c.midi.push_back(deviceMode(m));         // the device follows (its own mode, its LEDs)
            resendAt_ = now_ + kRowResendMs;         // a mode change sets row 1 back to absolute
            return c;
        }
        case kRecord:
            if (mode == Track) o.acts.push_back(shift ? "@trkcmd" : "@save");
            else if (status.canSample) o.acts.push_back(shift ? "@recopt" : "@sample");
            break;
        default: break;
    }
    return o;
}

Lcx3::Out Lcx3::encoder(int row, int enc, int delta) {
    Out o;
    if (!delta) return o;
    if (mode == Track) {
        o.acts.push_back(std::string(shift ? "@mixs " : "@mix ") + num(row) + " " + num(group() * 8 + enc) + " " + num(delta));
        return o;
    }
    if (plugRows > 0 && !cmdOpen) {
        if (plugCell[row * 8 + enc]) o.acts.push_back("@plug " + num(row) + " " + num(enc) + " " + num(delta));
        return o;
    }
    if (cmdOpen) {
        if (row == 0 && enc == 0) o.acts.push_back("@cmd pick " + num(delta));
        else o.acts.push_back("@cmd arg " + num(row) + " " + num(enc) + " " + num(delta));
        return o;
    }
    if (cell(row, enc).kind == 0) return o;
    // Shift: the fine value (sample and loop points: single samples; Peter 2026-12-23)
    o.acts.push_back(std::string(shift ? "@cells " : "@cell ") + num(row) + " " + num(enc) + " " + num(delta));
    return o;
}

Lcx3::Out Lcx3::input(int status_, int d1, int d2, double nowMs) {
    const int type = status_ & 0xF0, ch = status_ & 0x0F;
    now_ = nowMs;
    if (type != 0xB0) return {};
    if (ch == 6) {
        if (d1 == kShift) shift = d2 > 0;
        else if (d1 == kModeReport) {
            resendAt_ = nowMs + kRowResendMs;        // the device dropped row 1's relative setting
            if (d2 == 1) return modeChange(Track);
            if (d2 == 2) return modeChange(Edit);
            Out o;
            if (d2 >= 6) o.acts.push_back("@dawlost");
            return o;
        }
        return {};
    }
    if (ch == 15) {
        if (d1 >= kRel && d1 < kRel + 24) return encoder((d1 - kRel) / 8, (d1 - kRel) % 8, d2 - 64);
        if (d1 >= kFader && d1 < kFader + 8) {
            Out o;
            const int k = d1 - kFader;
            if (mode == Edit && faderEdit && !cmdOpen) o.acts.push_back("@fader " + num(k) + " " + num(d2));
            else o.acts.push_back("@vol " + num(group() * 8 + k) + " " + num(d2));
            return o;
        }
        return {};
    }
    if (ch == 0) {
        if (d1 >= kPadTop && d1 < kPadTop + 16) return pad(d1 - kPadTop, d2 > 0);
        return button(d1, d2 > 0);
    }
    return {};
}

namespace {
struct Col { const char *menu; Lcx3::Rgb c; };
const Col kCols[] = {
    {"INST", {100, 100, 100}}, {"LAYER", {110, 90, 0}}, {"WAVE", {0, 100, 110}}, {"PITCH", {127, 50, 0}},
    {"FILTER", {127, 0, 0}}, {"AMP", {0, 110, 0}}, {"LFO", {110, 0, 110}}, {"ENV", {0, 30, 127}},
    {"FX", {60, 0, 127}}, {"FXEDIT", {60, 0, 127}}, {"FXTRK", {100, 0, 127}}, {"PS", {127, 110, 60}}, {"PT", {127, 110, 60}},
    {"MOD", {0, 110, 80}}, {"SAMPLE", {127, 0, 30}}, {"SAMPLEOPT", {127, 0, 30}},
};
Lcx3::Rgb colourOf(const char *menu) {
    for (const auto &c : kCols)
        if (!std::strcmp(c.menu, menu)) return c.c;
    return {40, 40, 40};
}
Lcx3::Rgb dim(Lcx3::Rgb c, int div) { return {c.r / div, c.g / div, c.b / div}; }
const Lcx3::Rgb kKeysIdle = {40, 18, 0};        // pad 16 (KEYS) off: dim orange; on: bright
}  // namespace

void Lcx3::colours(const Status &st, Rgb pads[16], Rgb rings[24]) const {
    if (mode == Track) {
        for (int i = 0; i < 16; i++) pads[i] = i == track ? Rgb{0, 127, 0} : Rgb{12, 12, 12};
        static const Rgb kRow[3] = {{127, 0, 0}, {0, 127, 0}, {0, 0, 127}};
        // the effects' colours: FX 1 / FX 2 on the effects page and on SEND 1 / SEND 2, INSERT 1 /
        // INSERT 2 on page 2 and on the mixer's INSERT rows (row 3 of the page: half bright)
        const bool sends = !std::strcmp(kLcxMixer[mixPage].id, "S1"), ins = !std::strcmp(kLcxMixer[mixPage].id, "S2");
        for (int r = 0; r < 3; r++)
            for (int e = 0; e < 8; e++) {
                bool on;
                Rgb c = kRow[r];
                if (efx) {
                    on = (efxRings >> (r * 8 + e) & 1) != 0;
                    const Rgb a = efx <= 2 ? kFx1Col : kIns1Col, b = efx <= 2 ? kFx2Col : kIns2Col;
                    c = r == 0 ? a : r == 1 ? b
                      : efx <= 2 ? dim(e < 4 ? a : b, 2)
                      : e == 0 ? kRow[0] : dim(e == 1 ? a : b, 2);   // page 2, row 3: OVERDRIVE, the types
                } else if (settingRings) on = (settingRings >> (r * 8 + e) & 1) != 0;
                else {
                    on = kLcxMixer[mixPage].row[r].kind != 0;
                    if (sends && r < 2) c = r == 0 ? kFx1Col : kFx2Col;
                    if (ins && r > 0) c = r == 1 ? kIns1Col : kIns2Col;   // (row 1: OVERDRIVE)
                }
                rings[r * 8 + e] = on ? c : Rgb{0, 0, 0};
            }
        return;
    }
    if ((keys && mode == Edit) || holdKeys) {        // KEYS: white and black keys, held ones lit, pad 16 orange
        Lcx3 plain = *this;                          // (the encoder rings as without KEYS)
        plain.keys = false;
        plain.holdKeys = false;
        plain.colours(st, pads, rings);
        for (int i = 0; i < 16; i++) {               // roots blue, black keys dark, held green
            if (i == kKeysPad && !holdKeys) { pads[i] = {127, 60, 0}; continue; }
            pads[i] = keysDown >> i & 1 ? Rgb{0, 127, 0} : keysRoot >> i & 1 ? Rgb{0, 40, 127}
                    : keysBlack >> i & 1 ? Rgb{0, 0, 30} : Rgb{60, 60, 60};
        }
        return;
    }
    if (plugRows > 0) {                              // a plugin track: its rows in their areas' colours
        auto area = [](int c) -> Rgb {
            switch (c) {
                case 1: return {127, 127, 127};
                case 4: return {127, 110, 0};
                case 5: return {0, 127, 0};
                case 6: return {0, 110, 127};
                case 11: return {0, 127, 80};
                case 12: return {127, 0, 110};
                case 13: return {127, 60, 0};
                case 14: return {40, 80, 127};
                default: return {60, 60, 60};
            }
        };
        for (int i = 0; i < 16; i++) {
            if (i >= plugRows) { pads[i] = {0, 0, 0}; continue; }
            const Rgb c = area(plugColour[i]);
            pads[i] = i == plugRow ? c : i > plugRow && i <= plugRow + 2 ? dim(c, 3) : dim(c, 8);
        }
        for (int r = 0; r < 3; r++) {
            const Rgb c = r + plugRow < plugRows ? area(plugColour[r + plugRow]) : Rgb{0, 0, 0};
            for (int e = 0; e < 8; e++) rings[r * 8 + e] = plugCell[r * 8 + e] ? (r == 0 ? c : dim(c, r + 1)) : Rgb{0, 0, 0};
        }
        if (!cmdOpen) pads[kKeysPad] = kKeysIdle;
        return;
    }
    for (int i = 0; i < 16; i++) {
        const int m = padMenu(i);
        if (m < 0) {
            pads[i] = {0, 0, 0};
            continue;
        }
        const Rgb c = colourOf(kLcxMenus[m].id);
        bool on = m == menu;
        if (!std::strcmp(kLcxPads[i], "ENV")) on = on && i - firstEnvPad() == env;
        pads[i] = on ? (cmdOpen ? Rgb{127, 60, 0} : c) : dim(c, 6);
    }
    const Rgb c = cmdOpen ? Rgb{127, 60, 0} : colourOf(current().id);
    for (int r = 0; r < 3; r++)
        for (int e = 0; e < 8; e++) {
            const LcxCell &k = cell(r, e);
            const bool live = cmdOpen || (k.kind && k.kind != '-' && (liveCells >> (r * 8 + e) & 1));
            Rgb v = live ? (r == 0 ? c : dim(c, r + 1)) : Rgb{0, 0, 0};
            if (live && legend > 0 && !cmdOpen)     // the row on the display: bright, pulsing; the others dark
                v = r == legend - 1 ? (pulse ? Rgb{127, 127, 127} : c) : dim(c, 12);
            rings[r * 8 + e] = v;
        }
    if (!cmdOpen) pads[kKeysPad] = kKeysIdle;       // KEYS ready on every track (Peter 2026-12-23)
    (void)st;
}

std::vector<Lcx3::Bytes> Lcx3::ledBytes(const Status &st) const {
    Rgb p[16], g[24];
    colours(st, p, g);
    std::vector<Bytes> v;
    for (int i = 0; i < 16; i++) v.push_back(led(kPadTop + i, p[i].r, p[i].g, p[i].b));
    for (int i = 0; i < 24; i++) v.push_back(led(13 + i, g[i].r, g[i].g, g[i].b));
    return v;
}

}  // namespace eps
