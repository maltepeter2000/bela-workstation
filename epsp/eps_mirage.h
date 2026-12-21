// eps_mirage — Ensoniq Mirage disk images (.img / .edm, 450 560 bytes) as EPS instruments.
//
// The EPS OS can load Mirage sounds itself (LOAD MIRAGE-DSK SOUND); this does the same job
// here, so Mirage disks in the library open like EPS images: each sound half on the disk
// (SOUND 1 LOWER ... SOUND 3 UPPER, as its directory byte says) is one instrument, best played
// with ENGINE MIRAGE.
//
// Disk layout (Giebler; "Ensoniq Mirage Disk Image Layout", R-Massive): 80 tracks of five
// 1024-byte sectors and one 512-byte sector (5632 bytes), the sounds on the large sectors only:
// sound half n (L1 U1 L2 U2 L3 U3) starts at track 2 + 13 n, one parameter sector, then 64 KB of
// unsigned 8-bit samples. Sound directory byte: track 32, sector 5, its last byte (bit 1 + n).
// The parameter sector is laid out as the program dump (Advanced Sampler's Guide 3.4): byte 0
// the revision, eight wavesample control blocks of 24 bytes from 1, segment lists, four program
// parameter blocks of 36 bytes from 481.
//
// What becomes of it (choices of ours, marked where only approximate):
//   - the 64 KB as one wavesample's data (8 bit -> 16 bit, a zero byte ends a wavesample: the
//     DOC halts there), every Mirage wavesample a copy of it with its own pages and loop;
//   - each of the 4 programs a layer (+ a second layer for oscillator 2 when the mix uses it,
//     detuned), program n in patch n (00 0* *0 **);
//   - keys: from the program's initial wavesample upward, the first whose top key is not below
//     the key (as the Mirage OS looks it up); top key 0..60 = MIDI 36..96; the ends extended;
//   - pitch: plays at the recorded speed (one byte per DOC scan, 29 411.76 Hz) at
//     key 99.66 - 12 (coarse + fine / 256) on the lower half, 24 keys higher on the upper
//     (measured with the Mirage OS 3.2 on SND-A01 in ensoniq-mirage-reborn);
//   - envelopes, filter, LFO, detune, relative amplitude: approximate (the Mirage's time and
//     level curves are not known here; see eps_mirage.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "eps_loader.h"

namespace eps {

constexpr size_t kMirageImageSize = 450560;

// True for a Mirage disk image (its size; EPS floppies are 819 200 bytes).
bool isMirageImage(const std::vector<uint8_t> &img);
// The sound halves on the disk (0..5 = SOUND 1 LOWER, SOUND 1 UPPER, ... SOUND 3 UPPER).
std::vector<int> mirageSounds(const std::vector<uint8_t> &img);
std::string mirageSoundName(int half);
// One sound half as an EPS instrument (with its file bytes: saveable as an EFE).
bool mirageInstrument(const std::vector<uint8_t> &img, int half, Instrument &out, std::string &err);

} // namespace eps
