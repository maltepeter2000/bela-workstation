#!/bin/sh
# The Gearmulator sources se70~ is built from: the pinned commit and the one submodule it needs (dsp56300 with
# asmjit). Into third_party/gearmulator-src (not in git, see .gitignore). Usage: tools/fetch_gearmulator.sh
set -e
COMMIT=2ab95b6a98ec7af914bc26897287e20ec93aa475
DIR="$(dirname "$0")/../third_party/gearmulator-src"
if [ ! -d "$DIR/.git" ]; then
  git clone --filter=blob:none --no-checkout https://github.com/dsp56300/gearmulator.git "$DIR"
fi
cd "$DIR"
git fetch --depth 1 origin "$COMMIT" 2>/dev/null || git fetch origin
git checkout -q "$COMMIT"
git submodule update --init --depth 1 source/cpu/dsp56300
(cd source/cpu/dsp56300 && git submodule update --init --depth 1)
echo "gearmulator $(git rev-parse --short HEAD) in $DIR"
