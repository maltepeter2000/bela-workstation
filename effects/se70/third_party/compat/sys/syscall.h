/* bela-workstation, se70~ Mac build: zig's macOS headers have no sys/syscall.h. Gearmulator's threadtools.cpp only
   uses it on Linux (SYS_gettid). */
#pragma once
