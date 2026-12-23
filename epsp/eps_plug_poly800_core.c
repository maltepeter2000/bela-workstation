// eps_plug_poly800_core: poly800_core.c (instruments/poly800mk3/pd/poly800_core.c) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the Makefile's -I flags (PLUGFLAGS) find its headers.
#if __has_include("plug/instruments/poly800mk3/pd/poly800_core.c.inc")
#include "plug/instruments/poly800mk3/pd/poly800_core.c.inc"
#else
#include "../../../poly800mk3/pd/poly800_core.c"
#endif
