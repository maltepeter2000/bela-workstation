# bela-workstation: the same target in every instrument and effect (see README.md "Building").
#   make bela-gem   all instruments cross-built for the Bela Gem into build/bela-gem
#   make mac-zig    all Mac packages (instruments/*/bin/macos)
#   make gen        all generated files
#   make dist       the branch pd (one folder for Pd's externals, git pull): mac-zig, bela-gem,
#                   then common/tools/dist.py; make dist-push pushes it
#   make all, make clean
INSTRUMENTS = juno d50 cz4 pdoly8 tx81z eps
EFFECTS = sverb epsfx dep5 re3 d50rev tapedelay
TARGETS = all mac-zig bela-gem gen clean
$(TARGETS):
	@for i in $(INSTRUMENTS); do $(MAKE) -C instruments/$$i $@ || exit 1; done
	@for e in $(EFFECTS); do $(MAKE) -C effects/$$e $@ || exit 1; done
	@if [ "$@" = gen ]; then python3 rack/gen_rack.py; fi
	@if [ "$@" = gen ]; then python3 launchcontrol/tools/gen_probe.py launchcontrol/lcxl3probe.pd; fi
.PHONY: $(TARGETS)

dist: mac-zig bela-gem
	python3 common/tools/dist.py
dist-push: dist
	python3 common/tools/dist.py --push
.PHONY: dist dist-push
