#!/usr/bin/env bash
# Run the C++ tests. They talk only to a server on 127.0.0.1 and write only to
# temporary directories, so no database, settings or network are involved.
set -euo pipefail

DESKTOP="$(cd "$(dirname "$0")/.." && pwd)"
. "$DESKTOP/tests/qt.sh"
WORK="$(mktemp -d -t bookworm-cpp)"
trap 'rm -rf "$WORK"' EXIT

cmake -S "$DESKTOP/tests/cpp" -B "$WORK" \
    "${QT_CMAKE[@]}" \
    -DCMAKE_BUILD_TYPE=Release > "$WORK/configure.log" || { cat "$WORK/configure.log"; exit 1; }
cmake --build "$WORK" -j"$(sysctl -n hw.ncpu)" > "$WORK/build.log" 2>&1 || { cat "$WORK/build.log"; exit 1; }

QT_QPA_PLATFORM=offscreen "$WORK/tst_catalogclient" "$@"
