import QtQuick
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form

// One achievement: earned with its date, or locked with how far along it is.
Panel {
    id: root

    property var entry: ({})

    objectName: "achievement-" + entry.key
    implicitHeight: 104
    interactive: true
    // Overriding border.color drops Panel's own hover colour, hence the term.
    border.color: entry.unlocked || hovered ? Theme.primary : Theme.outline

    RowLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: 12

        Rectangle {
            Layout.preferredWidth: 72
            Layout.preferredHeight: 72
            radius: Theme.radiusControl
            color: Theme.background
            clip: true

            Image {
                anchors.fill: parent
                source: root.entry.icon
                sourceSize.width: 144
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                visible: status === Image.Ready
                // The same picture, faded, so earning it changes what is there.
                opacity: root.entry.unlocked ? 1 : 0.3
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXS

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                Text {
                    Layout.fillWidth: true
                    text: Theme.tr(root.entry.title)
                    color: root.entry.unlocked ? Theme.textOnSurface : Theme.textSecondary
                    font.pixelSize: Theme.fontSizeMedium
                    font.bold: true
                    elide: Text.ElideRight
                }
                // Earned, but its notification has not been shown yet.
                Rectangle {
                    visible: root.entry.pending
                    implicitWidth: badge.implicitWidth + 10
                    implicitHeight: 16
                    radius: Theme.radiusPill
                    color: Theme.primary

                    Text {
                        id: badge
                        anchors.centerIn: parent
                        text: Theme.tr("NEW")
                        color: Theme.textOnPrimary
                        font.pixelSize: 9
                        font.bold: true
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                text: Theme.tr(root.entry.description)
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Text {
                visible: root.entry.unlocked
                text: Theme.tr("Unlocked") + " " + Form.toDisplay((root.entry.unlockedAt || "").substring(0, 10))
                color: Theme.primary
                font.pixelSize: Theme.fontSizeSmall
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !root.entry.unlocked
                spacing: Theme.spacingMedium

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 6
                    radius: 3
                    color: Theme.pressed

                    Rectangle {
                        width: parent.width * (root.entry.progress || 0)
                        height: parent.height
                        radius: 3
                        color: Theme.primary
                    }
                }
                Text {
                    text: root.entry.current + " / " + root.entry.target
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeSmall
                }
            }
        }
    }
}
