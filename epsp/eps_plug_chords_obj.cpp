// eps_plug_chords_obj: chords~.cpp (instruments/chords/pd/chords~.cpp) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the file finds its headers beside it.
#if __has_include("plug/instruments/chords/pd/chords~.cpp.inc")
#include "plug/instruments/chords/pd/chords~.cpp.inc"
#else
#include "../../../chords/pd/chords~.cpp"
#endif
