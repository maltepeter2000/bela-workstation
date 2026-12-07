# Shared by effects/dep5 and effects/re3: the Gearmulator engine (DEP-5 and RE-3 share the 8097 core, the MB87126
# chip and the analog path) and the build targets. Set NAME (dep5 or re3) before including it.
DEP5  := $(dir $(lastword $(MAKEFILE_LIST)))
GM    = $(DEP5)third_party/gearmulator
ENGINE = $(wildcard $(GM)/cpu/mcs96/*.cpp) $(GM)/framework/baseLib/md5.cpp $(GM)/framework/synthLib/hostRateBridge.cpp \
         $(GM)/ronaldo/custom_chips/mb87126_002/mb87126.cpp \
         $(addprefix $(GM)/ronaldo/candyverb/candyVerbLib/,analogIo.cpp board.cpp firmware.cpp laneRom.cpp patch.cpp rom.cpp sysex.cpp) \
         $(if $(filter re3,$(NAME)),$(addprefix $(GM)/ronaldo/digispace/digiSpaceLib/,board.cpp firmware.cpp patch.cpp rom.cpp))
SRC   = pd/$(NAME)~.cpp $(ENGINE)
INC   = -I$(DEP5)pd -Ipd -I$(DEP5)third_party/compat -I$(GM)/framework -I$(GM) -I$(GM)/cpu -I$(GM)/ronaldo \
        -I$(GM)/ronaldo/candyverb -I$(GM)/ronaldo/digispace -I$(DEP5)third_party/pd
FLAGS = -std=c++20 -O2 -fPIC -fvisibility=hidden -pthread -w $(INC)
ZIG  ?= python3 -m ziglang
LIPO ?= llvm-lipo-18

ifeq ($(shell uname -s),Darwin)
EXT    = pd_darwin
LDFLAG = -shared -undefined dynamic_lookup -mmacosx-version-min=10.15
else
EXT    = pd_linux
LDFLAG = -shared
endif
CXX ?= c++
HDRS = $(wildcard pd/*.h $(DEP5)pd/*.h)

all: pd/$(NAME)~.$(EXT)
pd/$(NAME)~.$(EXT): $(SRC) $(HDRS)
	$(CXX) $(FLAGS) $(LDFLAG) -o '$@' $(SRC)

# ---- macOS package, cross-built from Linux -----------------------------------
MACDIR = bin/macos
mac-zig: $(SRC) $(HDRS)
	mkdir -p $(MACDIR)
	for a in aarch64 x86_64; do \
	  $(ZIG) c++ -target $$a-macos.11.0 $(FLAGS) -shared -Wl,-undefined,dynamic_lookup \
	    -o $(MACDIR)/$(NAME).$$a $(SRC) || exit 1; \
	done
	$(LIPO) -create $(MACDIR)/$(NAME).aarch64 $(MACDIR)/$(NAME).x86_64 -output '$(MACDIR)/$(NAME)~.pd_darwin'
	rm -f $(MACDIR)/$(NAME).aarch64 $(MACDIR)/$(NAME).x86_64
	cp 'pd/$(NAME)~-help.pd' $(DEP5)pd/vrs23-clap.wav $(DEP5)../vrs23/skpreset.pd $(MACDIR)/

# ---- Bela Gem (64-bit ARM, Cortex-A53), cross-built from Linux ------------------
# glibc 2.31 or newer on the board, libc++ linked in. On the board itself a plain make works too.
GEMDIR = $(DEP5)../../build/bela-gem
bela-gem: $(SRC) $(HDRS)
	mkdir -p $(GEMDIR)
	$(ZIG) c++ -target aarch64-linux-gnu.2.31 -mcpu=cortex_a53 $(FLAGS) -shared -s \
	  -o '$(GEMDIR)/$(NAME)~.pd_linux' $(SRC)
	cp 'pd/$(NAME)~-help.pd' $(DEP5)pd/vrs23-clap.wav $(DEP5)../vrs23/skpreset.pd $(GEMDIR)/

gen:
	python3 $(DEP5)tools/gen_text.py
	python3 tools/gen_help.py

clean:
	rm -f pd/*.pd_linux pd/*.pd_darwin

.PHONY: all mac-zig bela-gem gen clean
