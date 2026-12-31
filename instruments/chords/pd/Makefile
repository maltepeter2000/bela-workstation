# chords~ and lofichords~ -- one key plays a chord of four notes (Peter's ESP programs CHORDS and
# LOFI CHORDS, after the chord model of Plaits), for Pure Data.
#
#   make                 build for this machine
#   make install         copy into Pd's externals folder (see PDLIBDIR)
#   make mac-zig         universal macOS binaries into ../bin/macos (zig, llvm-lipo)
#   make test            render every preset of both and check them
#   make tables          chords_tables.h from the ES5510-and-ES5505-code repository (ESP=<folder>)
#
# Needs no data files. The engine is chords_core.h (header only; the native EPSP builds it too).

lib.name = chords~
class.sources = chords~.cpp lofichords~.cpp
datafiles = chords~-help.pd lofichords~-help.pd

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
mac-zig: chords~.cpp lofichords~.cpp chords_core.h chords_tables.h
	mkdir -p $(MACDIR)
	for o in chords lofichords; do \
	  for a in aarch64 x86_64; do \
	    $(ZIG) c++ -target $$a-macos.11.0 -O2 -std=c++17 -I../third_party/pd \
	      -fPIC -fvisibility=hidden -shared -Wl,-undefined,dynamic_lookup \
	      -o $(MACDIR)/$$o.$$a "$$o~.cpp" || exit 1; \
	  done; \
	  $(LIPO) -create $(MACDIR)/$$o.aarch64 $(MACDIR)/$$o.x86_64 -output "$(MACDIR)/$$o~.pd_darwin" || exit 1; \
	  rm -f $(MACDIR)/$$o.aarch64 $(MACDIR)/$$o.x86_64; \
	done
	cp 'chords~-help.pd' 'lofichords~-help.pd' $(MACDIR)/

gen:
	python3 ../tools/gen_chords_help.py

ESP ?= ../../../../es5510-and-es5505-code
tables:
	python3 ../tools/gen_tables.py $(ESP)

test: chords_test.cpp chords_core.h chords_tables.h
	$(CXX) -O2 -std=c++17 -Wall -Wextra -o /tmp/chords_test chords_test.cpp && /tmp/chords_test

.PHONY: mac-zig gen tables test
