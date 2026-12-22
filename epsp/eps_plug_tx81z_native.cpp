// eps_plug_tx81z_native: txnative.cpp (instruments/tx81z/src/native/txnative.cpp) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the Makefile's -I flags (PLUGFLAGS) find its headers.
#if __has_include("plug/instruments/tx81z/src/native/txnative.cpp.inc")
#include "plug/instruments/tx81z/src/native/txnative.cpp.inc"
#else
#include "../../../tx81z/src/native/txnative.cpp"
#endif
