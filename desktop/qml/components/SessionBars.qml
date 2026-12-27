import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form

// Pages read on each of the last reading days: [{ date, pages }].
ColumnLayout {
    id: root

    property var days: []
    readonly property int most: days.reduce((max, day) => Math.max(max, day.pages), 1)

    spacing: 6

    Row {
        id: bars
        Layout.fillWidth: true
        Layout.preferredHeight: 72
        spacing: 4

        Repeater {
            model: root.days

            Item {
                id: bar
                required property var modelData
                // A book read on two days should not get two huge slabs.
                width: Math.min(36, (bars.width - 13 * bars.spacing) / 14)
                height: bars.height

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: Math.max(3, parent.height * bar.modelData.pages / root.most)
                    radius: 3
                    color: Theme.statusReading
                    opacity: hover.hovered ? 1 : 0.75
                }
                HoverHandler { id: hover }
                ToolTip.visible: hover.hovered
                ToolTip.text: Form.toDisplay(bar.modelData.date) + "  \u00B7  " + Theme.pages(bar.modelData.pages)
            }
        }
    }
    Text {
        text: Theme.tr("Pages on the last reading days")
        color: Theme.textSecondary
        font.pixelSize: Theme.fontSizeSmall
    }
}
