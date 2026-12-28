#!/usr/bin/env bash
# Run the QML tests against the sources, without the application or a database.
#
# The components live in the BookWorm module, which only exists inside the built
# executable. This assembles a throwaway copy of the module from qml/, with icon
# paths pointing at the files on disk, so nothing here can reach the user's
# library, settings or server.
set -euo pipefail

DESKTOP="$(cd "$(dirname "$0")/.." && pwd)"
. "$DESKTOP/tests/qt.sh"
WORK="$(mktemp -d -t bookworm-qml)"
trap 'rm -rf "$WORK"' EXIT

MODULE="$WORK/BookWorm"
mkdir -p "$MODULE"
cp -R "$DESKTOP/qml" "$DESKTOP/src/img" "$MODULE/"
find "$MODULE/qml" -name '*.qml' -exec \
    sed -i '' "s|qrc:/qt/qml/BookWorm/src/img|file://$MODULE/img|g" {} +
# The window may be tried as well, but not with the settings of the user, nor with
# native menus, which need more than the test runner has.
sed -i '' -e 's|^    Settings {$|    QtObject {|' \
    -e "s|^import Qt.labs.platform |import \"file://$DESKTOP/tests/qml/menubar\" |" "$MODULE/qml/Main.qml"
! grep -q 'Settings {$' "$MODULE/qml/Main.qml"

{
    echo "module BookWorm"
    echo "Main 1.0 qml/Main.qml"
    echo "singleton Theme 1.0 qml/theme/Theme.qml"
    cd "$MODULE"
    find qml/components -name '*.qml' | while read -r f; do
        echo "$(basename "$f" .qml) 1.0 $f"
    done
} > "$MODULE/qmldir"

# A zone where it is another day than in UTC, so that a date taken from the wrong
# one shows at any hour.
if [ "$(date -u +%H)" -ge 12 ]; then TZ=Pacific/Kiritimati; else TZ=Etc/GMT+12; fi
export TZ

# The catalogue tests read their recorded replies from disk.
QML_XHR_ALLOW_FILE_READ=1 \
QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" QT_QUICK_CONTROLS_STYLE=Material \
    ${QT_RUN[@]+"${QT_RUN[@]}"} "$QT_BIN/qmltestrunner" \
    -import "$WORK" -input "${1:-$DESKTOP/tests/qml}"
