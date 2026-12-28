import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import BookWorm

// A short message at the bottom of the window that goes away on its own.
//
// A popup, so that it also shows above an open dialog.
Popup {
    id: toast

    property alias text: label.text
    // How far above its usual place, to make room for something below it.
    property real lift: 0

    function show(message, duration) {
        label.text = message;
        hide.interval = duration || 2500;
        hide.restart();
        open();
    }

    x: (parent.width - width) / 2
    y: parent.height - height - 32 - lift
    z: 1000
    leftPadding: 24
    rightPadding: 24
    topPadding: 11
    bottomPadding: 11
    closePolicy: Popup.NoAutoClose

    onClosed: hide.stop()
    Timer { id: hide; onTriggered: toast.close() }

    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationMedium } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 400 } }

    background: Rectangle {
        radius: 20
        color: Theme.surface
        border.width: 1
        border.color: Theme.outline
        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: Theme.shadow
            shadowBlur: 0.6
            shadowVerticalOffset: 4
        }
    }

    contentItem: Text {
        id: label
        color: Theme.textOnSurface
        font.pixelSize: Theme.fontSizeMedium
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
    }
    contentWidth: Math.min(label.implicitWidth, parent.width - 96)
}
