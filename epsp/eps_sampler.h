// eps_sampler — plays eps::Instrument data on the otis::ES5505 core.
//
// This layer does the job of the EPS-16 PLUS operating system: voice
// allocation, address/pitch/loop programming and envelopes, written to the
// chip at a control rate. Everything chip-side (interpolation, loops, filter,
// log volume) is the MAME-derived ES5505 model.
//
// Calibrated against the original OS (OS 1.30, ROM 1.00F, register traces of
// patched test instruments; data in tests/calibration, tables in eps_tables.h):
//   filter cutoff -> K1/K2 (low-pass and high-pass), filter envelope, key and
//   modulation amounts, volume and envelope level law, pan law, boost,
//   envelope times and shapes (amp envelope in the volume code domain),
//   two-stage release, LFO speed / pitch depth / delay / waves, pitch
//   envelope, modulation and random amounts, the modulation sources 0-11.
// Still approximations (marked CALIBRATE in the .cpp): soft/hard velocity
// interpolation, the envelope modes 1 and 2, amp/pan modulation amounts,
// crossfade curves, glide, the sources 12-15.
// Pitch tables: STANDARD, NO PITCH and the instrument's tables (Instrument::pitchOfKey).

#pragma once

#include "eps_loader.h"
#include "es5505.h"

#include <cstdint>
#include <vector>

namespace eps {

// The modulation sources (the values stored in the files). Behaviour measured
// on the original OS: 4 and 6 follow the velocity linearly, 5 is a concave and
// 7 a convex velocity curve, 8 and 9 the key, 10 the wheel, 11 the pedal,
// 14 wheel plus pressure. The display names of 4-9 and 12-15 still need
// confirming on the hardware.
enum ModSource {
    // The numbers of the EPS-16 PLUS External Command Specification, table 2 (the
    // same in the files); 4-14 also measured on the original OS.
    kSrcLfo = 0, kSrcRandom = 1, kSrcEnv1 = 2, kSrcEnv2 = 3, kSrcPrVl = 4,
    kSrcVel = 5, kSrcVel1 = 6, kSrcVel2 = 7, kSrcKbd = 8, kSrcPitch = 9,
    kSrcWheel = 10, kSrcPedal = 11, kSrcXctrl = 12, kSrcPress = 13,
    kSrcWhlPr = 14, kSrcOff = 15, kSrcCount = 16
};
const char *modSourceName(int src);

class Sampler {
public:
    // The playback engine (an approximation of the earlier chip, to be refined with
    // recordings): EPS = the ES5505 of the EPS-16 PLUS at the host rate; CLASSIC = the
    // ES5504 (DOC-II) of the EPS Classic: 13-bit sample words (read so, the samples in memory
    // stay 16 bits), 13 bits at the output, and a playback rate that
    // depends on the number of voices (625 kHz / voices: 20 voices 31.25 kHz,
    // 12 voices 52.1 kHz, as the EPS manual and reviews give it; at most 52.1 kHz,
    // at most 20 voices), resampled to the host rate (windowed sinc).
    // MIRAGE = an approximation of the Mirage (ES5503 DOC + analog CEM3328 filter):
    // 8-bit sample words, no interpolation, the voices at a fixed 29.4 kHz (DOC scan rate
    // 1 MHz / (32 + 2)), at most 16 voices (the Mirage has 8; more allowed), one 4-pole
    // low-pass with resonance (setResonance) in place of the two EPS filters.
    enum Engine { kEngineEps = 0, kEngineClassic = 1, kEngineMirage = 2, kEngineAsr = 3 };
    // the engines in the order they are chosen (Peter 2026-12-21: EPS, ASR, CLASSIC, MIRAGE)
    static const char *engineName(int e) {
        static const char *const k[4] = {"EPS", "CLASSIC", "MIRAGE", "ASR"};
        return k[e >= 0 && e < 4 ? e : 0];
    }
    static int engineStep(int e, int d) {
        static const int order[4] = {kEngineEps, kEngineAsr, kEngineClassic, kEngineMirage};
        int i = 0;
        while (i < 4 && order[i] != e) ++i;
        i = (i >= 4 ? 0 : i) + (d > 0 ? 1 : -1);
        return order[i < 0 ? 0 : i > 3 ? 3 : i];
    }
    // ASR: the ES5506 as the ASR-10 plays, 31 voices at 29.7619 kHz
    static constexpr float kAsrRate = 29761.9f;
    static float classicRate(int voices);
    static constexpr float kMirageRate = 1000000.f / 34.f;
    static int maxVoicesOf(int engine) {
        return engine == kEngineClassic ? 20 : engine == kEngineMirage ? 16 : engine == kEngineAsr ? 31 : 32;
    }
    // Resonance offset -63..+127 added to the wavesamples' resonance (filter mode LP RES,
    // engine MIRAGE; the EPS filter modes have none). Every tick.
    void setResonance(int r);
    int resonance() const { return resonance_; }
    struct Settings {
        float sampleRate = 44100.f;   // rate the chip is clocked at (host rate)
        int maxVoices = 20;           // EPS-16 PLUS: 20
        int controlInterval = 32;     // samples between envelope/register updates
        float masterGain = 1.f;
        // Semitones added to every pitch. The three real instruments tested
        // so far all sound one octave below their stored root key when the
        // root is read as a MIDI note; set -12/0 after checking the EPS.
        int pitchOffset = 0;
    };

    // Performance offsets over the loaded instrument (the controls of eps~).
    // 0 everywhere = the instrument as stored.
    struct Offsets {
        int cutoff = 0;      // -63..63, in cutoff units (0..150), filter 1
        int cutoff2 = 0;     // -63..63, filter 2 (K2: second lowpass or the highpass)
        int filterEnv = 0;   // -63..63, added to the filter envelope amount
        int attack = 0;      // -63..63 panel steps on time 1 of the amp envelope
        int decay = 0;       // -63..63 on times 2..4
        int release = 0;     // -63..63 on times 5, 6 (also for notes already sounding)
        int fAttack = 0;     // the same three on the filter envelope (ENV2)
        int fDecay = 0;
        int fRelease = 0;
        int wave = 0;        // 0..127, added to the wave mod source (transwave position)
        int transpose = 0;   // semitones, mapping and pitch
        int tune = 0;        // cents
    };

    explicit Sampler(const Settings &s);

    // Not real-time safe (allocates). Replaces the loaded instrument.
    bool load(const Instrument &inst, std::string &err);
    bool loaded() const { return loaded_; }

    // Real-time safe.
    void noteOn(int note, int velocity);
    // one wavesample of one layer (position) only, whatever the key ranges (RESAMPLE WITH EFFECT)
    void noteOnWs(int note, int velocity, int layer, int ws);
    void noteOff(int note);
    void allNotesOff();
    void setPatch(int patch) { patch_ = patch & 3; }   // patch-select 0..3
    // Controllers as mod sources, 0..1 (wheel, pedal, xctrl, channel pressure).
    void setModSource(int source, float value);
    void setModWheel(float value) { setModSource(kSrcWheel, value); }
    void setPedal(float value) { setModSource(kSrcPedal, value); }
    void setXctrl(float value) { setModSource(kSrcXctrl, value); }
    void setPressure(float value) { setModSource(kSrcPress, value); }
    void setPolyPressure(int note, float value);
    void setOffsets(const Offsets &o) { off_ = o; }
    const Offsets &offsets() const { return off_; }
    void setBend(float v) { bend_ = v < -1.f ? -1.f : (v > 1.f ? 1.f : v); }
    void setBendRange(int semis) { bendRange_ = semis < 0 ? 0 : (semis > 24 ? 24 : semis); }
    void setVibrato(float depth01, float rateHz) { vibDepth_ = depth01; vibRate_ = rateHz; }
    void setSustain(bool on);
    void setVolume(float gain) { volume_ = gain; }
    // The track's output: -1 the wavesamples' buses, else bus 0-3 for all (from the next note).
    void setBusOverride(int bus) { busOverride_ = bus < 0 ? -1 : (bus & 3); }
    void setVoices(int n);
    // The host rate (the rate process() delivers).
    void setSampleRate(float sr);
    float sampleRate() const { return hostRate_; }
    // The rate the voices run at (the host rate, or the classic rate).
    float chipRate() const { return s_.sampleRate; }
    void setEngine(int engine);
    int engine() const { return engine_; }
    int voices() const { return s_.maxVoices; }
    const Instrument &instrument() const { return inst_; }
    // For the editor: the playing instrument, changed in place. Takes effect at the
    // next note; filter, amp, pan, LFO and wave modulation also for sounding notes.
    Instrument &editInstrument() { return inst_; }
    // The key the instrument sees for a MIDI note (its transposition and eps~'s added).
    int keyOf(int note) const { return note + inst_.transpose + off_.transpose; }
    int patch() const { return patch_; }
    void process(float *left, float *right, int frames);   // overwrites buffers
    // The four output channels of the chip apart (overwrites ch[0..7]): the wavesample's
    // output bus 0 / 1 / 2 / 3 plays on channel 0 / 2 / 3 / 1, as the EPS-16 PLUS OS sets it
    // (measured); channels 0, 2, 3 go to the effect, 1 is the aux output.
    void processChannels(float *ch[8], int frames);
    int activeVoiceCount() const;
    const otis::ES5505 &chipForDebug() const { return chip_; }

private:
    // One envelope. Levels in panel units 0..127. The amp envelope runs in the
    // 12-bit volume code domain (as the OS does), the others in level units.
    struct Env {
        bool code = false;        // amp envelope: value is a volume code
        float level[5] = {};      // L0..L4 (velocity already applied)
        float time[5] = {};       // [1]..[4] segment seconds
        int releasePanel[2] = {0, 0};   // T5, T6 panel values (offsets apply at release)
        float relLevel = 0.f;     // L5: level change of the first release stage
        int mode = 0;             // 0 normal, 1 finite, 2 repeat
        int stage = 0;            // 1..4 segments, 5 sustain, 6/7 release, 8 done
        float value = 0.f;        // code or level
        float lin = 0.f;          // level 0..127 (mod source, release target)
        float from = 0.f, to = 0.f, linFrom = 0.f, linTo = 0.f, dur = 0.f, t = 0.f;
        bool silent = false;      // amp: reached level 0 at the end
        void start();
        void enter(int st, float targetLevel, float seconds);
        void release_(bool key);
        void tick(float dt);
        bool done() const { return stage == 8; }
        float relSec[2] = {0.f, 0.f};   // T5, T6 in seconds
    };

    struct Slot {
        bool active = false;
        int note = -1;
        int key = 60;              // note + transposition: the key the instrument sees
        float pitchKey = 60.f;     // the note it plays: the key through the layer's pitch table
        int layer = -1;
        float vel = 0.f;           // 0..1
        // LFO and noise
        float lfoPhase = 0.f, lfoElapsed = 0.f, lfoRateMul = 1.f, lfoOut = 0.f;
        float noise = 0.f, noiseTimer = 0.f;
        // glide: semitones still to go, falling to 0
        float glide = 0.f, glideRate = 0.f;
        float pan = 0.f;           // signed pan -128..127 before modulation
        bool xfade = false;
        uint32_t age = 0;
        bool held = false;
        bool sustained = false;    // key up while the pedal is down
        double baseRatio = 1.0;    // playback ratio without bend / tune / vibrato
        int cutoff2 = 150;
        const WaveSample *ws = nullptr;
        uint32_t releaseEnd29 = 0;     // END for loop-until-release
        bool loopUntilRelease = false;
        float volCode = 0.f;       // wavesample volume + boost, as a code offset
        int cutoff = 127, filterEnvAmount = 0;
        float resKey = 0.f;  // key tracking of the resonance (set at note on)
        Env amp, filt, pit;
        // Wave modulation state (addresses in samples, relative to the
        // owner's base word address).
        uint32_t base = 0, sampleStart = 0, loopStart = 0, loopEnd = 0, sampleEnd = 0;
        int waveModType = -1;      // -1 = none
        int waveModSource = 0;
        float waveModDepth = 0.f;  // amount / 127
        uint32_t waveModRange = 0; // samples
        int64_t shift = 0;         // current loop shift in samples (types 0, 2, 6)
        int64_t startShift = 0, endShift = 0;   // types 3, 5 / 4
    };

    void startVoice(const WaveSample &ws, int note, int velocity, bool held, int layer);
    float pressureOf(const Slot &sl) const;
    float waveModValue(const Slot &sl) const;
    uint32_t nextRandom();
    int allocate();
    void updateControl(int v, float dt);
    void updateWaveMod(int v);
    float source(const Slot &sl, int src) const;
    uint16_t cutoffToK(float cutoff) const;          // cutoff units 0..150
    uint16_t cutoffToKHighpass(float cutoff) const;
    void buildFilterTables();
    // K per quarter cutoff unit, converted to the host sample rate.
    uint16_t lpK_[601] = {}, hpK_[601] = {};

    Settings s_;
    otis::ES5505 chip_;
    void updateRate();                      // s_.sampleRate from engine and voices
    void renderChip(float *ch[8], int frames);   // at the chip rate, adds
    int engine_ = kEngineEps;
    int resonance_ = 0;
    float hostRate_ = 44100.f;
    // classic: resampling from the chip rate to the host rate
    static constexpr int kChunk = 256;      // host frames per step
    static constexpr int kChipMax = 1024;   // chip frames per step (52.1k -> 22.05k: < 620)
    std::vector<float> rs_;                 // 8 channels * (kSincTaps + kChipMax): history, new
    float rsPrev_[8] = {};                  // (unused since the sinc)
    double rsPhase_ = 0.0;
    // the sinc kernel (Kaiser window): kSincPhases + 1 phases of kSincTaps taps, for the
    // ratio of updateRate()
    static constexpr int kSincTaps = 24, kSincPhases = 256;
    std::vector<float> sinc_;
    void buildSinc();
    bool rsLive_[8] = {};                   // a channel has sounded within the kernel's reach
    float dcX_[8] = {}, dcY_[8] = {};       // MIRAGE: the DC blocker (5 Hz) of each channel
    std::vector<int16_t> ram_;
    std::vector<uint32_t> wsBase_;     // word address per wavesample slot
    Instrument inst_;
    bool loaded_ = false;
    int patch_ = 0;
    uint32_t clock_ = 0;
    Slot slots_[otis::ES5505::kVoices];
    int counter_ = 0;
    float mod_[kSrcCount] = {};
    float polyPressure_[128] = {};
    uint32_t rng_ = 0x2545f491u;
    Offsets off_;
    float bend_ = 0.f, vibDepth_ = 0.f, vibRate_ = 5.5f, vibPhase_ = 0.f, volume_ = 1.f;
    int busOverride_ = -1;
    int bendRange_ = 2;
    bool sustain_ = false;
    void releaseSlot(int v);
};

// Envelope time table (panel 0..99 -> seconds), measured on the original OS.
float envelopeSeconds(int panelValue);

} // namespace eps
