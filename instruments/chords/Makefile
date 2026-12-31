# chords: every target is made in pd/ (the Pd package: chords~, lofichords~ and their help patches).
#   make            build for this machine (into pd/)
#   make install    into Pd's externals folder (pd-lib-builder, see PDLIBDIR)
#   make mac-zig    universal macOS binaries and the help patches into bin/macos (zig, llvm-lipo)
#   make gen        the help patches
#   make tables     pd/chords_tables.h from the ES5510-and-ES5505-code repository (ESP=<folder>)
#   make test       render every preset, check level, release, pitch and the cut of a new key
#   make clean
TARGETS = all install mac-zig gen tables test clean
$(TARGETS):
	$(MAKE) -C pd $@
.PHONY: $(TARGETS)
