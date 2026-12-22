// eps_plug_pdoly8_core: pdoly8_core.c (instruments/pdoly8/pd/pdoly8_core.c) compiled into the native EPSP host
// (eps_plugin.h). In the Bela project its copy under plug/ (dist_native.py, includes there
// made relative); in the repository the Makefile's -I flags (PLUGFLAGS) find its headers.
#if __has_include("plug/instruments/pdoly8/pd/pdoly8_core.c.inc")
#include "plug/instruments/pdoly8/pd/pdoly8_core.c.inc"
#else
#include "../../../pdoly8/pd/pdoly8_core.c"
#endif
