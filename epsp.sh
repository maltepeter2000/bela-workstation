#!/bin/sh
# usage: sh epsp.sh [build|run|stop]   (default: run)
# The native EPSP: copies the project epsp to /root/Bela/projects/epsp, builds it there (C++17)
# and runs it. The first build takes a few minutes. Settings: /root/eps-native/epsp.conf
# (library, keys <port|auto>, lcxl3 <port|auto>, gain); auto: by name from amidi -l.
D=$(cd "$(dirname "$0")" && pwd)
P=/root/Bela/projects/epsp
mkdir -p "$P"
cp -p "$D"/epsp/* "$P"/    # -p keeps the times: make rebuilds only what changed
# the first version's default (fixed ports) becomes auto
OLD=$(printf 'library /root/eps-lib\nkeys hw:1,0,0\nlcxl3 hw:2,0,1')
[ -f "$D/epsp.conf" ] && [ "$(cat "$D/epsp.conf")" = "$OLD" ] && rm "$D/epsp.conf"
[ -f "$D/epsp.conf" ] || printf 'library /root/eps-lib\nkeys auto\nlcxl3 auto\n' > "$D/epsp.conf"
case ${1:-run} in
  build) make -C /root/Bela PROJECT=epsp CPPFLAGS="-std=c++17" ;;
  stop)  make -C /root/Bela stop ;;
  *)     make -C /root/Bela PROJECT=epsp CPPFLAGS="-std=c++17" run ;;
esac
