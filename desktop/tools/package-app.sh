#!/usr/bin/env bash
# Build a BookWorm.app that carries its own Qt, and a DMG to install it from.
#
#   desktop/tools/package-app.sh             for this Mac
#   desktop/tools/package-app.sh --public    to hand to others
#
# Writes desktop/dist/BookWorm.app and desktop/dist/BookWorm-<version>.dmg, and
# only once check-bundle.sh has passed: a failed run leaves the previous pair in
# place. Installs nothing.
#
# --public writes to desktop/dist/public instead. It signs ad-hoc, because a
# development certificate carries its owner's e-mail address and is not accepted on
# another Mac anyway; adds the licences and a page of instructions; states the macOS
# it needs; and leaves out the achievement sound, whose origin is not known.
#
# It is built with an official Qt, for Apple silicon and Intel: Homebrew's libraries
# are made for one processor and for the macOS of the Mac they are installed on.
# docs/INSTALL-DESKTOP.md says what to download.
#
# BOOKWORM_QT=path           that Qt, if not ~/Qt/6.12.1/macos
# BOOKWORM_SIGN_IDENTITY=-   sign ad-hoc even if a certificate is available
set -euo pipefail

TOOLS="$(cd "$(dirname "$0")" && pwd -P)"
DESKTOP="$(dirname "$TOOLS")"
BUILD="$DESKTOP/build/package"
DIST="$DESKTOP/dist"
OPT=/opt/homebrew/opt
OLDEST_MACOS=14.4   # What Qt 6.12 supports; for --public.

step() { echo "==> $1"; }
die()  { echo "error: $1" >&2; exit 1; }

PUBLIC=""
case "${1:-}" in
    "") ;;
    --public)
        PUBLIC=1
        BUILD="$DESKTOP/build/public"
        DIST="$DESKTOP/dist/public"
        BOOKWORM_SIGN_IDENTITY=-
        QT="${BOOKWORM_QT:-$HOME/Qt/6.12.1/macos}"
        [[ -x "$QT/bin/macdeployqt" ]] || die "no official Qt in $QT; see docs/INSTALL-DESKTOP.md"
        ;;
    *) die "usage: $0 [--public]" ;;
esac

# ── Who signs ──
#
# A certificate gives the application the same identity after every build, which
# is what lets macOS remember its Keychain permission. Chosen by hash, and never
# printed: this output ends up in logs.
IDENTITY="${BOOKWORM_SIGN_IDENTITY:-}"
if [[ -z "$IDENTITY" ]]; then
    IDENTITY="$(security find-identity -v -p codesigning | awk '/"Apple Development/ {print $2; exit}')"
    if [[ -z "$IDENTITY" ]]; then
        if security find-identity -p codesigning | grep -q '"Apple Development.*EXPIRED'; then
            echo "warning: the Apple Development certificate expired; signing ad-hoc. Renew it in Xcode > Settings > Accounts." >&2
        else
            echo "warning: no Apple Development certificate; signing ad-hoc." >&2
        fi
        IDENTITY=-
    fi
elif [[ "$IDENTITY" == "-" ]]; then
    echo "warning: signing ad-hoc, as requested." >&2
fi
[[ "$IDENTITY" != "-" ]] || echo "warning: macOS may ask for Keychain access again after each new build." >&2

mkdir -p "$DIST"
WORK="$(mktemp -d "$DIST/.work.XXXXXX")"
PREVIOUS="$DIST/.previous.$$.app"   # Not in WORK, which is deleted whatever happens.
SWAPPING=""
finish() {
    if [[ "$SWAPPING" == replacing && -e "$PREVIOUS" ]]; then
        rm -rf "$DIST/BookWorm.app"
        mv "$PREVIOUS" "$DIST/BookWorm.app" || echo "error: the previous application is in $PREVIOUS" >&2
    elif [[ "$SWAPPING" == first ]]; then
        rm -rf "$DIST/BookWorm.app"
    fi
    rm -rf "$WORK"
}
trap finish EXIT
APP="$WORK/BookWorm.app"

# codesign names the certificate when something is wrong with it
hide_identity() {
    local hash='s/^//'
    [[ "$IDENTITY" == "-" ]] || hash="s/$IDENTITY/<certificate>/g"
    sed -E -e "$hash" -e 's/Apple Development: [^"]*/<certificate>/g'
}

# Each step in a function given to run ends in "|| return 1" or "|| exit 1": bash
# ignores set -e there, and would report only how the last step went.
#
# run <what> <command…>: quiet unless it fails
run() {
    local what="$1"; shift
    step "$what"
    "$@" > "$WORK/log" 2>&1 || { tail -40 "$WORK/log" | hide_identity >&2; die "$what failed"; }
}

if [[ -n "$PUBLIC" ]]; then
    MACDEPLOYQT="$QT/bin/macdeployqt"
    QT_CMAKE=(-DCMAKE_PREFIX_PATH="$QT" -DBOOKWORM_PUBLIC=ON
              -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET="$OLDEST_MACOS")
else
    MACDEPLOYQT="$OPT/qtbase/bin/macdeployqt"
    QT_CMAKE=(-DCMAKE_PREFIX_PATH="$OPT/qtbase;$OPT/qtdeclarative;$OPT/qtcharts;$OPT/qtshadertools;$OPT/qtmultimedia"
              -DQt6Qml_DIR="$OPT/qtdeclarative/lib/cmake/Qt6Qml"
              -DQt6Quick_DIR="$OPT/qtdeclarative/lib/cmake/Qt6Quick"
              -DQt6QuickControls2_DIR="$OPT/qtdeclarative/lib/cmake/Qt6QuickControls2"
              -DQt6Charts_DIR="$OPT/qtcharts/lib/cmake/Qt6Charts"
              -DQt6ChartsQml_DIR="$OPT/qtcharts/lib/cmake/Qt6ChartsQml"
              -DQt6Multimedia_DIR="$OPT/qtmultimedia/lib/cmake/Qt6Multimedia")
fi
run "Configuring" cmake -S "$DESKTOP" -B "$BUILD" "${QT_CMAKE[@]}" \
    -DBOOKWORM_PACKAGED=ON -DCMAKE_BUILD_TYPE=Release -Wno-dev
run "Building" cmake --build "$BUILD" -j"$(sysctl -n hw.ncpu)"

# ── Bring Qt inside ──

cp -R "$BUILD/BookWorm.app" "$APP"
PLUGINS="$APP/Contents/PlugIns"
QML="$APP/Contents/Resources/qml"
run "Copying Qt" "$MACDEPLOYQT" "$APP" -qmldir="$DESKTOP/qml" -verbose=1

# macdeployqt also copies plugins for Qt modules this application does not use,
# without the frameworks they need. Named one by one: anything else unresolved is
# news, and check-bundle.sh should stop on it.
step "Removing unused plugins"
rm -f "$PLUGINS"/platforminputcontexts/libqtvirtualkeyboardplugin.dylib \
      "$PLUGINS"/imageformats/libqpdf.dylib \
      "$PLUGINS"/quick/libpdfquickplugin.dylib \
      "$PLUGINS"/quick/libqtqmlstatemachineplugin.dylib \
      "$PLUGINS"/quick/libqtquickscene[23]dplugin.dylib \
      "$PLUGINS"/quick/libqtquicktimeline*.dylib \
      "$PLUGINS"/quick/libqtvkb*.dylib \
      "$PLUGINS"/quick/libvirtualkeyboardplugin.dylib
rm -rf "$QML"/QtQuick/{VirtualKeyboard,Pdf,Scene2D,Scene3D,Timeline} "$QML"/QtQml/StateMachine

# It takes every database driver there is in Homebrew's Qt, and what they need. The
# library is a SQLite file, and its driver uses the SQLite of macOS.
drop_other_drivers() {
    find "$PLUGINS/sqldrivers" -type f ! -name libqsqlite.dylib -print -delete || return 1
    local used unused lib
    while :; do
        # A library names itself too, so only the names others use for it count.
        used="$(find "$APP/Contents" -type f \( -name '*.dylib' -o -path '*.framework/Versions/A/Qt*' \
                    -o -path '*/Contents/MacOS/*' \) | while read -r f; do
                    otool -L "$f" 2>/dev/null | sed 1d | awk '{print $1}' | sed 's|.*/||' \
                        | grep -vxF "$(basename "$f")"
                done | sort -u)"
        unused=""
        for lib in "$APP/Contents/Frameworks"/*.dylib; do
            [[ -e "$lib" ]] || continue   # An official Qt leaves none at all.
            grep -qxF "$(basename "$lib")" <<< "$used" || { unused=1; echo "$lib"; rm "$lib" || return 1; }
        done
        [[ -n "$unused" ]] || return 0
    done
}
if [[ -n "$PUBLIC" ]]; then
    # The first would load whatever OpenSSL the Mac has, Homebrew's included, and
    # macOS has its own. FFmpeg is for formats this application does not play.
    rm -f "$PLUGINS"/tls/libqopensslbackend.dylib "$PLUGINS"/multimedia/libffmpegmediaplugin.dylib
fi
run "Removing other database drivers" drop_other_drivers

# What still names Homebrew after that: search paths from how Homebrew built the
# libraries, and the name some frameworks give themselves. Neither is followed when
# the application starts, but a clean bundle is one that can be checked strictly.
clean_names() {
    # Matched by place, not by permission: framework binaries are not executable.
    find "$APP/Contents" -type f \( -name '*.dylib' -o -path '*.framework/Versions/A/Qt*' \
        -o -path '*/Contents/MacOS/*' \) | while read -r f; do
        local args=() path id
        while read -r path; do
            args+=(-delete_rpath "$path")
        done < <(otool -l "$f" 2>/dev/null | awk '/cmd LC_RPATH/ {r=1} r && /^ *path / {print $2; r=0}' \
                     | grep -E '^(/opt/homebrew|/usr/local)' | sort -u)
        id="$(otool -D "$f" 2>/dev/null | sed -n 2p)"
        case "$id" in
            /opt/homebrew/*|/usr/local/*) args+=(-id "@rpath/${f#"$APP/Contents/Frameworks/"}") ;;
        esac
        [[ ${#args[@]} -eq 0 ]] || install_name_tool "${args[@]}" "$f" || exit 1
    done
}
run "Removing leftover Homebrew names" clean_names

# The generated file sends Qt to the build directory for QML.
printf '[Paths]\nPlugins = PlugIns\nQmlImports = Resources/qml\n' > "$APP/Contents/Resources/qt.conf"

# ── What others need to know ──

# The newest macOS that anything inside asks for. Without it, an older one starts the
# application and stops it with a message about a library.
needed_macos() {
    find "$APP/Contents" -type f \( -name '*.dylib' -o -path '*.framework/Versions/A/Qt*' \
        -o -path '*/Contents/MacOS/*' \) -exec otool -l {} + \
        | awk '$1 == "minos" {print $2}' | sort -V | tail -1
}
if [[ -n "$PUBLIC" ]]; then
    MACOS="$(needed_macos)"
    [[ "$MACOS" == "$OLDEST_MACOS" ]] || die "something in the bundle needs macOS ${MACOS:-?}, not $OLDEST_MACOS"
    chmod u+w "$APP/Contents/Info.plist"   # CMake writes it read-only.
    plutil -replace LSMinimumSystemVersion -string "$MACOS" "$APP/Contents/Info.plist"
    run "Collecting licences" "$TOOLS/collect-licenses.py" "$QT" "$APP" "$APP/Contents/Resources/licenses"
fi

# ── Sign, inside out ──

sign() { codesign --force --timestamp=none --sign "$IDENTITY" "$@"; }
sign_all() {
    find "$APP/Contents" -type f -name '*.dylib' -print0 \
        | xargs -0 -n 20 codesign --force --timestamp=none --sign "$IDENTITY" || return 1
    find "$APP/Contents/Frameworks" -name '*.framework' -maxdepth 1 -print0 \
        | xargs -0 -n 20 codesign --force --timestamp=none --sign "$IDENTITY" || return 1
    sign --identifier com.sqtx.bookworm "$APP"
}
run "Signing" sign_all

step "Checking"
"$TOOLS/check-bundle.sh" ${PUBLIC:+--public} "$APP" || die "the bundle did not pass; $DIST is unchanged"

# ── Wrap ──

# From the source: the bundle's own version has no room for "-beta".
VERSION="$(sed -nE 's/.*APP_VERSION = "([^"]+)".*/\1/p' "$DESKTOP/src/constants.h")"
[[ -n "$VERSION" ]] || die "no version in constants.h"
DMG="BookWorm-$VERSION.dmg"
mkdir "$WORK/image"
cp -R "$APP" "$WORK/image/"
ln -s /Applications "$WORK/image/Applications"
if [[ -n "$PUBLIC" ]]; then
    cp -R "$APP/Contents/Resources/licenses" "$WORK/image/Licences"
    sed -e "s/@VERSION@/$VERSION/g" -e "s/@MACOS@/$MACOS/g" "$TOOLS/dmg-readme.txt" \
        > "$WORK/image/Read me first - Najpierw przeczytaj.txt"
fi
run "Creating $DMG" hdiutil create -volname "BookWorm" -srcfolder "$WORK/image" -format UDZO "$WORK/$DMG"

# When one of these fails, finish() puts the previous application back.
if [[ -e "$DIST/BookWorm.app" ]]; then
    SWAPPING=replacing
    mv "$DIST/BookWorm.app" "$PREVIOUS"
else
    SWAPPING=first
fi
mv "$APP" "$DIST/BookWorm.app"
mv -f "$WORK/$DMG" "$DIST/$DMG"
SWAPPING=""
rm -rf "$PREVIOUS"
step "Done"
echo "    $DIST/BookWorm.app"
echo "    $DIST/$DMG"
