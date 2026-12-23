// eps_layerlib: single layers between instruments (Peter 2026-12-23: a library of all transwave
// layers, each loadable on its own, to put new transwave instruments together).
//   layerIsTranswave  a layer whose wavesamples play as TRANSWAVE (wave mod type 7)
//   importLayer       a layer of another instrument with its wavesamples, their data and its
//                     pitch table: appended (LOAD LAYER ADD) or in place of a layer (REPLACE)
//   layerAlone        a layer as an instrument of its own (the library's files)
//   layerHash         its sound (data and parameters, not the names)
//   layerDataHash     its samples alone (what each wavesample plays, start to end): the layers
//                     of a transwave instrument that play the same wave with another root key,
//                     loop position, modulation or detune count as one (Peter 2026-12-23: the
//                     library had them 6-8 times)
#pragma once
#include <cstdint>
#include <string>

#include "eps_loader.h"

namespace eps {

bool layerIsTranswave(const Instrument &in, int layer);
// at < 0: appended (at most 8 layers), else in place of layer `at` (its wavesamples go, unless
// another layer plays copies of them). selLayer / selWs: where it landed.
bool importLayer(Instrument &dst, const Instrument &src, int srcLayer, int at, int &selLayer, int &selWs,
                 std::string &err);
// the instrument keeps src's key range and transpose; named `name`
bool layerAlone(const Instrument &src, int layer, const std::string &name, Instrument &out, std::string &err);
uint64_t layerHash(const Instrument &in, int layer);
uint64_t layerDataHash(const Instrument &in, int layer);
// the sample words a layer brings (each wavesample with its own data, as importLayer copies)
long layerWords(const Instrument &in, int layer);

}  // namespace eps
