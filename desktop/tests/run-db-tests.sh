#!/usr/bin/env bash
# Run the C++ tests that need PostgreSQL. They get a database of their own, made
# here and dropped at the end, and keep their settings in a temporary directory.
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

createdb "$BOOKWORM_DB_NAME"
QT_QPA_PLATFORM=offscreen "$WORK/tst_bookcontroller" "$@"
