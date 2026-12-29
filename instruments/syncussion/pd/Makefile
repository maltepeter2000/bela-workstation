# syncussion~ -- drum synthesizer after the Pearl Syncussion SY-1, for Pure Data.
#
#   make                 build for this machine
#   make install         copy into Pd's externals folder (see PDLIBDIR)
#   make mac-zig         universal macOS binary into ../bin/macos (zig, llvm-lipo)
#   make test            render every preset and check it
#
# Needs no data files. The engine is syncussion_core.h (header only; the native EPSP builds it too).

lib.name = syncussion~
class.sources = syncussion~.cpp
datafiles = syncussion~-help.pd

cflags = -std=c++17 -fvisibility=hidden
suppress-wunused = yes
ifeq ($(shell uname -s),Darwin)
cflags += -mmacosx-version-min=10.13
endif

PDLIBBUILDER_DIR = ../pd-lib-builder
include $(PDLIBBUILDER_DIR)/Makefile.pdlibbuilder

ZIG  ?= python3 -m ziglang
LIPO ?= llvm-lipo-18
MACDIR = ../bin/macos
mac-zig: syncussion~.cpp syncussion_core.h
	mkdir -p $(MACDIR)
	for a in aarch64 x86_64; do \
	  $(ZIG) c++ -target $$a-macos.11.0 -O2 -std=c++17 -I../third_party/pd \
	    -fPIC -fvisibility=hidden -shared -Wl,-undefined,dynamic_lookup \
	    -o $(MACDIR)/syncussion.$$a 'syncussion~.cpp' || exit 1; \
	done
	$(LIPO) -create $(MACDIR)/syncussion.aarch64 $(MACDIR)/syncussion.x86_64 -output '$(MACDIR)/syncussion~.pd_darwin'
	rm -f $(MACDIR)/syncussion.aarch64 $(MACDIR)/syncussion.x86_64
	cp 'syncussion~-help.pd' $(MACDIR)/

gen:
	python3 ../tools/gen_syncussion_help.py

test: syncussion_test.cpp syncussion_core.h
	$(CXX) -O2 -std=c++17 -Wall -Wextra -o /tmp/syncussion_test syncussion_test.cpp && /tmp/syncussion_test

.PHONY: mac-zig gen test
