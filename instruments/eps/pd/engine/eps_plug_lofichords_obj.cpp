// eps_plug_lofichords_obj: lofichords~.cpp (instruments/chords/pd/lofichords~.cpp) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the file finds its headers beside it.
#if __has_include("plug/instruments/chords/pd/lofichords~.cpp.inc")
#include "plug/instruments/chords/pd/lofichords~.cpp.inc"
#else
#include "../../../chords/pd/lofichords~.cpp"
#endif
