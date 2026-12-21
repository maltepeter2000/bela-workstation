# epsfx~: the effects of the Ensoniq EPS-16 PLUS as a Pd object of their own. The engine is the
# one of eps~ (instruments/eps: es5510, eps_fx, the 68000 core Musashi); the ROM and OS of the
# user's EPS are read from the library at run time.
#   make            build for this machine into pd/
#   make mac-zig    universal macOS binary and the help patch into bin/macos (zig, llvm-lipo)
#   make bela-gem   cross-built for the Bela Gem (zig) into ../../build/bela-gem
#   make gen        the help patch
#   make clean

EPS   = ../../instruments/eps
ENG   = $(EPS)/pd/engine
MUS   = $(EPS)/third_party/musashi
SRC   = pd/epsfx~.cpp $(ENG)/es5510.cpp $(ENG)/eps_fx.cpp $(ENG)/eps_loader.cpp $(ENG)/eps_mirage.cpp $(ENG)/eps_fs.cpp
MUSASHI = $(MUS)/m68kcpu.c $(MUS)/m68kops.c
MFLAGS = -DM68K_INSTRUCTION_HOOK=M68K_OPT_ON -I$(MUS)
INC   = -I$(ENG) -I$(EPS)/third_party/pd $(MFLAGS)
FLAGS = -std=c++17 -O2 -fPIC -fvisibility=hidden -pthread $(INC)
ZIG  ?= python3 -m ziglang
LIPO ?= llvm-lipo-18
OBJ   = ../../build/epsfx

ifeq ($(shell uname -s),Darwin)
EXT    = pd_darwin
LDFLAG = -shared -undefined dynamic_lookup -mmacosx-version-min=10.13
else
EXT    = pd_linux
LDFLAG = -shared
endif
CXX ?= c++
CC  ?= cc

all: pd/epsfx~.$(EXT)
pd/epsfx~.$(EXT): $(SRC) $(wildcard $(ENG)/*.h)
	mkdir -p $(OBJ)
	for m in $(MUSASHI); do $(CC) -O2 -w -fPIC $(MFLAGS) -c $$m -o $(OBJ)/host-$$(basename $$m .c).o || exit 1; done
	$(CXX) $(FLAGS) $(LDFLAG) -o '$@' $(SRC) $(OBJ)/host-m68kcpu.o $(OBJ)/host-m68kops.o

# ---- macOS package, cross-built from Linux -----------------------------------
MACDIR = bin/macos
mac-zig: $(SRC)
	mkdir -p $(MACDIR) $(OBJ)
	for a in aarch64 x86_64; do \
	  for m in $(MUSASHI); do \
	    $(ZIG) cc -target $$a-macos.11.0 -O2 -w -fPIC $(MFLAGS) -c $$m -o $(OBJ)/mac-$$a-$$(basename $$m .c).o || exit 1; \
	  done; \
	  $(ZIG) c++ -target $$a-macos.11.0 $(FLAGS) -shared -Wl,-undefined,dynamic_lookup \
	    -o $(MACDIR)/epsfx.$$a $(SRC) $(OBJ)/mac-$$a-m68kcpu.o $(OBJ)/mac-$$a-m68kops.o || exit 1; \
	done
	$(LIPO) -create $(MACDIR)/epsfx.aarch64 $(MACDIR)/epsfx.x86_64 -output '$(MACDIR)/epsfx~.pd_darwin'
	rm -f $(MACDIR)/epsfx.aarch64 $(MACDIR)/epsfx.x86_64
	cp 'pd/epsfx~-help.pd' pd/vrs23-clap.wav $(MACDIR)/

# ---- Bela Gem (64-bit ARM, Cortex-A53), cross-built from Linux ------------------
GEMDIR = ../../build/bela-gem
bela-gem: $(SRC)
	mkdir -p $(GEMDIR) $(OBJ)
	for m in $(MUSASHI); do \
	  $(ZIG) cc -target aarch64-linux-gnu.2.31 -mcpu=cortex_a53 -O2 -w -fPIC $(MFLAGS) -c $$m -o $(OBJ)/gem-$$(basename $$m .c).o || exit 1; \
	done
	$(ZIG) c++ -target aarch64-linux-gnu.2.31 -mcpu=cortex_a53 $(FLAGS) -shared -s \
	  -o '$(GEMDIR)/epsfx~.pd_linux' $(SRC) $(OBJ)/gem-m68kcpu.o $(OBJ)/gem-m68kops.o
	cp 'pd/epsfx~-help.pd' pd/vrs23-clap.wav $(GEMDIR)/

gen:
	python3 tools/gen_help.py

clean:
	rm -f pd/*.pd_linux pd/*.pd_darwin

.PHONY: all mac-zig bela-gem gen clean
