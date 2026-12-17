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

Contents: `eps_bench`, `bench.sh`, `bela-sync.sh`
