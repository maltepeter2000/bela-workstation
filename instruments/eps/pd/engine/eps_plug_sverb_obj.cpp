// eps_plug_sverb_obj: sverb~.cpp (effects/sverb/pd/sverb~.cpp) compiled into the native EPSP host as
// an FX track effect (eps_nfx.h). In the Bela project its copy under plug/ (dist_native.py,
// includes there made relative); in the repository the Makefile's -I flags (PLUGFLAGS) find its headers.
// (the external's and its library's own warnings are not the host's: off here)
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wunknown-warning-option"
#pragma clang diagnostic ignored "-Wcast-function-type-mismatch"
#else
#pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif
#pragma GCC diagnostic ignored "-Wcast-function-type"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#if __has_include("plug/effects/sverb/pd/sverb~.cpp.inc")
#include "plug/effects/sverb/pd/sverb~.cpp.inc"
#else
#include "../../../../effects/sverb/pd/sverb~.cpp"
#endif
