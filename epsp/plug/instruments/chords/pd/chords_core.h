// chords_core.h -- the sound of chords~ and lofichords~: one key plays a chord of four notes.
// Peter's ESP programs CHORDS and LOFI CHORDS for the effect chip of the Ensoniq EPS 16+
// (repository ES5510-and-ES5505-code, esp/klangerzeugung/chords.esp, chords.s, lofi-chords.*),
// here in floating point for Pd and the native EPSP (Peter 2026-12-31). The chord model is the
// one of Plaits by Emilie Gillet (Mutable Instruments, MIT licence: third_party/plaits/LICENSE):
// eleven chords, inversions over five octaves faded into each other, the waves from the
// divide-down organ to the wavetable.
//
// As in the ESP program: five oscillators for four notes (the fifth fades in the next
// inversion), each reads two neighbouring waves of sixteen (the table of the ESP program, six
// sizes per wave so that nothing folds back) and blends them; WAVE is one number for which wave
// and how far to the next and glides; an envelope (decay to sustain, release), an attack that
// smooths it, a two-pole low-pass that closes with the square of the level (LPG COLOR, the low
// pass gate of Plaits); one voice: a new key cuts the old chord off in about 3 ms without a
// click, then everything starts anew.
// What the chip forced is kept where it shapes the sound (sizes of the waves, notes above 3.3 kHz
// fade, from 4.7 kHz on they are silent); the rate is the host's (the chip: 29.76 kHz), the time
// constants are converted.
// LOFI (lofichords~): the sixteen coarsely sampled waves of LOFI CHORDS, DETUNE and WOBBLE (the
// tape) instead of VELOCITY and TRANSPOSE, and DUST: the hiss and crackle the EPS plays as a
// wavesample on bus 2 (made by the same generator, chords_dust.h), with the key, to its release.
//
// The parameters are 0-127 (`n <name> <0-127>` of the controller layer). No Pd here.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "chords_tables.h"

namespace chords {

enum Param {
    kChord, kInversion, kWave, kSpread, kColor, kLevel, kAttack, kDecay, kSustain, kRelease,
    kVelocity, kTranspose,            // CHORDS; LOFI: kDetune, kWobble at the same places
    kChordSrc, kChordMod, kInvSrc, kInvMod, kWaveSrc, kWaveMod, kDust, kParamCount
};
constexpr int kDetune = kVelocity, kWobble = kTranspose;

// name (the message), label (at most 10 characters), default; the values 0-127
struct ParamDef { const char *name, *label; int def; };
static const ParamDef kParamsChords[kParamCount] = {
    {"chord", "CHORD", 64},          {"inversion", "INVERSION", 52}, {"wave", "WAVE", 26},
    {"spread", "SPREAD", 100},       {"color", "LPG COLOR", 20},     {"level", "LEVEL", 100},
    {"attack", "ATTACK", 70},        {"decay", "DECAY", 110},        {"sustain", "SUSTAIN", 110},
    {"release", "RELEASE", 88},      {"velocity", "VELOCITY", 30},   {"transpose", "TRANSPOSE", 64},
    {"chordsrc", "CHORD SRC", 10},   {"chordmod", "CHORD MOD", 64},  {"invsrc", "INVERS SRC", 10},
    {"invmod", "INVERS MOD", 64},    {"wavesrc", "WAVE SRC", 10},    {"wavemod", "WAVE MOD", 95},
    {"dust", "", 0},
};
static const ParamDef kParamsLofi[kParamCount] = {
    {"chord", "CHORD", 64},          {"inversion", "INVERSION", 56}, {"wave", "WAVE", 40},
    {"spread", "SPREAD", 60},        {"color", "LPG COLOR", 112},    {"level", "LEVEL", 100},
    {"attack", "ATTACK", 4},         {"decay", "DECAY", 76},         {"sustain", "SUSTAIN", 14},
    {"release", "RELEASE", 78},      {"detune", "DETUNE", 36},       {"wobble", "WOBBLE", 40},
    {"chordsrc", "CHORD SRC", 10},   {"chordmod", "CHORD MOD", 64},  {"invsrc", "INVERS SRC", 10},
    {"invmod", "INVERS MOD", 64},    {"wavesrc", "WAVE SRC", 10},    {"wavemod", "WAVE MOD", 95},
    {"dust", "DUST", 75},
};
inline const ParamDef *params(bool lofi) { return lofi ? kParamsLofi : kParamsChords; }

// the switches: zones of 0-127
inline int zone(int v, int n) { int z = v * n / 128; return z < 0 ? 0 : z >= n ? n - 1 : z; }
inline int zoneValue(int z, int n) { return z * 128 / n + 64 / n; }
static const char *const kChordNames[11] = {"OCTAVE", "FIFTH", "SUS 4", "MINOR", "MINOR 7", "MINOR 9",
                                             "MINOR 11", "6/9", "MAJOR 9", "MAJOR 7", "MAJOR"};
// the mod sources (as the EPS names them; ENV: the own envelope, RANDM: new with every key)
enum Src { kOff, kWheel, kPedal, kXctrl, kPress, kVel, kEnv, kRandm, kSrcCount };
static const char *const kSrcNames[kSrcCount] = {"OFF", "WHEEL", "PEDAL", "XCTRL", "PRESS", "VEL", "ENV", "RANDM"};
static const char *const kLofiWaveNames[16] = {"FELT", "ROUND", "TINE", "HOLLOW", "DUSTY", "STRING", "OOH", "AAH",
                                                "REED", "GLASS", "BELL", "NASAL", "WIRE", "PRIME", "GRIT", "BROKEN"};
// a mod amount: 0-127, 64 = none, the steps of the ESP program (-127 .. 127)
inline int modAmount(int v) { int a = (v - 64) * 2; return a > 127 ? 127 : a; }
inline int modValue(int a) { int v = 64 + (a >= 0 ? (a + 1) / 2 : -((1 - a) / 2)); return v < 0 ? 0 : v > 127 ? 127 : v; }

// the presets: the variations of the ESP programs, in its units, into 0-127 by presetValues()
struct Preset {
    const char *name;
    int chord, inversion, wave, spread, color, level, attack, decay, sustain, release, velo, trans;   // lofi: detune, wobble
    int csrc, camt, isrc, iamt, wsrc, wamt;
};
static const Preset kPresetsChords[] = {
    {"STRING MACHINE", 5, 52, 26, 100, 20, 100, 70, 110, 110, 88, 30, 0, kWheel, 0, kWheel, 0, kWheel, 60},
    {"ORGAN STAB", 4, 58, 10, 40, 60, 100, 0, 74, 50, 40, 70, 0, kWheel, 0, kWheel, 40, kWheel, 0},
    {"WAVE PLUCK", 8, 58, 86, 90, 110, 100, 0, 92, 0, 84, 90, 0, kWheel, 0, kWheel, 40, kEnv, 30},
    {"WHEEL MORPH", 6, 46, 34, 110, 40, 100, 58, 110, 110, 92, 40, 0, kXctrl, 10, kPedal, 60, kWheel, 90},
};
static const Preset kPresetsLofi[] = {
    {"DUB STAB", 4, 56, 40, 60, 112, 100, 4, 76, 14, 78, 36, 40, kWheel, 0, kWheel, 0, kWheel, 60},
    {"DUSTY PAD", 5, 52, 30, 100, 84, 100, 72, 110, 104, 92, 56, 64, kWheel, 0, kWheel, 0, kWheel, 60},
    {"GLASS PLUCK", 9, 62, 78, 90, 108, 100, 0, 88, 0, 88, 24, 40, kWheel, 0, kWheel, 40, kRandm, 20},
    {"BROKEN TAPE", 6, 50, 112, 70, 70, 100, 40, 110, 100, 80, 70, 110, kXctrl, 10, kPedal, 60, kWheel, -90},
};
constexpr int kPresetCount = 4;
inline const Preset &preset(bool lofi, int i) {
    i = i < 0 ? 0 : i >= kPresetCount ? kPresetCount - 1 : i;
    return lofi ? kPresetsLofi[i] : kPresetsChords[i];
}

inline void presetValues(bool lofi, int i, int *v) {
    const Preset &p = preset(lofi, i);
    v[kChord] = zoneValue(p.chord, 11);
    v[kInversion] = p.inversion; v[kWave] = p.wave; v[kSpread] = p.spread; v[kColor] = p.color;
    v[kLevel] = p.level; v[kAttack] = p.attack; v[kDecay] = p.decay; v[kSustain] = p.sustain;
    v[kRelease] = p.release;
    v[kVelocity] = p.velo;
    v[kTranspose] = lofi ? p.trans : p.trans + 64;
    v[kChordSrc] = zoneValue(p.csrc, kSrcCount); v[kChordMod] = modValue(p.camt);
    v[kInvSrc] = zoneValue(p.isrc, kSrcCount);   v[kInvMod] = modValue(p.iamt);
    v[kWaveSrc] = zoneValue(p.wsrc, kSrcCount);  v[kWaveMod] = modValue(p.wamt);
    v[kDust] = lofi ? 75 : 0;
}

// the knob as the display shows it
inline std::string text(bool lofi, int p, int v) {
    char b[24];
    switch (p) {
    case kChord: return kChordNames[zone(v, 11)];
    case kWave:
        if (lofi) { std::snprintf(b, sizeof b, "%d %s", v, kLofiWaveNames[v * 15 / 127]); return b; }
        std::snprintf(b, sizeof b, "%d %s", v, v < 60 ? "ORGAN" : v < 69 ? "> WT" : "WAVETABLE");
        return b;
    case kTranspose:
        if (lofi) break;
        { int t = v - 64; t = t < -48 ? -48 : t > 48 ? 48 : t; std::snprintf(b, sizeof b, "%+d", t); return b; }
    case kChordSrc: case kInvSrc: case kWaveSrc: return kSrcNames[zone(v, kSrcCount)];
    case kChordMod: case kInvMod: case kWaveMod: std::snprintf(b, sizeof b, "%+d", modAmount(v)); return b;
    case kSpread: case kColor: case kLevel: case kVelocity: case kDust:
    default: break;
    }
    std::snprintf(b, sizeof b, "%d", v);
    return b;
}

constexpr double kChipRate = 29761.9;          // the ESP program's rate: its coefficients are per sample of it

// the notes of the chords as ratios, 16384 = 1 (chords.s, after Plaits' chord_bank.cc)
static const uint16_t kChords[11][4] = {
    {16384, 16393, 32749, 32768}, {16384, 24548, 24562, 32768}, {16384, 21870, 24548, 32768},
    {16384, 19484, 24548, 32768}, {16384, 19484, 24548, 29193}, {16384, 19484, 29193, 36781},
    {16384, 19484, 29193, 43740}, {16384, 18390, 27554, 41285}, {16384, 20643, 30929, 36781},
    {16384, 20643, 24548, 30929}, {16384, 20643, 24548, 32768}};
// where the sixteen waves lie on the knob WAVE, 256 = 1 step
static const uint16_t kPlaces[16] = {0, 2160, 4319, 6479, 8639, 10799, 12958, 15118, 17556, 18625, 19693, 20761, 25034, 26102, 28239, 32512};
static const uint16_t kPlacesLofi[16] = {0, 2167, 4335, 6502, 8670, 10837, 13005, 15172, 17340, 19507, 21675, 23842, 26010, 28177, 30345, 32512};
// time constants 1.1 ms ... 8 s: what goes away per sample of the chip, 2^21 = all
static const uint16_t kTimes[128] = {
    63090, 58884, 54955, 51285, 47857, 44656, 41666, 38875, 36269, 33837, 31566, 29446, 27468, 25622, 23900, 22292,
    20792, 19393, 18087, 16869, 15733, 14673, 13684, 12761, 11901, 11098, 10349, 9651, 9000, 8393, 7826, 7298,
    6805, 6346, 5917, 5518, 5145, 4798, 4473, 4171, 3889, 3627, 3382, 3153, 2940, 2741, 2556, 2383,
    2222, 2072, 1932, 1801, 1680, 1566, 1460, 1362, 1270, 1184, 1104, 1029, 960, 895, 834, 778,
    725, 676, 630, 588, 548, 511, 476, 444, 414, 386, 360, 336, 313, 292, 272, 254,
    237, 221, 206, 192, 179, 167, 155, 145, 135, 126, 117, 110, 102, 95, 89, 83,
    77, 72, 67, 63, 58, 54, 51, 47, 44, 41, 38, 36, 33, 31, 29, 27,
    25, 23, 22, 20, 19, 18, 17, 15, 14, 13, 13, 12, 11, 10, 9, 9};
static const int kApart[4] = {-41, 127, -114, 79};   // LOFI DETUNE: the four notes, 127 = 27 cents at most

class Synth {
  public:
    explicit Synth(bool lofi = false) : lofi_(lofi) { init(); setRate(44100.0); }
    bool lofi() const { return lofi_; }
    void setRate(double sr) {
        sr_ = sr > 0 ? sr : 44100.0;
        tickEvery_ = int(sr_ / 77.0);                 // the 68000 task: 77 times a second
        ratio_ = kChipRate / sr_;
        gW_ = per(0.01); gA_ = per(0.012);            // the glides of WAVE and of the levels
        fall_ = per(1.0 - 0x77 / 128.0);              // the cut: the level falls in 0.5 ms
        toPeak_ = per(1.0 - 0x7851eb / 8388608.0);    // the envelope to the touch in 0.5 ms
        dustUp_ = per(0.01); dustDown_ = per(0.0012);
    }
    void set(int p, int v) { if (p >= 0 && p < kParamCount) v_[p] = v < 0 ? 0 : v > 127 ? 127 : v; }
    int get(int p) const { return v_[p]; }
    void init() { for (int p = 0; p < kParamCount; ++p) v_[p] = params(lofi_)[p].def; }
    void preset(int i) { presetValues(lofi_, i, v_); }
    void bend(float semis) { bend_ = semis; }
    void control(int cc, int v) {                    // CC 1 wheel, 2 XCTRL, 4 pedal, 64 sustain
        if (cc == 1) wheel_ = v / 127.f;
        else if (cc == 2) xctrl_ = v / 127.f;
        else if (cc == 4) pedal_ = v / 127.f;
        else if (cc == 64) { sustainPedal_ = v >= 64; if (!sustainPedal_ && !held_) released(); }
        else if (cc == 120 || cc == 123) reset();
    }
    void pressure(int v) { press_ = v / 127.f; }
    void reset() {
        held_ = 0; keyDown_ = false; es_ = e_ = 0; g_[0] = g_[1] = h_[0] = h_[1] = 0;
        for (auto &a : a_) a = 0;
        cut_ = 0; sounding_ = 1e9;
    }

    void noteOn(int key, int vel) {
        if (vel <= 0) { noteOff(key); return; }
        if (key != key_) held_ = 0;
        ++held_;
        key_ = key;
        keyDown_ = true;
        const int velo = lofi_ ? 72 : v_[kVelocity];
        touch_ = 127 - (127 - vel) * velo / 128;
        vel_ = vel / 127.f;
        rnd_ = (rand16() & 0x7fff) / 32768.f;
        // like a sampler with one voice: what still sounds is cut off, then all starts anew
        const double tau = double(1 << 21) / kTimes[v_[kRelease]] / kChipRate;   // seconds
        const bool wait = sounding_ < 7.0 * tau;
        cut_ = int((wait ? 0.0030 : 0.0005) * sr_) + 1;
        peak_ = int(0.0021 * sr_);                    // the envelope goes to the touch while the tones are set
        tick_ = 0;
    }
    void noteOff(int key) {
        if (key != key_ || held_ <= 0) return;
        if (--held_ == 0 && !sustainPedal_) released();
    }

    void process(float *l, float *r, int n) {
        for (int i = 0; i < n; ++i) {
            if (--tick_ <= 0) { tick_ = tickEvery_; task(); }
            float L, R;
            sample(L, R);
            l[i] += L;
            r[i] += R;
        }
    }

  private:
    void released() { keyDown_ = false; }
    // a per-sample coefficient of the chip, for a sample at the host's rate
    double per(double c) const { return c >= 0.999999 ? 1.0 : 1.0 - std::exp(ratio_ * std::log1p(-c)); }
    double rate(int t) const { return per(kTimes[t & 127] / double(1 << 21)); }
    uint16_t rand16() { seed_ = uint16_t(seed_ * 25173u + 13849u); return seed_; }
    float source(int knob) const {
        switch (zone(v_[knob], kSrcCount)) {
        case kWheel: return wheel_;
        case kPedal: return pedal_;
        case kXctrl: return xctrl_;
        case kPress: return press_;
        case kVel: return vel_;
        case kEnv: return float(es_);
        case kRandm: return rnd_;
        default: return 0.f;
        }
    }
    // the knob with its modulation, 256 = one step (as the EPS hands it to the 68000: M_...)
    int modded(int knob, double value, int src, int amt, int top) const {
        (void)knob;
        double m = (value + modAmount(v_[amt]) * source(src)) * 256.0;
        return int(m < 0 ? 0 : m > top ? top : m);
    }

    // the 68000 part (chords.s: task, shape, tones), 77 times a second
    void task() {
        // envelope: the state goes to its sustain, or to 0 after the key
        int target = 0, t = v_[kRelease];
        if (keyDown_ && peak_ <= 0) { target = v_[kSustain] * touch_; t = v_[kDecay]; }
        esTarget_ = target / 16129.0;
        esRate_ = rate(t);
        attack_ = rate(v_[kAttack]);
        // low-pass: open part and the part that follows the square of the level
        const double c = (127 - v_[kColor]) * (127 - v_[kColor]) * 510.0 / 8388608.0 + 0x8000 / 8388608.0;
        k0_ = c > 1 ? 1 : c;
        // between left and right
        near_ = (v_[kSpread] * 100 + 16383) / 32768.0;
        // the wave: which one and how far to the next, in one number
        const uint16_t *pl = lofi_ ? kPlacesLofi : kPlaces;
        const int mw = modded(kWave, v_[kWave], kWaveSrc, kWaveMod, 32512);
        int w = 0;
        while (w < 14 && mw >= pl[w + 1]) ++w;
        double f = double(mw - pl[w]) / (pl[w + 1] - pl[w]);
        wvTarget_ = w + (f < 0 ? 0 : f > 0.99997 ? 0.99997 : f);
        // the tape (LOFI WOBBLE): every now and then a new place to drift to, twice smoothed
        if (lofi_) wobble();
        dustGain_ = v_[kDust] > 0 ? std::pow(10.0, -(127 - v_[kDust]) * 0.25 / 20.0) * 0.25 : 0.0;
        tones();
        if (!keyDown_) sounding_ += tickEvery_ / sr_;
        else sounding_ = 0;
    }

    void wobble() {
        const int wb = v_[kWobble];
        if (!wb || sounding_ > 15.6) { tape_[5] = 0; return; }
        if (--tape_[1] < 0) {
            const uint16_t r = rand16();
            tape_[2] = int16_t(r) >> 1;              // where to: +-16383
            tape_[1] = ((r >> 8) & 31) + 9;          // for 0.1 to 0.5 seconds
        }
        tape_[3] += (tape_[2] - tape_[3]) >> 3;
        tape_[4] += (tape_[3] - tape_[4]) >> 3;
        tape_[5] = int((int32_t(tape_[4]) * (wb * wb)) >> 17);   // in 1/65536 of the pitch, 38 = 1 cent
    }

    void tones() {
        int key = key_ + (lofi_ ? 0 : (v_[kTranspose] - 64 < -48 ? -48 : v_[kTranspose] - 64 > 48 ? 48 : v_[kTranspose] - 64));
        key = key < 0 ? 0 : key > 119 ? 119 : key;
        const double fkey = 440.0 * std::pow(2.0, (key - 69 + bend_) / 12.0);
        int chord = (modded(kChord, zone(v_[kChord], 11), kChordSrc, kChordMod, 10 * 256) + 128) >> 8;
        chord = chord > 10 ? 10 : chord;
        // the inversion, 0 ... 20: four steps are an octave
        const int mi = modded(kInversion, v_[kInversion], kInvSrc, kInvMod, 127 * 256);
        const unsigned w = (unsigned(mi) * 10320u) >> 16;
        const int frac = w & 0xff, whole = int(w >> 8), d4 = whole & 3;
        int osc = -(whole >> 2);
        if (osc < 0) osc += 5;
        for (int note = 0; note < 4; ++note) {
            const int oct = (3 + whole - note) >> 2;
            const int prev = osc ? osc - 1 : 4;
            if (note < d4) voice(prev, note, oct, 256, fkey, chord);
            else if (note == d4) { voice(osc, note, oct, 256 - frac, fkey, chord); voice(prev, note, oct + 1, frac, fkey, chord); }
            else voice(osc, note, oct, 256, fkey, chord);
            osc = osc + 1 < 5 ? osc + 1 : 0;
        }
    }

    // oscillator o plays note n of the chord in the octave oct (2 = as played), level 0 ... 256
    void voice(int o, int n, int oct, int level, double fkey, int chord) {
        double f = fkey * kChords[chord][n] / 16384.0 * std::pow(2.0, oct - 2);
        const double fTrue = f;
        if (lofi_) {
            const int off = ((kApart[n] * v_[kDetune]) >> 4) + tape_[5];
            f *= 1.0 + off / 65536.0;
        }
        inc_[o] = f / sr_;
        // the largest wave whose harmonics stay below 16.3 kHz (as the chip: by the true pitch)
        int m = 5;
        for (double lim = 102.2; m > 0 && fTrue > lim; lim *= 2) --m;
        size_[o] = m;
        // above 3.3 kHz it fades, from 4.7 kHz on it is silent
        double fade = (4684.0 - fTrue) / 1417.0;
        fade = fade < 0 ? 0 : fade > 1 ? 1 : fade;
        double lv = level / 256.0 * fade * 0.75;
        if (o == 0) lv *= 0.5;                        // the first one is in both groups
        target_[o] = lv;
    }

    void sample(float &outL, float &outR) {
        // glides of the chip, per sample at its rate
        wv_ += (wvTarget_ - wv_) * gW_;
        double esT = esTarget_, esR = esRate_, att = attack_, k0 = k0_;
        if (cut_ > 0) {                               // the old chord falls in 0.5 ms, the low-pass open
            --cut_;
            e_ *= 1.0 - fall_;
            esT = touch_ / 127.0;
            esR = toPeak_;
            att = 0;
            k0 = 1;
            if (cut_ == 0) { for (double &q : q_) q = 0; task(); }   // the phases at 0, the new tones
        } else if (peak_ > 0) {
            --peak_;
            esT = touch_ / 127.0;
            esR = toPeak_;
            if (peak_ == 0) task();
        }
        es_ += (esT - es_) * esR;
        if (cut_ <= 0) e_ += (es_ - e_) * att;
        const double k1 = 1.0 - k0;
        const double k = per(e_ * e_ * k1 + k0);
        // the waves
        int wi = int(wv_);
        wi = wi < 0 ? 0 : wi > 14 ? 14 : wi;
        const double mix = wv_ - wi;
        const int16_t *tab = lofi_ ? kTabLofi : kTab;
        const int16_t *A = tab + wi * 1024, *B = A + 1024;
        double y[5];
        for (int o = 0; o < 5; ++o) {
            q_[o] += inc_[o];
            q_[o] -= std::floor(q_[o]);
            a_[o] += (target_[o] - a_[o]) * gA_;
            const int N = 15 << size_[o], base = 16 << size_[o];
            const double x = q_[o] * N;
            const int j = int(x);
            const double fr = x - j;
            const int p = base + (j < N ? j : N - 1);
            const double ya = A[p] + (A[p + 1] - A[p]) * fr, yb = B[p] + (B[p + 1] - B[p]) * fr;
            y[o] = (ya + (yb - ya) * mix) / 32768.0;
        }
        const double sP = y[1] * a_[1] + y[3] * a_[3] + y[0] * a_[0];
        const double sQ = y[2] * a_[2] + y[4] * a_[4] + y[0] * a_[0];
        const double ev = e_ * v_[kLevel] / 127.0;
        const double far = 1.0 - near_;
        const double in[2] = {sP * near_ + sQ * far, sQ * near_ + sP * far};
        double out[2];
        for (int c = 0; c < 2; ++c) {
            g_[c] += (in[c] - g_[c]) * k;
            h_[c] += (g_[c] - h_[c]) * k;
            out[c] = h_[c] * ev * kGain;
        }
        // DUST (LOFI): the hiss of the instrument, on every key the same, ends with the key
        if (dustGain_ > 0) {
            dustEnv_ += ((keyDown_ ? 1.0 : 0.0) - dustEnv_) * (keyDown_ ? dustUp_ : dustDown_);
            if (dustEnv_ > 1e-4) {
                dustPos_ += kDustWaveRate / sr_;
                if (dustPos_ >= kDustWaveLen) dustPos_ -= kDustWaveLen;
                const int j = int(dustPos_);
                const double fr = dustPos_ - j, a = kDustWave[j], b = kDustWave[j + 1 < kDustWaveLen ? j + 1 : 0];
                const double d = (a + (b - a) * fr) / 32768.0 * dustGain_ * dustEnv_;
                out[0] += d;
                out[1] += d;
            }
        }
        outL = float(out[0]);
        outR = float(out[1]);
    }

    static constexpr double kGain = 0.5;              // the chip's 24 bits into a level like the other plugins
    bool lofi_;
    int v_[kParamCount];
    double sr_ = 44100.0, ratio_ = kChipRate / 44100.0;
    double gW_ = 0, gA_ = 0, fall_ = 0, toPeak_ = 0, dustUp_ = 0, dustDown_ = 0, dustGain_ = 0;
    int tickEvery_ = 573, tick_ = 0;
    float bend_ = 0, wheel_ = 0, xctrl_ = 0, pedal_ = 0, press_ = 0, vel_ = 0, rnd_ = 0;
    bool sustainPedal_ = false, keyDown_ = false;
    int key_ = 60, held_ = 0, touch_ = 127;
    int cut_ = 0, peak_ = 0;
    double sounding_ = 1e9;                           // seconds since the key went up (0: held)
    double es_ = 0, e_ = 0, esTarget_ = 0, esRate_ = 0, attack_ = 0, k0_ = 1, near_ = 0.5;
    double wv_ = 0, wvTarget_ = 0;
    double q_[5] = {}, inc_[5] = {}, a_[5] = {}, target_[5] = {};
    int size_[5] = {5, 5, 5, 5, 5};
    double g_[2] = {}, h_[2] = {};
    uint16_t seed_ = 4711;
    int tape_[6] = {0, 0, 0, 0, 0, 0};               // -, calls to go, target, way there, smoothed, off by
    double dustPos_ = 0, dustEnv_ = 0;
};

}  // namespace chords
