# Gearmulator (excerpt)

From [dsp56300/gearmulator](https://github.com/dsp56300/gearmulator) (The Usual Suspects), commit 2ab95b6,
GPL-3.0 (LICENSE.md). Only what the DEP-5 (CandyVerb) and the RE-3 (DigiSpace) need, unchanged, in the
folders of the original:

- `cpu/common`, `cpu/mcs96`: the Intel 8096/8097 core (without its tests)
- `ronaldo/custom_chips/mb87126_002`, `mb654119`: the reverb chip, the chorus chip
- `ronaldo/candyverb/candyVerbLib`: board, analog path, firmware, patch, ROM, SysEx of the DEP-5 (without
  `device.*`, `panelInput.h`: the plugin side, done in `pd/dep5_unit.h`)
- `ronaldo/digispace/digiSpaceLib`: the same for the RE-3 (without `device.*`: `../re3/pd/re3_unit.h`)
- `framework/baseLib/md5.*`, `framework/synthLib/hostRateBridge.*`, `delayLine.h`
- `ronaldo/parameterDescriptions_candyverb.json`, `parameterDescriptions_digispace.json`: the plugins'
  value texts, for `tools/gen_text.py`

`../compat` replaces `baseLib/filesystem.h` and `synthLib/romLoader.h` (the plugin's platform layer) with the
few POSIX functions the ROM loaders use.

To update: copy the same files from a newer Gearmulator, `make gen`, build, and compare `pd/dep5_unit.h` and
`../re3/pd/re3_unit.h` with the new `device.cpp` of each.
