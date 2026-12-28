# Which Qt the tests use. Sourced by the run-*-tests.sh scripts.
#
#   BOOKWORM_QT=~/Qt/6.12.1/macos   an official Qt, the one public packages carry;
#                                   without it, Homebrew's
#   BOOKWORM_ARCH=x86_64            as on an Intel Mac (needs BOOKWORM_QT and Rosetta)
if [ -n "${BOOKWORM_QT:-}" ]; then
    QT_CMAKE=(-DCMAKE_PREFIX_PATH="$BOOKWORM_QT")
    QT_BIN="$BOOKWORM_QT/bin"
else
    QT_CMAKE=(-DCMAKE_PREFIX_PATH="/opt/homebrew/opt/qtbase;/opt/homebrew/opt/qtdeclarative"
              -DQt6Qml_DIR="/opt/homebrew/opt/qtdeclarative/lib/cmake/Qt6Qml")
    QT_BIN=/opt/homebrew/opt/qtdeclarative/bin
fi
QT_RUN=()
if [ -n "${BOOKWORM_ARCH:-}" ]; then
    QT_CMAKE+=(-DCMAKE_OSX_ARCHITECTURES="$BOOKWORM_ARCH")
    QT_RUN=(arch "-$BOOKWORM_ARCH")
fi
