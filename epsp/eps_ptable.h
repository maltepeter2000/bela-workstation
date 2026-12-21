// eps_ptable — the pitch table commands of the EPS-16 PLUS (Musician's Manual 6-22 to 6-24:
// EDIT, COPY, DELETE, EXTRAPOLATE PITCH TABLE) and eps~'s own: equal divisions of an interval,
// a scale of intervals over a root (one interval per degree) and Scala files (.scl, .kbm).
//
// A table holds the note every key A0..C8 plays (PitchTable in eps_loader.h); a layer plays
// table t with its pitch table value t + 2. Not real-time safe.
#pragma once

#include <string>
#include <vector>

#include "eps_loader.h"

namespace eps {

// The table the layer plays (0..7), or -1.
int layerPitchTable(const Instrument &in, int layer);

// EDIT PITCH TABLE: the layer's table, or a new one (STANDARD, named PITCH TBL n) that the
// layer then plays. false: "NO MORE PITCH TABLES" (eight in an instrument).
bool createPitchTable(Instrument &in, int layer, int &table, std::string &err);

// DELETE PITCH TABLE: the layer plays STANDARD; the table goes when no other layer plays it.
bool deletePitchTable(Instrument &in, int layer, std::string &err);

// COPY PITCH TABLE: the layer's table into another instrument (a free place there); table =
// its number there (0..7).
bool copyPitchTable(const Instrument &from, int layer, Instrument &to, int &table, std::string &err);

// EXTRAPOLATE PITCH TABLE: keys lo..hi (MIDI notes) are the pattern: hi - lo keys make one
// period (hi plays the period above lo); the rest of the keyboard repeats it.
bool extrapolatePitchTable(PitchTable &t, int lo, int hi, std::string &err);

// An interval of the list (names as in the Huygens-Fokker list of interval names that Scala
// uses, plus 5/2, 3/1 and 4/1), smallest first.
struct NamedInterval { int num, den; const char *name; double cents() const; };
const std::vector<NamedInterval> &intervalList();
int intervalIndex(int num, int den);            // its place in the list, -1 if not there
std::string intervalText(int k);                // "3/2 PERFECT FIFTH"

// Equal steps: `steps` equal divisions of `periodCents`; key root plays its own note.
void equalPitchTable(PitchTable &t, int steps, double periodCents, int root);

// A scale: degree k (1..n) is degreeCents[k-1] above the root, the last is the period; the
// root plays its own note (plus offsetCents).
void scalePitchTable(PitchTable &t, const std::vector<double> &degreeCents, int root, double offsetCents = 0.0);

// Scala: a .scl text (degrees in cents or ratios, the last the period) and, if not empty, a
// .kbm text (map size, first/last note, middle note, reference note and frequency, octave
// degree, the mapping). Without .kbm: degree 0 on `root`, standard tuning there. Keys a .kbm
// leaves unmapped keep their standard note.
bool parseScala(const std::string &scl, std::vector<double> &degreeCents, std::string &description, std::string &err);
bool scalaPitchTable(PitchTable &t, const std::string &scl, const std::string &kbm, int root, std::string &err);

} // namespace eps
