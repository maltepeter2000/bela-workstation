# sophie~ -- metallic percussion after digisophie, for Pure Data.
#
#   make                 build for this machine
#   make install         copy into Pd's externals folder (see PDLIBDIR)
#   make mac-zig         universal macOS binary into ../bin/macos (zig, llvm-lipo)
#   make test            render every preset and check it
#
# Needs no data files. The engine is sophie_core.h with ../third_party/digisophie/sophie.c (MIT).

DS = ../third_party/digisophie
lib.name = sophie~
class.sources = sophie~.cpp
common.sources = $(DS)/sophie.c
datafiles = sophie~-help.pd

cflags = -I$(DS) -fvisibility=hidden
suppress-wunused = yes
ifeq ($(shell uname -s),Darwin)
cflags += -mmacosx-version-min=10.13
endif

PDLIBBUILDER_DIR = ../pd-lib-builder
include $(PDLIBBUILDER_DIR)/Makefile.pdlibbuilder
cxx.flags += -std=c++17

ZIG  ?= python3 -m ziglang
LIPO ?= llvm-lipo-18
MACDIR = ../bin/macos
mac-zig: sophie~.cpp sophie_core.h $(DS)/sophie.c
	mkdir -p $(MACDIR)
	for a in aarch64 x86_64; do \
	  $(ZIG) cc -target $$a-macos.11.0 -O2 -I$(DS) -fPIC -c -o $(MACDIR)/ds.$$a.o $(DS)/sophie.c || exit 1; \
	  $(ZIG) c++ -target $$a-macos.11.0 -O2 -std=c++17 -I../third_party/pd -I$(DS) \
	    -fPIC -fvisibility=hidden -shared -Wl,-undefined,dynamic_lookup \
	    -o $(MACDIR)/sophie.$$a 'sophie~.cpp' $(MACDIR)/ds.$$a.o || exit 1; \
	done
	$(LIPO) -create $(MACDIR)/sophie.aarch64 $(MACDIR)/sophie.x86_64 -output '$(MACDIR)/sophie~.pd_darwin'
	rm -f $(MACDIR)/sophie.aarch64 $(MACDIR)/sophie.x86_64 $(MACDIR)/ds.*.o
	cp 'sophie~-help.pd' $(MACDIR)/

gen:
	python3 ../tools/gen_sophie_help.py

test: sophie_test.cpp sophie_core.h $(DS)/sophie.c
	$(CC) -O2 -I$(DS) -c -o /tmp/sophie_ds.o $(DS)/sophie.c
	$(CXX) -O2 -std=c++17 -Wall -Wextra -I$(DS) -o /tmp/sophie_test sophie_test.cpp /tmp/sophie_ds.o && /tmp/sophie_test

.PHONY: mac-zig gen test
