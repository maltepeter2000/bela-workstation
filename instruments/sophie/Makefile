# sophie: every target is made in pd/ (the Pd package: external and help patch; the synthesis: third_party/digisophie).
#   make            build for this machine (into pd/)
#   make install    into Pd's externals folder (pd-lib-builder, see PDLIBDIR)
#   make mac-zig    universal macOS binary and the help patch into bin/macos (zig, llvm-lipo)
#   make gen        the help patch
#   make test       render every preset, check level, decay and that nothing is NaN
#   make clean
TARGETS = all install mac-zig gen test clean
$(TARGETS):
	$(MAKE) -C pd $@
.PHONY: $(TARGETS)
