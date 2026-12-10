# tapedelay~: Airwindows TapeDelay2 (MIT) as a Pd object (send effect by default).
#   make            build for this machine into pd/
#   make mac-zig    universal macOS binary and the help patch into bin/macos (zig, llvm-lipo)
#   make bela-gem   cross-built for the Bela Gem (zig) into ../../build/bela-gem (beside the
#                   instruments; make dist puts it on the branch pd)
#   make clean
# Needs only a C++17 compiler; the engine is in pd/tapedelay2_core.h, m_pd.h from ../sverb/third_party.

SRC   = pd/tapedelay~.cpp
INC   = -I../sverb/third_party/pd
FLAGS = -std=c++17 -Wno-unused-function -O2 -fPIC -fvisibility=hidden $(INC)
ZIG  ?= python3 -m ziglang
LIPO ?= llvm-lipo-18

ifeq ($(shell uname -s),Darwin)
EXT    = pd_darwin
LDFLAG = -shared -undefined dynamic_lookup -mmacosx-version-min=10.13
else
EXT    = pd_linux
LDFLAG = -shared
endif
CXX ?= c++

all: pd/tapedelay~.$(EXT)
pd/tapedelay~.$(EXT): $(SRC) pd/tapedelay2_core.h
	$(CXX) $(FLAGS) $(LDFLAG) -o '$@' '$(SRC)'

# ---- macOS package, cross-built from Linux -----------------------------------
MACDIR = bin/macos
mac-zig: $(SRC)
	mkdir -p $(MACDIR)
	for a in aarch64 x86_64; do \
	  $(ZIG) c++ -target $$a-macos.11.0 $(FLAGS) -shared -Wl,-undefined,dynamic_lookup \
	    -o $(MACDIR)/tapedelay.$$a '$(SRC)' || exit 1; \
	done
	$(LIPO) -create $(MACDIR)/tapedelay.aarch64 $(MACDIR)/tapedelay.x86_64 -output '$(MACDIR)/tapedelay~.pd_darwin'
	rm -f $(MACDIR)/tapedelay.aarch64 $(MACDIR)/tapedelay.x86_64
	cp 'pd/tapedelay~-help.pd' $(MACDIR)/

# ---- Bela Gem (64-bit ARM, Cortex-A53), cross-built from Linux ------------------
# glibc 2.31 or newer on the board, libc++ linked in. On the board itself a plain make works too.
GEMDIR = ../../build/bela-gem
bela-gem: $(SRC)
	mkdir -p $(GEMDIR)
	$(ZIG) c++ -target aarch64-linux-gnu.2.31 -mcpu=cortex_a53 $(FLAGS) -shared -s \
	  -o '$(GEMDIR)/tapedelay~.pd_linux' '$(SRC)'

gen:
	python3 tools/gen_help.py

clean:
	rm -f pd/*.pd_linux pd/*.pd_darwin

.PHONY: all mac-zig bela-gem gen clean
