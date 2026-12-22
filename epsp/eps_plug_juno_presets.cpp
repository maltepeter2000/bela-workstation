// eps_plug_juno_presets: juno_presets.cpp (instruments/juno/pd/engine/juno_presets.cpp) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the Makefile's -I flags (PLUGFLAGS) find its headers.
#define JUNO_HOST_BUILD 1
#ifndef JUNO_OVERSAMPLE
#define JUNO_OVERSAMPLE 2
#endif
#if __has_include("plug/instruments/juno/pd/engine/juno_presets.cpp.inc")
#include "plug/instruments/juno/pd/engine/juno_presets.cpp.inc"
#else
#include "../../../juno/pd/engine/juno_presets.cpp"
#endif
