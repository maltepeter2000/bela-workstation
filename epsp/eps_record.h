// eps_record — the wave recorder of eps~: a recording becomes a wavesample of the
// instrument, as on the EPS-16 PLUS (Musician's Manual, section 5: Sampling).
//
//   new wavesample   in the selected layer; it gets the keys from the midpoint to the
//                    root key of the next wavesample below to the midpoint to the next
//                    one above (the whole keyboard when it is the first)
//   replace          the selected wavesample; its keys and parameters stay, its loop
//                    points too when they fit into the new sample
//   new layer        a new layer (up to 8) with the recording on every key
//   new instrument   UNNAMED INST, as the OS creates it, with the recording on every key
//
// Not real-time safe (allocates); call from Pd's scheduler, not from the audio thread.
#pragma once

#include <string>
#include <vector>

#include "eps_loader.h"

namespace eps {

enum class RecordDest { NewWaveSample = 0, Replace = 1, NewLayer = 2, NewInstrument = 3, NewChop = 4, ReplaceChop = 5 };

// The recording at an EPS sample rate: band-limited (windowed sinc, cutoff 0.45 of the
// lower rate, as the EPS's input filter follows the sample rate) and 16 bit. filter false:
// no band limit (the input filter off), linear interpolation: what lies above half the new
// rate folds back (aliasing, on purpose).
std::vector<int16_t> resampleRecording(const std::vector<float> &in, double fromHz, double toHz, bool filter = true);
// The sampling input of the EPS classic (engine CLASSIC), after rommix0/Ensoniq-EPS-Emulator
// (GPL-3.0): the input filter (XR-1008 switched capacitor low pass, 4th order Butterworth at
// fclk / 50 = 100 kHz / (17 - code), a pole at 28 kHz, a high pass at 1.6 Hz), sampled and held
// at the EPS rate (what passes the filter above half the rate folds back), companded into the
// DOC II's 13-bit converter and expanded again. Assumptions: the filter code is the highest
// whose corner stays under 0.45 x the rate (the OS's choice is not known here); the expansion
// curve is a power law through the one known point (half scale in -> ~1680 of 4096 out) and
// straight above, the ROM's table is not used.
std::vector<int16_t> classicSampling(const std::vector<float> &in, double fromHz, double toHz);

// Put a recording (at the rate of rateIndex, see kRecordRateIndex) into the instrument.
// layer: position in Instrument::layers, ws: the wavesample to replace. Returns the
// number of the wavesample, 0 on error; layerOut = its layer's position.
int placeRecording(Instrument &in, RecordDest dest, int layer, int ws, const std::vector<int16_t> &pcm,
                   int rateIndex, int root, int &layerOut, std::string &err);

// CHOP: the recording cut at its transients (sens 1..10: how small a rise counts, limit 2..32:
// the most pieces, the strongest cuts kept), each piece a wavesample of one key from root
// upwards (root key that key, no loop, start and end of its piece; the first holds the data,
// the others are copies of it). ReplaceChop first deletes the layer's copies and what they
// copy. layer -1: a new layer. Returns the first wavesample, 0 on error; count = the pieces.
std::vector<uint32_t> findChops(const std::vector<int16_t> &pcm, double rate, int sens, int limit);
int placeChop(Instrument &in, int layer, bool replace, const std::vector<int16_t> &pcm, int rateIndex,
              int root, int sens, int limit, int &count, std::string &err);

// Root key of a new wavesample: the keys of the layer between the midpoints to the
// neighbours' root keys (as the OS does after PLAY ROOT KEY).
void splitAtRoot(Instrument &in, int layer, int ws);

// The keys lo..hi of the layer play the wavesample. Keys it had below (above) the new
// range go to the wavesample of the key below (above) its old range, as when the split
// point moves on the EPS; none if there is no such key.
void setKeyRange(Instrument &in, int layer, int ws, int lo, int hi);

// WaveSample::keyLow / keyHigh of the layer's wavesamples from its key map.
void updateKeyRanges(Instrument &in, int layer);

// AUTO SAMPLE (epsp): a new instrument from takes of a plugin, one per key and velocity
// layer. vel: the layers' velocity ranges (layer k = vel[k]); each take its layer, root key,
// keys lo..hi and data (at the rate of rateIndex). Every layer plays in every patch.
// loop: a loop in the held part (before sustain = the sample where the key went up), found by
// findSustainLoop and cross faded, LOOP UNTIL RELEASE (the tail plays after the key); none if
// no good one is there. No loop: forward, no loop.
struct AutoTake {
    int layer = 0, root = 60, lo = 21, hi = 108;
    bool loop = false;
    uint32_t sustain = 0;
    std::vector<int16_t> pcm;
};

// A loop in data[from, to): its end near `to`, its start where the data around it is most like
// the data around the end (both rising zero crossings), at least minLen long. Then the end of
// the loop is cross faded into the data before its start (fade samples, equal power). False:
// no place found (too short, silent).
bool findSustainLoop(std::vector<int16_t> &d, uint32_t from, uint32_t to, uint32_t minLen, uint32_t fade,
                     uint32_t &ls, uint32_t &le);
bool buildAutoSample(Instrument &in, const std::vector<AutoTake> &takes,
                     const std::vector<std::pair<int, int>> &vel, int rateIndex,
                     const std::string &name, std::string &err);

// Free sample memory (words) beside the instrument: the EPS-16 PLUS has 1024K words.
constexpr long kSampleMemoryWords = 1024L * 1024L;
long freeWords(const Instrument &in);

} // namespace eps
