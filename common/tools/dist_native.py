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
EPS = os.path.join(REPO, "instruments", "eps")


def make_list(mk, name):
    """the files of a variable of the eps Makefile (NAME = a b $(OTHER) ...), $(...) expanded"""
    line = next(l for l in mk.splitlines() if l.startswith(name + " = "))
    out = []
    for w in line.split("=", 1)[1].split():
        out += make_list(mk, w[2:-1]) if w.startswith("$(") else [w]
    return out


def engine_sources():
    """The engine's .cpp / .c files as the Makefile lists them (ENGINE: CORE and HOST, PLUGC), and
    every header / .inc."""
    mk = open(os.path.join(EPS, "pd", "Makefile")).read()
    cpps = [os.path.join(EPS, "pd", f) for f in make_list(mk, "ENGINE") + make_list(mk, "PLUGC")]
    eng = os.path.join(EPS, "pd", "engine")
    rest = [os.path.join(eng, f) for f in sorted(os.listdir(eng)) if f.endswith((".h", ".inc"))]
    return cpps + rest


# The plugins' sources (eps_plug_*.cpp / .c include them): copied under plug/ as the repository
# has them (plug/instruments/juno/pd/juno~.cpp.inc ...), .cpp / .c renamed .inc (the Bela builds
# only the wrappers), and every #include "..." made relative to the copy, as the plugins' own
# builds find them (beside the file, then their -I folders: the Makefile's PLUGFLAGS). Pd's
# header m_pd.h is the shim's: pdshim/m_pd.h.
PLUG_INC = [os.path.join(EPS, "pd", "engine", "pdshim"), os.path.join(REPO, "instruments", "juno", "pd", "engine"),
            os.path.join(REPO, "instruments", "tx81z", "src", "native"),
            os.path.join(REPO, "instruments", "d50", "pd", "engine"),
            os.path.join(REPO, "effects", "sverb", "third_party", "signalsmith"),
            os.path.join(REPO, "instruments", "sophie", "third_party", "digisophie")]


def plug_copy(dst, src, done):
    """src (a file of the repository) into the project dst, its includes rewritten; returns its path there"""
    src = os.path.normpath(src)
    shim = os.path.join(EPS, "pd", "engine", "pdshim")
    if os.path.dirname(src) == shim:
        rel = os.path.join("pdshim", os.path.basename(src))
    else:
        rel = os.path.join("plug", os.path.relpath(src, REPO))
        if rel.endswith((".cpp", ".c")):
            rel += ".inc"
    if src in done:
        return rel
    done[src] = rel
    out = os.path.join(dst, rel)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    if os.path.dirname(src) == shim:
        shutil.copy2(src, out)
        return rel
    lines = []
    for ln in open(src, encoding="utf-8", errors="surrogateescape").read().split("\n"):
        t = ln.strip()
        if t.startswith("#include \"") or t.startswith("# include \""):
            name = t.split('"')[1]
            found = None
            for d in [os.path.dirname(src)] + PLUG_INC:
                c = os.path.normpath(os.path.join(d, name))
                if os.path.isfile(c):
                    found = c
                    break
            if found:                               # (not found: under a condition not taken, left as it is)
                r = plug_copy(dst, found, done)
                ln = ln.replace('"' + name + '"', '"' + os.path.relpath(os.path.join(dst, r), os.path.dirname(out)) + '"')
        lines.append(ln)
    open(out, "w", encoding="utf-8", errors="surrogateescape").write("\n".join(lines))
    shutil.copystat(src, out)
    return rel


def plug_sources(dst):
    """the plugins' sources the wrappers name (#include "../../../<instruments/...>")"""
    eng = os.path.join(EPS, "pd", "engine")
    done = {}
    for w in sorted(os.listdir(eng)):
        if not w.startswith("eps_plug_") and w not in ("eps_insert.cpp", "eps_host_p8tape.cpp"):   # (the inserts, the tape: engines' headers)
            continue
        for ln in open(os.path.join(eng, w)):
            if ln.startswith('#include "../../../'):
                plug_copy(dst, os.path.join(eng, ln.split('"')[1]), done)
    for f in ("m_pd.h", "g_canvas.h", "LICENSE.txt"):
        plug_copy(dst, os.path.join(eng, "pdshim", f), done)
    ss = os.path.join(REPO, "effects", "sverb", "third_party", "signalsmith")   # sverb~'s library (MIT)
    for d in ("signalsmith-basics", "signalsmith-dsp"):
        plug_copy(dst, os.path.join(ss, d, "LICENSE.txt"), done)
    plug_copy(dst, os.path.join(REPO, "instruments", "sophie", "third_party", "digisophie", "LICENSE"), done)   # (MIT)
    plug_copy(dst, os.path.join(REPO, "instruments", "chords", "third_party", "plaits", "LICENSE"), done)   # (MIT)


def epsp_project(dst):
    """The Bela project epsp: render.cpp, the engine, Musashi (flat, as the Bela builds a project
    folder); m68kfpu.c becomes .inc (m68kcpu.c includes it, the Bela would also build it alone)
    and the instruction hook is on in m68kconf.h (eps_fx needs it)."""
    os.makedirs(dst)
    shutil.copy2(os.path.join(EPS, "native", "bela", "render.cpp"), dst)
    for f in engine_sources():
        shutil.copy2(f, dst)
    shutil.copy2(os.path.join(REPO, "common", "gfx", "lkgfx.h"), dst)   # the display pictures
    plug_sources(dst)                                  # juno~ tx81zn~ poly800~ syncussion~ sophie~ chords~ lofichords~ d50rev~ sverb~
    mus = os.path.join(EPS, "third_party", "musashi")
    for f in ("m68k.h", "m68kconf.h", "m68kcpu.c", "m68kcpu.h", "m68kmmu.h", "m68kops.c", "m68kops.h", "readme.txt"):
        shutil.copy2(os.path.join(mus, f), dst)
    shutil.copy2(os.path.join(mus, "m68kfpu.c"), os.path.join(dst, "m68kfpu.inc"))
    # Musashi's generated code has unused variables: no warnings for them in the Bela build
    quiet = "#pragma GCC diagnostic ignored \"-Wunused-variable\"\n#pragma GCC diagnostic ignored \"-Wunused-but-set-variable\"\n"
    for f in ("m68kcpu.c", "m68kops.c"):
        q = os.path.join(dst, f)
        body = open(q).read()
        open(q, "w").write(quiet + body)
    cpu = os.path.join(dst, "m68kcpu.c")
    t = open(cpu).read()
    assert '#include "m68kfpu.c"' in t
    open(cpu, "w").write(t.replace('#include "m68kfpu.c"', '#include "m68kfpu.inc"'))
    conf = os.path.join(dst, "m68kconf.h")
    t = open(conf).read()
    old = "#define M68K_INSTRUCTION_HOOK       M68K_OPT_OFF"
    assert old in t
    open(conf, "w").write(t.replace(old, "#define M68K_INSTRUCTION_HOOK       M68K_OPT_ON"))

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
# Copies this folder from the Mac to the Bela Gem: /root/eps-native, and the project epsp into
# /root/Bela/projects/epsp (ready to run from the Bela IDE).
# usage: sh bela-sync.sh [host]   (default host: root@bela-multi.local)
HOST=${1:-root@bela-multi.local}
DIR=/root/eps-native
cd "$(dirname "$0")" || exit 1
ssh "$HOST" "mkdir -p $DIR" || exit 1
git ls-files | tar cf - -T - | ssh "$HOST" "rm -rf $DIR/epsp && tar xf - -C $DIR && chmod +x $DIR/eps_bench && sh $DIR/epsp.sh install" || exit 1
echo "bela-sync: -> $HOST:$DIR, project epsp in /root/Bela/projects/epsp"
"""


EPSP = r"""#!/bin/sh
# usage: sh epsp.sh [install|build|run|stop]   (default: run; install: only copy, bela-sync.sh does it)
# The native EPSP: copies the project epsp to /root/Bela/projects/epsp, builds it there (C++17)
# and runs it, on all cores (make -j). The first build takes a few minutes, later ones only
# what changed. Settings: /root/eps-native/epsp.conf
# (library, keys <port|auto>, lcxl3 <port|auto>, gain); auto: by name from amidi -l.
D=$(cd "$(dirname "$0")" && pwd)
P=/root/Bela/projects/epsp
mkdir -p "$P"
cp -pR "$D"/epsp/. "$P"/   # -p keeps the times: make rebuilds only what changed
# sources that are gone from the project (renamed, removed) go from the copy too, with their
# objects in build/: else the Bela's make builds and links them as well (2026-12-23: pdoly8)
( cd "$P" && find . -path ./build -prune -o -type f \( -name '*.c' -o -name '*.cpp' -o -name '*.h' -o -name '*.inc' \) -print |
  while read -r f; do [ -e "$D/epsp/$f" ] || rm -f "$f"; done
  for o in build/*.o; do
    [ -e "$o" ] || continue
    b=$(basename "$o" .o)
    [ -e "$b.c" ] || [ -e "$b.cpp" ] || rm -f "$o" "build/$b.d"
  done
  find plug -type d -empty -delete 2>/dev/null )
# the first version's default (fixed ports) becomes auto
OLD=$(printf 'library /root/eps-lib\nkeys hw:1,0,0\nlcxl3 hw:2,0,1')
[ -f "$D/epsp.conf" ] && [ "$(cat "$D/epsp.conf")" = "$OLD" ] && rm "$D/epsp.conf"
[ -f "$D/epsp.conf" ] || printf 'library /root/eps-lib\nkeys auto\nlcxl3 auto\n' > "$D/epsp.conf"
J=$(nproc 2>/dev/null || echo 2)   # all cores: only the changed files (and those including them) are built
case ${1:-run} in
  install) echo "epsp: project in $P (run it from the Bela IDE, make parameters CPPFLAGS=-std=c++17)" ;;
  build) make -C /root/Bela -j"$J" PROJECT=epsp CPPFLAGS="-std=c++17" ;;
  stop)  make -C /root/Bela stop ;;
  *)     make -C /root/Bela -j"$J" PROJECT=epsp CPPFLAGS="-std=c++17" run ;;
esac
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
    epsp_project(os.path.join(WT, "epsp"))
    for name, text in (("bench.sh", BENCH), ("bela-sync.sh", SYNC), ("epsp.sh", EPSP)):
        p = os.path.join(WT, name)
        open(p, "w").write(text)
        os.chmod(p, os.stat(p).st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    open(os.path.join(WT, "README.md"), "w").write(
        README.replace("{contents}", ", ".join(["`" + n + "`" for n in FILES] + ["`bench.sh`", "`bela-sync.sh`", "`epsp.sh`", "`epsp/`"])))
    open(os.path.join(WT, ".gitignore"), "w").write("bench-*.txt\nesp-cache/\nepsp.conf\n.DS_Store\n")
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
