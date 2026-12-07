# dep5~: the Roland DEP-5 on Gearmulator's emulation of the unit (third_party/gearmulator, GPL-3.0), with the ROM of
# your DEP-5 read at run time. The engine is shared with re3~ (../re3).
#   make            build for this machine into pd/
#   make mac-zig    universal macOS binary and the help patch into bin/macos (zig, llvm-lipo)
#   make bela-gem   cross-built for the Bela Gem (zig) into ../../build/bela-gem
#   make gen        the value texts (tools/gen_text.py) and the help patch (tools/gen_help.py)
#   make clean
# Needs a C++20 compiler; m_pd.h and g_canvas.h are in third_party/pd.

NAME  = dep5
include engine.mk

# ---- rlfx-bench: the CPU share of dep5~ and re3~ without Pd (tools/rlfx_bench.cpp) ---------------
BENCH = tools/rlfx_bench.cpp $(ENGINE) $(addprefix $(GM)/ronaldo/digispace/digiSpaceLib/,board.cpp firmware.cpp patch.cpp rom.cpp)
bench: $(BENCH)
	$(CXX) -std=c++20 -O2 -pthread -w $(INC) -I../re3/pd -o rlfx-bench $(BENCH)
bench-gem: $(BENCH)
	mkdir -p $(GEMDIR)
	$(ZIG) c++ -target aarch64-linux-gnu.2.31 -mcpu=cortex_a53 -std=c++20 -O2 -pthread -w $(INC) -I../re3/pd -s \
	  -o $(GEMDIR)/rlfx-bench $(BENCH)
.PHONY: bench bench-gem
