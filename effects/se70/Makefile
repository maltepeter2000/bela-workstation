# se70~: the Boss SE-70 on Gearmulator's emulation of the unit (OL-3S), for the Mac. The Gearmulator sources are
# not in this repo: tools/fetch_gearmulator.sh puts the pinned commit into third_party/gearmulator-src, or point
# GEARMULATOR at a checkout of it (with the dsp56300 submodule and its asmjit).
#   make            build for this machine into pd/ (Linux or a Mac with its own compiler, for testing)
#   make mac-zig    universal macOS binary, help patch, clap and skpreset into bin/macos (zig, llvm-lipo)
#   make gen        the parameter table (tools/gen_params.py) and the help patch (tools/gen_help.py)
#   make clean
# Needs C++20. m_pd.h and g_canvas.h are in third_party/pd. The ROM of your SE-70 is read at run time.

GEARMULATOR ?= third_party/gearmulator-src
G     = $(GEARMULATOR)
SRCS  = $(addprefix $(G)/,$(shell cat tools/sources.txt))
INC   = -Ipd -Ithird_party/pd -I$(G)/source/cpu/dsp56300/source -I$(G)/source/cpu -I$(G)/source -I$(G)/source/framework \
        -I$(G)/source/3rdparty -I$(G)/source/ronaldo -I$(G)/source/cpu/dsp56300/source/asmjit/src -I$(G)/source/ronaldo/ol3s
DEFS  = -DASMJIT_STATIC -DNDEBUG -DRELEASE
OPT   = -O3 -ffast-math -fno-stack-protector -fPIC -fvisibility=hidden -w
ZIG  ?= python3 -m ziglang
LIPO ?= llvm-lipo-18
BUILD = ../../build/se70

ifeq ($(shell uname -s),Darwin)
EXT = pd_darwin
LDF = -shared -undefined dynamic_lookup
else
EXT = pd_linux
LDF = -shared
endif
CC  ?= cc
CXX ?= c++

# ---- one set of objects per target: $(1) name, $(2) C compiler, $(3) C++ compiler, $(4) extra flags, $(5) skip
define engine
$(BUILD)/$(1)/obj/%.o: $(G)/%.cpp
	@mkdir -p $$(dir $$@)
	$(3) -std=gnu++20 $(INC) $(DEFS) $(OPT) $(4) -c $$< -o $$@
$(BUILD)/$(1)/obj/%.o: $(G)/%.c
	@mkdir -p $$(dir $$@)
	$(2) $(INC) $(DEFS) $(OPT) $(4) -c $$< -o $$@
$(BUILD)/$(1)/obj/compat_hostAudioWorkgroup.o: third_party/compat/synthLib/hostAudioWorkgroup.cpp
	@mkdir -p $$(dir $$@)
	$(3) -std=gnu++20 $(INC) $(DEFS) $(OPT) $(4) -c $$< -o $$@
OBJS_$(1) = $$(patsubst $(G)/%,$(BUILD)/$(1)/obj/%.o,$$(basename $$(filter-out $(5),$(SRCS)))) \
            $$(if $(5),$(BUILD)/$(1)/obj/compat_hostAudioWorkgroup.o)
$(BUILD)/$(1)/libgearmulator.a: $$(OBJS_$(1))
	rm -f $$@
	$(6) rcs $$@ $$^
endef

HOSTWG = $(G)/source/framework/synthLib/hostAudioWorkgroup.cpp
$(eval $(call engine,host,$(CC),$(CXX),,,ar))
$(eval $(call engine,mac-arm64,$(ZIG) cc -target aarch64-macos.11.0,$(ZIG) c++ -target aarch64-macos.11.0,-Ithird_party/compat,$(HOSTWG),$(ZIG) ar))
$(eval $(call engine,mac-x86_64,$(ZIG) cc -target x86_64-macos.11.0,$(ZIG) c++ -target x86_64-macos.11.0,-Ithird_party/compat,$(HOSTWG),$(ZIG) ar))

check:
	@test -f $(G)/source/ronaldo/ol3s/ol3sLib/ol3s.cpp || { echo "no Gearmulator sources in $(G): run tools/fetch_gearmulator.sh"; exit 1; }

ifneq ($(wildcard $(G)/source/ronaldo/ol3s/ol3sLib/ol3s.cpp),)
all: pd/se70~.$(EXT)
else
all:
	@echo "se70~: no Gearmulator sources in $(G), skipped (tools/fetch_gearmulator.sh)"
endif
pd/se70~.$(EXT): pd/se70~.cpp pd/se70_params.h $(BUILD)/host/libgearmulator.a
	$(CXX) -std=gnu++20 $(INC) $(DEFS) -O2 -fPIC -fvisibility=hidden $(LDF) -o '$@' pd/se70~.cpp $(BUILD)/host/libgearmulator.a -lpthread

# ---- macOS package, cross-built from Linux ----------------------------------------------------
MACDIR = bin/macos
mac-zig: check $(BUILD)/mac-arm64/libgearmulator.a $(BUILD)/mac-x86_64/libgearmulator.a pd/se70~.cpp pd/se70_params.h
	mkdir -p $(MACDIR)
	$(ZIG) c++ -target aarch64-macos.11.0 -std=gnu++20 $(INC) $(DEFS) -O2 -fPIC -fvisibility=hidden -w -shared \
	  -Wl,-undefined,dynamic_lookup -o $(MACDIR)/se70.arm64 pd/se70~.cpp $(BUILD)/mac-arm64/libgearmulator.a
	$(ZIG) c++ -target x86_64-macos.11.0 -std=gnu++20 $(INC) $(DEFS) -O2 -fPIC -fvisibility=hidden -w -shared \
	  -Wl,-undefined,dynamic_lookup -o $(MACDIR)/se70.x86_64 pd/se70~.cpp $(BUILD)/mac-x86_64/libgearmulator.a
	$(LIPO) -create $(MACDIR)/se70.arm64 $(MACDIR)/se70.x86_64 -output '$(MACDIR)/se70~.pd_darwin'
	rm -f $(MACDIR)/se70.arm64 $(MACDIR)/se70.x86_64
	cp 'pd/se70~-help.pd' ../dep5/pd/vrs23-clap.wav ../vrs23/skpreset.pd $(MACDIR)/

bela-gem:
	@echo "se70~: Mac only, no Bela Gem build"

gen:
	python3 tools/gen_params.py
	python3 tools/gen_help.py

clean:
	rm -f pd/*.pd_linux pd/*.pd_darwin

.PHONY: all check mac-zig bela-gem gen clean
.DEFAULT_GOAL := all
