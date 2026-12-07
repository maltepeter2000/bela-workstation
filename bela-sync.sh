#!/bin/sh
# Copies this folder from the Mac to the Bela Gem (when the Bela has no network for git pull).
# usage: sh bela-sync.sh [host] [project ...]   (default host: root@bela-multi.local)
#   the externals into /root/Bela/projects/pd-externals/bela-workstation, and each project
#   named (a folder of bela-projects: juno, tx81zn-pd, tx81z-pd, rack4, eps) into
#   /root/Bela/projects/<project>
# Your files on the Bela (user banks, ROMs, nvram, the EPS library) stay: only adds and updates.
HOST=${1:-root@bela-multi.local}
[ $# -gt 0 ] && shift
DIR=/root/Bela/projects/pd-externals/bela-workstation
cd "$(dirname "$0")" || exit 1
ssh "$HOST" "mkdir -p $DIR" || exit 1
if ssh "$HOST" "command -v rsync" >/dev/null 2>&1; then
  rsync -av --exclude .git --exclude '*.pd_darwin' ./ "$HOST:$DIR/"
else          # no rsync on the board: copy what is in git (your files there stay)
  git ls-files | grep -v '\.pd_darwin$' | tar cf - -T - | ssh "$HOST" "tar xf - -C $DIR"
fi
for P in "$@"; do              # the projects named: their files, nothing of yours there goes
  [ -d "bela-projects/$P" ] || { echo "bela-sync: no project $P in bela-projects"; continue; }
  ssh "$HOST" "mkdir -p /root/Bela/projects/$P" || exit 1
  tar cf - -C "bela-projects/$P" . | ssh "$HOST" "tar xf - -C /root/Bela/projects/$P"
  echo "bela-sync: project $P -> /root/Bela/projects/$P"
done
