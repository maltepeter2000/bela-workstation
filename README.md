# bela-workstation for Pd

The instruments and effects of [bela-workstation](https://github.com/maltepeter2000/bela-workstation)
ready to use: one folder for Pd on the Mac (`.pd_darwin`, universal) and on the Bela Gem
(`.pd_linux`, aarch64). Made from main by `make dist`; do not edit here.

## Install

Mac:

    cd ~/Documents/Pd/externals
    git clone -b pd --single-branch https://github.com/maltepeter2000/bela-workstation.git bela-workstation

then add `~/Documents/Pd/externals/bela-workstation` once under Pd's Preferences -> Path.

Bela Gem (with network; else clone on the Mac and copy the folder, see `bela-sync.sh`):

    cd /root/Bela/projects/pd-externals
    git clone -b pd --single-branch https://github.com/maltepeter2000/bela-workstation.git bela-workstation

and in the project's `_main.pd`: `[declare -path ../pd-externals/bela-workstation]`. Ready
projects that do this are in `bela-projects/` (juno, tx81zn-pd, tx81z-pd, rack4: juno,
d50, cz4 and pdoly8 at once on channels 1-4, and eps: the EPS-16 PLUS sampler with the 16
tracks and plugins of epsp, its library in `/root/eps-lib`): copy one to
`/root/Bela/projects/` and run it (tx81z needs its ROM `tx81z-v1.6.bin` beside the externals).

From the Mac (git pull there, then copy to the Bela over the network):

    cd ~/Documents/Pd/externals/bela-workstation
    git pull
    sh bela-sync.sh                          # the externals
    sh bela-sync.sh root@bela-multi.local eps    # the externals and the project eps

## Update

    git pull

Your user banks (`*user-bank.*`), the ROMs (`d50_pcm.bin`, `tx81z-v1.6.bin`) and `*.nvram`
go into this folder too; they are not in git, so `git pull` never touches them.

## Contents

| Object | | | Help |
|---|---|---|---|
| `cz1~` | Mac | Bela Gem | `cz1~-help.pd` |
| `cz4~` | Mac | Bela Gem | `cz4~-help.pd` |
| `d50rev~` | Mac | Bela Gem | `d50rev~-help.pd` |
| `d50~` | Mac | Bela Gem | `d50~-help.pd` |
| `dep5~` | Mac | Bela Gem | `dep5~-help.pd` |
| `epsfx~` | Mac | Bela Gem | `epsfx~-help.pd` |
| `eps~` | Mac | Bela Gem | `eps~-help.pd` |
| `juno~` | Mac | Bela Gem | `juno~-help.pd` |
| `pdoly8~` | Mac | Bela Gem | `pdoly8~-help.pd` |
| `re3~` | Mac | Bela Gem | `re3~-help.pd` |
| `sverb~` | Mac | Bela Gem | `sverb~-help.pd` |
| `tapedelay~` | Mac | Bela Gem | `tapedelay~-help.pd` |
| `tx81zn~` | Mac | Bela Gem | `tx81zn~-help.pd` |
| `tx81z~` | Mac | Bela Gem | `tx81z~-help.pd` |
| `vrs23~` (abstraction) | Mac | Bela Gem | `vrs23~-help.pd` |
