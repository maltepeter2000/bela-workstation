// eps_plug_sophie_ds: sophie.c of digisophie (instruments/sophie/third_party/digisophie, MIT)
// compiled into the native EPSP host, the synthesis of sophie~ (eps_plug_sophie_obj.cpp). In the
// Bela project its copy under plug/ (dist_native.py).
#if __has_include("plug/instruments/sophie/third_party/digisophie/sophie.c.inc")
#include "plug/instruments/sophie/third_party/digisophie/sophie.c.inc"
#else
#include "../../../sophie/third_party/digisophie/sophie.c"
#endif
