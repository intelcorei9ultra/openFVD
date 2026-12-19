#!/bin/sh
# Builds FVD++ with qmake into build/<config>/.
#   sh scripts/build.sh [release|debug]
# Set QMAKE to pick a specific Qt (default: qmake6, else qmake).
set -e

CONFIG="${1:-release}"
case "$CONFIG" in release|debug) ;; *) echo "usage: $0 [release|debug]" >&2; exit 1 ;; esac

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build/$CONFIG"

if [ -z "$QMAKE" ]; then
    if command -v qmake6 >/dev/null 2>&1; then QMAKE=qmake6; else QMAKE=qmake; fi
fi
JOBS="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)"

mkdir -p "$BUILD"
cd "$BUILD"
"$QMAKE" "$ROOT/fvd.pro" "CONFIG+=$CONFIG"
make -j"$JOBS"
echo "Built in $BUILD"
