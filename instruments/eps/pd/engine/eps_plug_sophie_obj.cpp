// eps_plug_sophie_obj: sophie~.cpp (instruments/sophie/pd/sophie~.cpp) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the Makefile's -I flags (PLUGFLAGS) find its headers.
#if __has_include("plug/instruments/sophie/pd/sophie~.cpp.inc")
#include "plug/instruments/sophie/pd/sophie~.cpp.inc"
#else
#include "../../../sophie/pd/sophie~.cpp"
#endif
