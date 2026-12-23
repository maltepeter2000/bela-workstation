// license:BSD-3-Clause
// copyright-holders:Aaron Giles (MAME es5506.cpp), standalone extraction for Bela
//
// Ensoniq ES5505 "OTIS" voice chip, as used in the EPS-16 PLUS.
// Extracted from MAME src/devices/sound/es5506.cpp (BSD-3-Clause) and reduced
// to the ES5505 PCM path: 32 voices, 20.9 fixed-point addresses, linear
// interpolation, 4-pole filter (K1/K2), 8-bit log volume, loop modes.
// No MAME framework: sample memory is a plain int16 array, registers are
// written with writeReg(), audio comes out of render().
//
// Real-time safe: no allocation or locking in render()/writeReg().

#pragma once

#include <cstddef>
#include <cmath>
#include <cstdint>

namespace otis {

enum : uint16_t {
    kStop0 = 0x0001, kStop1 = 0x0002, kStopMask = 0x0003,
    kBank = 0x0004,          // ES5505: bank select (LEI position on ES5506)
    kLpe = 0x0008,           // loop enable
    kBle = 0x0010,           // bidirectional loop (with LPE)
    kIrqe = 0x0020, kDir = 0x0040, kIrq = 0x0080,
    kCa0 = 0x0100, kCa1 = 0x0200,   // output channel (0..3)
    kLp3 = 0x0400, kLp4 = 0x0800    // filter configuration
};

// Filter configurations (control bits LP3/LP4):
//   0       : 2-pole LP (K1) + 2-pole HP (K2)
//   kLp3    : 3-pole LP (K1) + 1-pole HP (K2)
//   kLp4    : 2-pole LP (K1) + 2-pole LP (K2)
//   kLp3|4  : 3-pole LP (K1) + 1-pole LP (K2)

// Register numbers on the voice pages (page 0x00..0x1f).
enum Reg { CR = 0, FC = 1, STRT_H = 2, STRT_L = 3, END_H = 4, END_L = 5,
           K2 = 6, K1 = 7, LVOL = 8, RVOL = 9, ACC_H = 10, ACC_L = 11, ACT = 13 };

struct Voice {
    uint16_t control = 0xf000 | kStopMask;
    uint32_t freqcount = 0;            // 11 fractional bits (internal)
    uint32_t start = 0, end = 0, accum = 0;   // 11 fractional bits (internal)
    uint32_t k1 = 0, k2 = 0;           // 16-bit, low nibble zero
    uint32_t lvol = 0x80, rvol = 0x80; // 8-bit: 4-bit exponent, 4-bit mantissa
    int32_t o1n1 = 0, o2n1 = 0, o2n2 = 0, o3n1 = 0, o3n2 = 0, o4n1 = 0;
    // Host extension (not on the chip): a loop window taken over when the
    // playback next reaches the loop's end (transwave), see setLoopAtEnd().
    uint32_t nextStart = 0, nextEnd = 0;
    bool next = false;
    bool ladder = false;               // ladder filter (setVoiceLadder)
    int res = 0;                       // resonance position 0..4096 (linear, see applyFilters)
    int32_t fbPrev = 0;                // (unused since the zero-delay ladder)
    // zero-delay ladder (CEM3328 model): the four integrator states and the coefficients
    float zs[4] = {0.f, 0.f, 0.f, 0.f};
    uint32_t zk1 = 0xffffffffu;        // K1 the coefficients were made for
    float zG = 0.f;
    // MIRAGE: the DOC's linear 8-bit volume before the filter (setVoiceMirage)
    uint8_t mvol = 0;
    int drive = 1024;                  // input gain into the filters, 1/1024 (setVoiceDrive)
    int makeup = 1024;                 // output gain after them, 1/1024
    // DOC II output (setClassicDac): 12-bit linear volume and the pan after the chip
    uint16_t cvol = 0;
    float cpanL = 0.f, cpanR = 0.f;
    // ES5506 (setOtto): 12-bit volumes (4-bit exponent, 8-bit mantissa) and 16-bit K1 / K2, each
    // ramping to the value written over the ramp length (the chip's LVRAMP / K1RAMP, as the
    // ASR-10's OS sets them for the envelopes): current values with 8 fraction bits
    int32_t lcur = 0, rcur = 0, k1cur = 0, k2cur = 0;
    int32_t lstep = 0, rstep = 0, k1step = 0, k2step = 0;
    int32_t ltgt = 0, rtgt = 0, k1tgt = 0, k2tgt = 0;
};

class ES5505 {
public:
    static constexpr int kVoices = 32;
    static constexpr int kChannels = 4;      // stereo output pairs
    static constexpr int kFracBits = 11;     // internal accumulator fraction
    static constexpr uint32_t kAccMask = 0x7fffffff;   // 20 int + 9 frac bits, shifted by 2

    ES5505();
    void reset();

    // Sample memory per bank, 16-bit signed words, max 2^20 words.
    void setMemory(int bank, const int16_t *words, uint32_t count);

    // Chip-level register write (16-bit value), as the 68000 would do it.
    void writeReg(int voice, Reg reg, uint16_t value);

    // Convenience for host code: addresses in chip format (20.9 fixed point,
    // i.e. sample index << 9), frequency in FC format (ratio * 1024).
    void setAddresses(int voice, uint32_t start29, uint32_t end29, uint32_t accum29);
    void setFrequency(int voice, uint16_t fc);
    // The voice keeps its loop until the playback reaches its end, then goes on
    // at the start of this one (same chip format as setAddresses). Any write
    // of STRT/END before that cancels it.
    void setLoopAtEnd(int voice, uint32_t start29, uint32_t end29);

    int activeVoices() const { return activeVoices_ + 1; }
    // Sample word length read from memory: 16 (default) or less, the low bits read as 0
    // (13 = EPS Classic, whose samples are 13 bits left-justified in the 16-bit word).
    void setSampleBits(int bits) {
        bits = bits < 1 ? 1 : (bits > 16 ? 16 : bits);
        sampleMask_ = uint16_t(0xffffu << (16 - bits));
    }
    // Read between two samples (linear, the default) or take the sample the address
    // points at (off: the ES5503 of the Mirage reads no interpolation).
    void setInterpolation(bool on) { interp_ = on; }
    // Ladder mode (not a chip feature; model of the Mirage's analog CEM3328, also the resonant
    // filter LP RES): four one-poles at the cutoff of K1 as a zero-delay (TPT) ladder, the
    // output fed back through a soft clip; `resonance` 0..4096 is the knob's position.
    // Per voice; setLadder(true) makes it so for all voices.
    void setLadder(bool on) { ladder_ = on; }
    void setVoiceLadder(int voice, bool on, int q) {
        Voice &v = voices_[voice & (kVoices - 1)];
        v.ladder = on;
        v.res = q < 0 ? 0 : (q > 4096 ? 4096 : q);
    }
    // Drive (host extension, every filter mode): the input times `gain` (1..16) into a
    // soft clip before the filters, the output times 1/sqrt(gain) (half the gain made up).
    void setVoiceDrive(int voice, float gain) {
        Voice &v = voices_[voice & (kVoices - 1)];
        gain = gain < 1.f ? 1.f : (gain > 16.f ? 16.f : gain);
        v.drive = int(gain * 1024.f + 0.5f);
        v.makeup = int(1024.f / std::sqrt(gain) + 0.5f);
    }
    // DOC II (ES5504, EPS classic) output stage in place of the ES5505's, after
    // rommix0/Ensoniq-EPS-Emulator (GPL-3.0, es5504.cpp, from the ICS1399 data sheet): the
    // filtered sample's upper 13 bits drive the waveform ladder, whose reference is the
    // 12-bit linear volume ladder (an analog multiplication); both ladders have small fixed
    // bit weight errors (same on every run). The pan is analog, after the chip.
    void setClassicDac(bool on) { classic_ = on; if (on) makeLadders(); }
    // ES5506 "OTTO" (the ASR-10's chip, engine ASR): fine volumes and the ramps (see Voice)
    void setOtto(bool on) { otto_ = on; }
    void setRampLength(int samples) { rampLen_ = samples < 1 ? 1 : samples; }
    bool classicDac() const { return classic_; }
    // MIRAGE (ES5503 + CEM3328): the volume (linear, 8 bits) before the filter, the
    // filter's output panned (no pan on the Mirage: pass 1, 1 for the middle)
    void setMirageVca(bool on) { mirage_ = on; }
    void setVoiceMirage(int voice, int vol8, float panL, float panR) {
        Voice &v = voices_[voice & (kVoices - 1)];
        v.mvol = uint8_t(vol8 < 0 ? 0 : (vol8 > 255 ? 255 : vol8));
        v.cpanL = panL;
        v.cpanR = panR;
    }
    // volume 0..4095 (linear), pan gains (linear, 1 = full)
    void setVoiceClassic(int voice, int vol12, float panL, float panR) {
        Voice &v = voices_[voice & (kVoices - 1)];
        v.cvol = uint16_t(vol12 < 0 ? 0 : (vol12 > 4095 ? 4095 : vol12));
        v.cpanL = panL;
        v.cpanR = panR;
    }
    const Voice &voice(int v) const { return voices_[v]; }
    bool stopped(int v) const { return voices_[v].control & kStopMask; }

    // Renders `frames` samples. out[2*c] / out[2*c+1] receive channel c (L/R),
    // as 20-bit integers (range ±2^19). Pass nullptr for unused channels.
    void renderInt(int32_t *out[kChannels * 2], size_t frames);
    // Sums all channels to stereo float (-1..1, no clipping), adds into L/R.
    void renderAdd(float *left, float *right, size_t frames);
    // The same per output channel (float, -1..1): out[2*c] / out[2*c+1] = channel c L / R.
    void renderAddChannels(float *out[kChannels * 2], size_t frames);

    // Volume code -> linear gain (code 255 = ~0.97).
    static float volumeGain(uint8_t code);
    // Nearest volume code for a linear gain 0..1.
    static uint8_t volumeCode(float gain);

private:
    void generate(Voice &v, int32_t *dest);
    void applyFilters(Voice &v, int32_t &sample);
    void checkEndForward(Voice &v, uint32_t &accum);
    void checkEndReverse(Voice &v, uint32_t &accum);
    int32_t readSample(const Voice &v, uint32_t addr) const {
        int b = (v.control & kBank) ? 1 : 0;
        return addr < memSize_[b] ? int16_t(uint16_t(mem_[b][addr]) & sampleMask_) : 0;
    }

    Voice voices_[kVoices];
    int activeVoices_ = 31;
    uint16_t sampleMask_ = 0xffff;
    bool interp_ = true;
    bool ladder_ = false;
    bool classic_ = false;
    bool mirage_ = false;              // setMirageVca
    bool otto_ = false;                // setOtto
    int rampLen_ = 32;
    static uint32_t volume12_[4096];   // ES5506: compute_tables(.., 4, 8)
    void ramp(int32_t &cur, int32_t &step, int32_t tgt);
    static void aim(int32_t &cur, int32_t &step, int32_t tgt, bool snap, int len);
    uint32_t noise_ = 0x2545F491u;     // the filters' input noise (starts self-oscillation)
    static float sigLevel_[8192], volLevel_[4096];   // DOC II ladders (makeLadders)
    static bool laddersReady_;
    static void makeLadders();
    const int16_t *mem_[2] = {nullptr, nullptr};
    uint32_t memSize_[2] = {0, 0};
    static uint32_t volumeLookup_[256];
    static bool tablesReady_;
};

} // namespace otis
