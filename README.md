# bela-workstation native (Bela Gem)

The native programs of [bela-workstation](https://github.com/maltepeter2000/bela-workstation)
for the Bela Gem (aarch64, no Pd). Made from the branch eps-native by `make dist-native`; do
not edit here.

## Install (on the Mac, once)

    cd ~/Documents
    git clone -b native --single-branch https://github.com/maltepeter2000/bela-workstation.git bela-native

## Update and copy to the Bela

    cd ~/Documents/bela-native
    git pull
    sh bela-sync.sh                 # -> /root/eps-native on root@bela-multi.local

## eps_bench: what the parts of eps cost

Stop the running Bela project first (nothing else should run). Then on the Bela:

    ssh root@bela-multi.local
    sh /root/eps-native/bench.sh "<image in /root/eps-lib>" "<instrument>"

It measures 1-20 held notes of the instrument, every ROM effect of the EPS-16 PLUS (ESP per
block) and the 68000's real-time routine, each in microseconds per block of 64 and as the
share of one core; it finds ROM and OS in `/root/eps-lib` like eps~. The output is also
written to `/root/eps-native/bench-<date>.txt`. Options: `eps_bench` without arguments.

Each ROM effect also runs a second time as native code: the effect program is translated to
C++, compiled by the Bela's own compiler (clang++, else g++) and kept in
`/root/eps-lib/esp-cache` (it comes from the ROM: it stays there, never in a repository). The
line "compiled" gives its time, the line below it whether its output is the interpreter's to
the bit. The first run compiles every effect (several seconds each); later runs take them
from the cache.

## epsp: the native EPS Performance System (first version)

`bela-sync.sh` also puts the project into `/root/Bela/projects/epsp`: it runs from the Bela IDE
(set its make parameters once to `CPPFLAGS=-std=c++17`). Or from a shell, after stopping the
running project:

    sh /root/eps-native/epsp.sh          # build (first time: a few minutes) and run
    sh /root/eps-native/epsp.sh stop

It plays the tracks of EPS instruments from `/root/eps-lib` with the EPS effect, notes from
the keyboard, the Launch Control XL 3 (DAW port) as the surface, audio on outputs 1-2.
`/root/eps-native/epsp.conf` (made on the first run) names the ports; `auto` finds them by name
(`amidi -l`; the program prints every port it sees), or give them: `keys hw:1,0,0`, `lcxl3 hw:2,0,1`.
MIDI out of the tracks (MIDI OUT channel, MIDI SEND, LOCAL, MIDI PORT in the track settings) goes to
`out usb <port>` (auto: a port named Cirklon, else the first other MIDI device, e.g. a UM-ONE), `out din1 <port>`, `out din2 <port>` (auto: the
LCXL3's DIN MIDI Out and Out 2, firmware 1.1 on; `none`: no port); MIDI PORT ALL sends to all of
them. What arrives at the LCXL3's DIN MIDI In reaches the tracks by itself (its main port is one
of the keys ports). Notes passed through never go back out of the device they came from (no MIDI
loop with a sequencer on the LCXL3's DIN In and Out); `echo on` in epsp.conf allows it. What it can do so far: the project doc lcxl3-surface.md.

Plugin tracks (9-16): juno, tx81z and poly800 from the browser's folder PLUGINS. The TX81Z
needs its ROM `tx81z-v1.6.bin` (and `tx81z.nvram`) in `/root/eps-lib/PLUGINS` or `/root/eps-lib`:
your own files, never part of this branch.

Contents: `eps_bench`, `bench.sh`, `bela-sync.sh`, `epsp.sh`, `epsp/`
