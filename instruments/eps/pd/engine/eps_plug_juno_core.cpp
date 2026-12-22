// eps_plug_juno_core: juno_core.cpp (instruments/juno/pd/juno_core.cpp) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the Makefile's -I flags (PLUGFLAGS) find its headers.
#define JUNO_HOST_BUILD 1
#ifndef JUNO_OVERSAMPLE
#define JUNO_OVERSAMPLE 2
#endif
#if __has_include("plug/instruments/juno/pd/juno_core.cpp.inc")
#include "plug/instruments/juno/pd/juno_core.cpp.inc"
#else
#include "../../../juno/pd/juno_core.cpp"
#endif
