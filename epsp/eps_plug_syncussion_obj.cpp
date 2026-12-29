// eps_plug_syncussion_obj: syncussion~.cpp (instruments/syncussion/pd/syncussion~.cpp) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the Makefile's -I flags (PLUGFLAGS) find its headers.
#if __has_include("plug/instruments/syncussion/pd/syncussion~.cpp.inc")
#include "plug/instruments/syncussion/pd/syncussion~.cpp.inc"
#else
#include "../../../syncussion/pd/syncussion~.cpp"
#endif
