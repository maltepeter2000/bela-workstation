#!/usr/bin/env python3
"""Builds the branch `native`: the native (Pd-free) programs for the Bela Gem, ready after git pull.

usage: python3 common/tools/dist_native.py [--push]   (make dist-native runs make bench-gem first)

The counterpart of the branch `pd` (common/tools/dist.py) for the native restructuring of eps
(project doc eps-native-plan.md). On the Mac: clone the branch once, then `git pull` and
`sh bela-sync.sh` copy it to the Bela (/root/eps-native). For now it holds eps_bench (the cost
of voices, ESP and 68000) and bench.sh; the native eps program joins it later.

The result is committed onto the branch `native` (worktree build/native-branch), one commit per
run that changed something; --push pushes it.
"""
import os
import shutil
import stat
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
WT = os.path.join(REPO, "build", "native-branch")
BRANCH = "native"
FILES = {"eps_bench": os.path.join(REPO, "build", "bela-gem", "eps_bench")}   # name -> built file

README = """# bela-workstation native (Bela Gem)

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

Contents: {contents}
"""

BENCH = r"""#!/bin/sh
# usage: sh bench.sh "<image in the library>" "<instrument>" [more eps_bench options]
# Runs eps_bench with the library /root/eps-lib, block 64 at 44.1 kHz, and keeps the output.
D=$(cd "$(dirname "$0")" && pwd)
LIB=${EPS_LIB:-/root/eps-lib}
[ $# -ge 2 ] || { echo "usage: sh bench.sh <image> <instrument> [options]"; exit 2; }
IMG=$1; INST=$2; shift 2
OUT="$D/bench-$(date +%Y%m%d-%H%M%S).txt"
chmod +x "$D/eps_bench"
command -v clang++ >/dev/null || command -v g++ >/dev/null || echo "no clang++/g++: no compiled effects"
"$D/eps_bench" --lib "$LIB" --image "$IMG" --file "$INST" --block 64 --sr 44100 --cache "$LIB/esp-cache" "$@" 2>&1 | tee "$OUT"
echo "-> $OUT"
"""

SYNC = r"""#!/bin/sh
# Copies this folder from the Mac to the Bela Gem: /root/eps-native.
# usage: sh bela-sync.sh [host]   (default host: root@bela-multi.local)
HOST=${1:-root@bela-multi.local}
DIR=/root/eps-native
cd "$(dirname "$0")" || exit 1
ssh "$HOST" "mkdir -p $DIR" || exit 1
git ls-files | tar cf - -T - | ssh "$HOST" "tar xf - -C $DIR && chmod +x $DIR/eps_bench" || exit 1
echo "bela-sync: -> $HOST:$DIR"
"""


def run(*cmd, cwd=REPO, check=True):
    return subprocess.run(cmd, cwd=cwd, check=check, capture_output=True, text=True).stdout.strip()


def worktree():
    if os.path.exists(os.path.join(WT, ".git")):
        return
    have = run("git", "branch", "--list", BRANCH)
    if not have and run("git", "ls-remote", "--heads", "origin", BRANCH, check=False):
        run("git", "fetch", "origin", f"{BRANCH}:{BRANCH}")
        have = True
    if have:
        run("git", "worktree", "add", WT, BRANCH)
    else:
        run("git", "worktree", "add", "--detach", WT)
        run("git", "checkout", "--orphan", BRANCH, cwd=WT)
        run("git", "rm", "-rfq", ".", cwd=WT, check=False)


def main():
    for n, src in FILES.items():
        if not os.path.isfile(src):
            sys.exit(f"dist-native: {src} missing (make bench-gem)")
    worktree()
    for n in os.listdir(WT):
        if n != ".git":
            p = os.path.join(WT, n)
            shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)
    for n, src in FILES.items():
        shutil.copy2(src, os.path.join(WT, n))
        os.chmod(os.path.join(WT, n), 0o755)
    for name, text in (("bench.sh", BENCH), ("bela-sync.sh", SYNC)):
        p = os.path.join(WT, name)
        open(p, "w").write(text)
        os.chmod(p, os.stat(p).st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    open(os.path.join(WT, "README.md"), "w").write(
        README.replace("{contents}", ", ".join(["`" + n + "`" for n in FILES] + ["`bench.sh`", "`bela-sync.sh`"])))
    open(os.path.join(WT, ".gitignore"), "w").write("bench-*.txt\nesp-cache/\n.DS_Store\n")
    head = run("git", "rev-parse", "--short", "HEAD")
    open(os.path.join(WT, "VERSION"), "w").write(f"eps-native {head}\n")
    run("git", "add", "-A", cwd=WT)
    if not run("git", "status", "--porcelain", cwd=WT):
        print("dist-native: nothing changed")
    else:
        msg = f"native from eps-native {head}"
        if os.environ.get("DIST_TRAILER"):
            msg += "\n\n" + os.environ["DIST_TRAILER"]
        run("git", "commit", "-qm", msg, cwd=WT)
        print("dist-native: committed", run("git", "rev-parse", "--short", "HEAD", cwd=WT))
    if "--push" in sys.argv:
        print(run("git", "-c", "push.negotiate=true", "push", "-u", "origin", BRANCH, cwd=WT))


if __name__ == "__main__":
    main()
