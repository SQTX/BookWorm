#!/usr/bin/env bash
# Run the C++ database tests. The library tests work on temporary files. The
# PostgreSQL ones get a database of their own, made here and dropped at the end,
# and keep their settings in a temporary directory.
set -euo pipefail

DESKTOP="$(cd "$(dirname "$0")/.." && pwd)"
PATH="/opt/homebrew/opt/postgresql@16/bin:$PATH"
WORK="$(mktemp -d -t bookworm-db)"
export BOOKWORM_DB_NAME="bookworm_scratch_$$"
trap 'dropdb --if-exists "$BOOKWORM_DB_NAME"; rm -rf "$WORK"' EXIT

cmake -S "$DESKTOP/tests/db" -B "$WORK" \
    -DCMAKE_PREFIX_PATH="/opt/homebrew/opt/qtbase;/opt/homebrew/opt/qtdeclarative" \
    -DQt6Qml_DIR="/opt/homebrew/opt/qtdeclarative/lib/cmake/Qt6Qml" \
    -DCMAKE_BUILD_TYPE=Release > "$WORK/configure.log" || { cat "$WORK/configure.log"; exit 1; }
cmake --build "$WORK" -j"$(sysctl -n hw.ncpu)" > "$WORK/build.log" 2>&1 || { cat "$WORK/build.log"; exit 1; }

# Both run whatever the first one says; either failing fails the script.
status=0
QT_QPA_PLATFORM=offscreen "$WORK/tst_library" "$@" || status=1
createdb "$BOOKWORM_DB_NAME"
QT_QPA_PLATFORM=offscreen "$WORK/tst_bookcontroller" "$@" || status=1
exit $status
