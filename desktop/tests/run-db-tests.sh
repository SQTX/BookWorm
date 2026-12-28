#!/usr/bin/env bash
# Run the C++ database tests. Every program gets a library file and settings of
# its own in a temporary directory; no database server is involved.
#
#   run-db-tests.sh [tst_name] [QtTest arguments]
set -euo pipefail

DESKTOP="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$(mktemp -d -t bookworm-db)"
trap 'rm -rf "$WORK"' EXIT

# The zone expected-1.9.json was recorded in.
export TZ=Europe/Warsaw

programs=(tst_library tst_database tst_bookcontroller tst_backup tst_sync)
case "${1:-}" in
    tst_*) programs=("$1"); shift ;;
esac

cmake -S "$DESKTOP/tests/db" -B "$WORK" \
    -DCMAKE_PREFIX_PATH="/opt/homebrew/opt/qtbase;/opt/homebrew/opt/qtdeclarative" \
    -DQt6Qml_DIR="/opt/homebrew/opt/qtdeclarative/lib/cmake/Qt6Qml" \
    -DCMAKE_BUILD_TYPE=Release > "$WORK/configure.log" || { cat "$WORK/configure.log"; exit 1; }
cmake --build "$WORK" -j"$(sysctl -n hw.ncpu)" > "$WORK/build.log" 2>&1 || { cat "$WORK/build.log"; exit 1; }

# All run whatever the first one says; any failing fails the script.
status=0
for program in "${programs[@]}"; do
    BOOKWORM_DB_FILE="$WORK/$program.sqlite" \
    QT_QPA_PLATFORM=offscreen "$WORK/$program" "$@" || status=1
done
exit $status
