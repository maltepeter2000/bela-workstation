// eps_scales.h — the scales of the pads' notes (KEYS, held mode button), per track: the 16 of
// the Sequentix Cirklon's scale list (Peter's photos, 2026-12-23), in its order. The steps are
// the usual definitions of these names (the Cirklon's own tables are not published); "all
// notes" is chromatic.
#pragma once
#include <string>

namespace eps {

struct Scale {
    const char *name;            // as the Cirklon shows it (upper case on the LCXL3)
    int n;                       // notes per octave
    int step[12];                // semitones above the root
};

constexpr int kScaleCount = 16;
inline const Scale *scales() {
    static const Scale k[kScaleCount] = {
        {"ALL NOTES", 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
        {"MAJOR", 7, {0, 2, 4, 5, 7, 9, 11}},
        {"AEOLIAN", 7, {0, 2, 3, 5, 7, 8, 10}},
        {"HARMONIC MIN.", 7, {0, 2, 3, 5, 7, 8, 11}},
        {"MELODIC MINOR", 7, {0, 2, 3, 5, 7, 9, 11}},   // ascending
        {"BLUES 1", 6, {0, 3, 5, 6, 7, 10}},             // minor blues
        {"PENTATONIC", 5, {0, 2, 4, 7, 9}},              // major pentatonic
        {"MIXOLYDIAN", 7, {0, 2, 4, 5, 7, 9, 10}},
        {"LYD. DIM.", 7, {0, 2, 3, 6, 7, 9, 11}},        // lydian diminished
        {"BLUES 2", 6, {0, 2, 3, 4, 7, 9}},              // major blues
        {"AUGMENTED", 6, {0, 3, 4, 7, 8, 11}},
        {"ARABIAN", 7, {0, 2, 4, 5, 6, 8, 10}},          // major locrian
        {"BALINESE", 5, {0, 1, 3, 7, 8}},                // pelog
        {"HUNGARIAN 1", 7, {0, 2, 3, 6, 7, 8, 11}},      // hungarian minor
        {"ORIENTAL", 7, {0, 1, 4, 5, 6, 9, 10}},
        {"RAGA-TODI", 7, {0, 1, 3, 6, 7, 8, 11}},
    };
    return k;
}

// pad i (0..) of a scale from root (0-11 above C3) and octave shift: its MIDI note
inline int scaleNote(int scale, int root, int oct, int i) {
    const Scale &s = scales()[scale < 0 || scale >= kScaleCount ? 0 : scale];
    const int n = 60 + root + 12 * (oct + i / s.n) + s.step[i % s.n];
    return n < 0 ? 0 : n > 127 ? 127 : n;
}

// a MIDI note with its octave as the EPS counts (60 = C3): "C#2"
inline std::string noteOct(int n) {
    static const char *const k[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(k[((n % 12) + 12) % 12]) + std::to_string(n / 12 - 2);
}

inline const char *noteName(int pc) {
    static const char *const k[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return k[((pc % 12) + 12) % 12];
}

}  // namespace eps
