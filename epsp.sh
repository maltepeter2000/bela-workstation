#!/bin/sh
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
