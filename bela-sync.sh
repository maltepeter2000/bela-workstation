#!/bin/sh
# Copies this folder from the Mac to the Bela Gem: /root/eps-native.
# usage: sh bela-sync.sh [host]   (default host: root@bela-multi.local)
HOST=${1:-root@bela-multi.local}
DIR=/root/eps-native
cd "$(dirname "$0")" || exit 1
ssh "$HOST" "mkdir -p $DIR" || exit 1
git ls-files | tar cf - -T - | ssh "$HOST" "rm -rf $DIR/epsp && tar xf - -C $DIR && chmod +x $DIR/eps_bench" || exit 1
echo "bela-sync: -> $HOST:$DIR"
