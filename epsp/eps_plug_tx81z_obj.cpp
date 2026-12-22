// eps_plug_tx81z_obj: tx81zn~.cpp (instruments/tx81z/pd/tx81zn~.cpp) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the Makefile's -I flags (PLUGFLAGS) find its headers.
#if __has_include("plug/instruments/tx81z/pd/tx81zn~.cpp.inc")
#include "plug/instruments/tx81z/pd/tx81zn~.cpp.inc"
#else
#include "../../../tx81z/pd/tx81zn~.cpp"
#endif
