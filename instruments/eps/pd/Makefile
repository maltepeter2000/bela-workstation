# eps~ -- Ensoniq EPS / EPS-16 PLUS / ASR-10 instruments for Pure Data.
#
#   make                 build for this machine
#   make install         copy into Pd's externals folder (see PDLIBDIR)
#   make test            engine tests (synthetic disk images, no Ensoniq data needed)
#
# Needs no data files to build. To play, put Ensoniq instruments (EFE) or disk images
# (IMG, EDE, EDA, GKH) into a folder eps/ beside your patch (or beside the external).

# CORE: what eps~ (the Pd external) is built from; HOST: the native EPSP host (eps_host*), its
# plugins and inserts (eps_insert: the D-50, Juno and Poly-800 choruses, the Basics compressor; juno~ tx81zn~ poly800~ syncussion~ sophie~ chords~ lofichords~, the FX track effects d50rev~ sverb~ through the Pd-API shim eps_pdshim, never in eps~: the shim
# defines Pd's functions); ENGINE: both (tests, tools, the native programs). PLUGC: poly800 and digisophie (C).
CORE = engine/es5510_compile.cpp engine/eps_loader.cpp engine/eps_mirage.cpp engine/es5505.cpp engine/eps_sampler.cpp engine/eps_edit.cpp engine/eps_fs.cpp engine/eps_sysex.cpp engine/eps_record.cpp engine/eps_wave.cpp engine/eps_surface.cpp engine/eps_lcxl3.cpp engine/eps_fxrun.cpp engine/es5510.cpp engine/eps_fx.cpp engine/eps_bank.cpp engine/eps_envtpl.cpp engine/eps_ptable.cpp
HOST = engine/eps_host.cpp engine/eps_host_lcx.cpp engine/eps_host_cmd.cpp engine/eps_host_session.cpp engine/eps_host_env.cpp engine/eps_host_rec.cpp engine/eps_host_fx.cpp engine/eps_host_track.cpp engine/eps_host_gfx.cpp engine/eps_host_fxtrk.cpp engine/eps_host_plug.cpp engine/eps_host_perf.cpp engine/eps_host_bank.cpp engine/eps_host_preview.cpp engine/eps_host_efx.cpp engine/eps_host_p8tape.cpp engine/eps_host_twlib.cpp engine/eps_host_auto.cpp engine/eps_layerlib.cpp engine/eps_imgwrite.cpp engine/eps_plugin.cpp engine/eps_pdshim.cpp engine/eps_nfx.cpp engine/eps_vrsmini.cpp engine/eps_insert.cpp engine/eps_airwin.cpp engine/eps_opto.cpp engine/eps_plug_d50rev_obj.cpp engine/eps_plug_sverb_obj.cpp engine/eps_plug_juno_obj.cpp engine/eps_plug_juno_core.cpp engine/eps_plug_juno_synth.cpp engine/eps_plug_juno_fx.cpp engine/eps_plug_juno_params.cpp engine/eps_plug_juno_presets.cpp engine/eps_plug_tx81z_obj.cpp engine/eps_plug_tx81z_native.cpp engine/eps_plug_tx81z_opz.cpp engine/eps_plug_tx81z_opzcore.cpp engine/eps_plug_syncussion_obj.cpp engine/eps_plug_sophie_obj.cpp engine/eps_plug_chords_obj.cpp engine/eps_plug_lofichords_obj.cpp
ENGINE = $(CORE) $(HOST)
PLUGC = engine/eps_plug_poly800_obj.c engine/eps_plug_poly800_core.c engine/eps_plug_sophie_ds.c
# the plugins' headers in the repository (in the Bela project their includes are relative)
PLUGFLAGS = -Iengine/pdshim -I../../juno/pd/engine -I../../tx81z/src/native -I../../d50/pd/engine -I../../../effects/sverb/third_party/signalsmith -I../../sophie/third_party/digisophie
# the 68000 of the effect machine (Musashi, MIT; C): compiled as C, linked in
MUSASHI = ../third_party/musashi/m68kcpu.c ../third_party/musashi/m68kops.c
MUSASHI_FLAGS = -DM68K_INSTRUCTION_HOOK=M68K_OPT_ON -I../third_party/musashi

lib.name = eps~
class.sources = eps~.cpp
common.sources = $(CORE) $(MUSASHI)
datafiles = eps~-help.pd epscc.pd epspads.pd epsedit.pd lkdisplay.pd eps.i~.pd eps.i~-help.pd epsp.i~.pd epsp.i~-help.pd epsp-slot.pd epsp-fx.pd

cflags = -Iengine $(MUSASHI_FLAGS) -fvisibility=hidden -pthread
cxx.flags = -std=c++17
ldlibs = -pthread
ifeq ($(shell uname -s),Linux)
ldlibs += -ldl
endif

# ES5510 programs as native code (compiled on the machine, loaded with dlopen): eps~ (fxcompile),
# eps_bench, esp_fuzz
ESPC = engine/es5510_compile.cpp
suppress-wunused = yes

# libc++ needs a newer deployment target than pd-lib-builder's default.
ifeq ($(shell uname -s),Darwin)
cflags += -mmacosx-version-min=10.13
endif

PDLIBBUILDER_DIR = ../pd-lib-builder
include $(PDLIBBUILDER_DIR)/Makefile.pdlibbuilder

SOURCES = eps~.cpp eps_params.h eps_lk.inc eps_lcx.inc $(CORE) $(wildcard engine/*.h) engine/es5510_frame_src.inc

# ---- macOS package, cross-built from Linux -----------------------------------
#   make mac-zig    universal binary (arm64 + x86_64) and the patches into ../bin/macos
# Needs zig (pip install ziglang) and llvm-lipo.
ZIG  ?= python3 -m ziglang
LIPO ?= llvm-lipo-18
MACDIR = ../bin/macos
mac-zig: $(SOURCES)
	mkdir -p $(MACDIR)
	for a in aarch64 x86_64; do \
	  for m in $(MUSASHI); do \
	    $(ZIG) cc -target $$a-macos.11.0 -O2 -w -fPIC $(MUSASHI_FLAGS) -c $$m -o ../build/mac-$$a-$$(basename $$m .c).o || exit 1; \
	  done; \
	  $(ZIG) c++ -target $$a-macos.11.0 -O2 -std=c++17 -Iengine -I../third_party/pd $(MUSASHI_FLAGS) \
	    -fPIC -fvisibility=hidden -shared -Wl,-undefined,dynamic_lookup \
	    -o $(MACDIR)/eps.$$a 'eps~.cpp' $(CORE) ../build/mac-$$a-*.o || exit 1; \
	done
	$(LIPO) -create $(MACDIR)/eps.aarch64 $(MACDIR)/eps.x86_64 -output '$(MACDIR)/eps~.pd_darwin'
	rm -f $(MACDIR)/eps.aarch64 $(MACDIR)/eps.x86_64
	cp 'eps~-help.pd' epscc.pd epspads.pd epsedit.pd lkdisplay.pd 'eps.i~.pd' 'eps.i~-help.pd' 'epsp.i~.pd' 'epsp.i~-help.pd' epsp-slot.pd epsp-fx.pd $(MACDIR)/

# ---- Bela Gem (64-bit ARM, Cortex-A53), cross-built from Linux ------------------
#   make bela-gem   eps~.pd_linux and the abstractions into ../../../build/bela-gem (all
#                   instruments side by side; make dist puts them on the branch pd)
# glibc 2.31 or newer on the board, libc++ linked in. On the board itself a plain make works too.
GEMDIR = ../../../build/bela-gem
bela-gem: $(SOURCES)
	mkdir -p $(GEMDIR)
	for m in $(MUSASHI); do \
	  $(ZIG) cc -target aarch64-linux-gnu.2.31 -mcpu=cortex_a53 -O2 -w -fPIC $(MUSASHI_FLAGS) -c $$m -o ../build/gem-$$(basename $$m .c).o || exit 1; \
	done
	$(ZIG) c++ -target aarch64-linux-gnu.2.31 -mcpu=cortex_a53 -O2 -std=c++17 \
	  -Iengine -I../third_party/pd -pthread $(MUSASHI_FLAGS) \
	  -fPIC -fvisibility=hidden -shared -s -o '$(GEMDIR)/eps~.pd_linux' 'eps~.cpp' $(CORE) ../build/gem-*.o -ldl
	cp epscc.pd epspads.pd lkdisplay.pd epsp-slot.pd epsp-fx.pd $(GEMDIR)/

# ---- generated files ---------------------------------------------------------
#   make gen        parameter header, controller layer, pads, editor, help patch, eps.i~ and epsp.i~ (last)
gen:
	python3 ../tools/gen_eps_tables.py
	python3 ../tools/embed_frame.py
	python3 ../tools/eps_params.py
	python3 ../tools/eps_edit_params.py
	python3 ../tools/eps_pages.py
	python3 ../tools/eps_lcxl3_pages.py
	python3 ../tools/gen_epscc.py
	python3 ../tools/gen_eps_editor.py
	python3 ../tools/gen_eps_help.py
	python3 ../../../common/tools/lkdisplay.py lkdisplay.pd
	python3 ../tools/gen_eps_inst.py
	python3 ../tools/gen_epsp.py

# ---- tests of the engine (loader, ES5505, sampler) ----------------------------
#   make test       synthetic fixtures (tests/make_fixtures.py), ASan/UBSan
# the 68000 for the tests and tools (C, built once)
MUSASHI_O = ../build/m68kcpu.o ../build/m68kops.o
PLUG_O = ../build/eps_plug_poly800_obj.o ../build/eps_plug_poly800_core.o ../build/eps_plug_sophie_ds.o
../build/%.o: ../third_party/musashi/%.c
	mkdir -p ../build
	$(CC) -O2 -w $(MUSASHI_FLAGS) -c $< -o $@
../build/eps_plug_%.o: engine/eps_plug_%.c $(wildcard ../../poly800mk3/pd/*.c ../../poly800mk3/pd/*.h)
	mkdir -p ../build
	$(CC) -O2 -std=c99 -w $(PLUGFLAGS) -c $< -o $@

TESTDIR = ../tests
FIX = ../build/fixtures
SAN = -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
# the engine for the tests, compiled once (ASan/UBSan; -MMD: rebuilt when a header changes)
SAN_O = $(patsubst engine/%.cpp,../build/san/%.o,$(ENGINE))
../build/san/%.o: engine/%.cpp
	@mkdir -p ../build/san
	$(CXX) $(SAN) -MMD -MP -Iengine $(MUSASHI_FLAGS) $(PLUGFLAGS) -c $< -o $@
-include $(SAN_O:.o=.d)
test: $(MUSASHI_O) $(PLUG_O) $(SAN_O) $(wildcard engine/*.h) $(wildcard $(TESTDIR)/*.cpp)
	mkdir -p $(FIX)
	rm -f $(FIX)/*.epsx $(FIX)/*.undo $(FIX)/*.bak $(FIX)/TEST_SYNTH_A.efe
	rm -rf $(FIX)/PERFS $(FIX)/PLUGINS/POLY800 $(FIX)/TRANSWAVES "$(FIX)/NEW DIR"
	mkdir -p $(FIX)/AFOLDER $(FIX)/PLUGINS
	python3 $(TESTDIR)/make_fixtures.py $(FIX)
	$(CXX) $(SAN) -Iengine -o ../build/test_loader $(TESTDIR)/test_loader.cpp engine/eps_loader.cpp engine/eps_mirage.cpp
	$(CXX) $(SAN) -Iengine -o ../build/fuzz_loader $(TESTDIR)/fuzz_loader.cpp $(SAN_O) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS)
	$(CXX) $(SAN) -Iengine -o ../build/render_test $(TESTDIR)/render_test.cpp $(SAN_O) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS)
	../build/test_loader $(FIX)
	../build/fuzz_loader $(FIX)
	../build/render_test $(FIX)
	$(CXX) $(SAN) -Iengine -o ../build/roundtrip $(TESTDIR)/roundtrip.cpp engine/eps_loader.cpp engine/eps_mirage.cpp
	$(CXX) $(SAN) -Iengine -o ../build/test_fs $(TESTDIR)/test_fs.cpp engine/eps_fs.cpp engine/eps_loader.cpp engine/eps_mirage.cpp
	../build/roundtrip $(FIX)/test.efe $(FIX)/test.img $(FIX)/test.ede
	../build/test_fs $(FIX)
	$(CXX) $(SAN) -Iengine -o ../build/test_record $(TESTDIR)/test_record.cpp $(SAN_O) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS)
	../build/test_record $(FIX)
	$(CXX) $(SAN) -Iengine -o ../build/test_wave $(TESTDIR)/test_wave.cpp $(SAN_O) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS)
	../build/test_wave
	$(CXX) $(SAN) -Iengine -o ../build/test_insert $(TESTDIR)/test_insert.cpp $(SAN_O) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS)
	../build/test_insert
	$(CXX) $(SAN) -Iengine -o ../build/test_imgwrite $(TESTDIR)/test_imgwrite.cpp $(SAN_O) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS)
	mkdir -p ../build/scratch
	../build/test_imgwrite $(FIX) ../build/scratch
	$(CXX) $(SAN) -Iengine -o ../build/test_envtpl $(TESTDIR)/test_envtpl.cpp engine/eps_envtpl.cpp engine/eps_loader.cpp engine/eps_mirage.cpp
	../build/test_envtpl
	$(CXX) $(SAN) -Iengine -o ../build/test_ptable $(TESTDIR)/test_ptable.cpp engine/eps_ptable.cpp engine/eps_loader.cpp engine/eps_mirage.cpp
	../build/test_ptable
	$(CXX) $(SAN) -Iengine -o ../build/test_layerlib $(TESTDIR)/test_layerlib.cpp engine/eps_layerlib.cpp engine/eps_record.cpp engine/eps_ptable.cpp engine/eps_loader.cpp engine/eps_mirage.cpp
	../build/test_layerlib
	$(CXX) $(SAN) -Iengine -o ../build/test_lcxl3 $(TESTDIR)/test_lcxl3.cpp engine/eps_lcxl3.cpp
	../build/test_lcxl3
	$(CXX) $(SAN) -Iengine -o ../build/epsp_script_t ../native/epsp_script.cpp $(SAN_O) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS) -pthread -ldl
	../build/epsp_script_t $(TESTDIR)/epsp_host.txt ../build/epsp_host.wav $(FIX)
	rm -rf ../build/sess && mkdir -p ../build/sess
	EPSP_SESSION=../build/sess/epsp-session.txt ../build/epsp_script_t $(TESTDIR)/epsp_session_a.txt ../build/sess/a.wav $(FIX)
	EPSP_SESSION=../build/sess/epsp-session.txt ../build/epsp_script_t $(TESTDIR)/epsp_session_b.txt ../build/sess/b.wav $(FIX)
	$(CXX) $(SAN) -Iengine -o ../build/test_surface $(TESTDIR)/test_surface.cpp engine/eps_surface.cpp
	../build/test_surface
	$(CXX) $(SAN) -Iengine -o ../build/test_fxcat $(TESTDIR)/test_fxcat.cpp
	../build/test_fxcat
	$(CXX) $(SAN) -Iengine -o ../build/test_fxpages $(TESTDIR)/test_fxpages.cpp
	../build/test_fxpages
	$(CXX) $(SAN) -Iengine -o ../build/test_es5510 $(TESTDIR)/test_es5510.cpp engine/es5510.cpp
	../build/test_es5510
	$(CXX) $(SAN) -Iengine -o ../build/test_bank $(TESTDIR)/test_bank.cpp engine/eps_bank.cpp
	../build/test_bank

# Tools: eps_dump (list an image, show an instrument, write its wavesamples as WAV),
# demo_real (render a demo of an instrument file), read_all_files (check an image's FAT),
# eps_fs_tool (write into an image: ls, mkdir, put, check, undo), eps_bench (the cost of
# voices, ESP and 68000 per block: tests/eps_bench.cpp), esp_fuzz (ES5510 interpreter and
# compiled code against each other: tests/esp_fuzz.cpp), demo_engines (one instrument through
# the engines EPS, CLASSIC, MIRAGE and LP RES into one WAV: tests/demo_engines.cpp).
tools: $(ENGINE) $(MUSASHI_O) $(PLUG_O)
	mkdir -p ../build
	$(CXX) -std=c++17 -O2 -o ../build/eps_dump $(TESTDIR)/eps_dump.cpp $(ENGINE) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS)
	$(CXX) -std=c++17 -O2 -o ../build/demo_real $(TESTDIR)/demo_real.cpp $(ENGINE) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS)
	$(CXX) -std=c++17 -O2 -o ../build/fxprobe $(TESTDIR)/fxprobe.cpp engine/eps_fx.cpp engine/es5510.cpp $(MUSASHI_O) $(MUSASHI_FLAGS)
	$(CXX) -std=c++17 -O2 -o ../build/read_all_files $(TESTDIR)/read_all_files.cpp engine/eps_loader.cpp engine/eps_mirage.cpp
	$(CXX) -std=c++17 -O2 -o ../build/eps_fs_tool $(TESTDIR)/eps_fs_tool.cpp engine/eps_fs.cpp engine/eps_loader.cpp engine/eps_mirage.cpp
	$(CXX) -std=c++17 -O2 -o ../build/eps_bench $(TESTDIR)/eps_bench.cpp $(ENGINE) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS) -pthread -ldl
	$(CXX) -std=c++17 -O2 -Iengine -o ../build/esp_fuzz $(TESTDIR)/esp_fuzz.cpp engine/es5510.cpp $(ESPC) -pthread -ldl
	$(CXX) -std=c++17 -O2 -o ../build/demo_engines $(TESTDIR)/demo_engines.cpp $(ENGINE) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS) -pthread -ldl
	$(CXX) -std=c++17 -O2 -o ../build/epsp_script ../native/epsp_script.cpp $(ENGINE) $(MUSASHI_O) $(PLUG_O) $(MUSASHI_FLAGS) $(PLUGFLAGS) -pthread -ldl

# eps_bench for the Bela Gem (cross-built like bela-gem): ../../../build/bela-gem/eps_bench
bench-gem: $(SOURCES) $(HOST) $(PLUGC) $(ESPC) $(TESTDIR)/eps_bench.cpp
	mkdir -p $(GEMDIR)
	for m in $(MUSASHI) $(PLUGC); do \
	  $(ZIG) cc -target aarch64-linux-gnu.2.31 -mcpu=cortex_a53 -O2 -w $(MUSASHI_FLAGS) $(PLUGFLAGS) -c $$m -o ../build/gemx-$$(basename $$m .c).o || exit 1; \
	done
	$(ZIG) c++ -target aarch64-linux-gnu.2.31 -mcpu=cortex_a53 -O2 -std=c++17 -Iengine $(MUSASHI_FLAGS) $(PLUGFLAGS) \
	  -s -o '$(GEMDIR)/eps_bench' $(TESTDIR)/eps_bench.cpp $(ENGINE) ../build/gemx-*.o -pthread -ldl

.PHONY: mac-zig bela-gem bench-gem gen test tools
