import QtQuick
import QtQuick.Layouts
import BookWorm

// A titled list of horizontal bars, each as long as its share of the largest.
// `rows` is [{ label, count, note }]; `note` is optional text after the count.
Panel {
    id: root

    property string title
    property string emptyText
    property var rows: []
    property color accent: Theme.primary
    property int labelWidth: 150
    // Shown between the title and the bars.
    default property alias summary: summaryColumn.data

    readonly property int most: {
        var top = 1;
        for (var i = 0; i < rows.length; i++)
            top = Math.max(top, rows[i].count);
        return top;
    }
    readonly property bool hasNotes: rows.some(function (r) { return !!r.note; })

    implicitHeight: column.implicitHeight + Theme.spacingLarge * 2

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spacingLarge
        spacing: Theme.spacingMedium

        Text {
            text: root.title
            color: Theme.textSecondary
            font.pixelSize: Theme.fontSizeMedium
            font.bold: true
        }

        ColumnLayout {
            id: summaryColumn
            Layout.fillWidth: true
            visible: children.length > 0 && root.rows.length > 0
        }

        Repeater {
            model: root.rows

            RowLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: Theme.spacingMedium

                Text {
                    Layout.preferredWidth: root.labelWidth
                    text: modelData.label
                    color: Theme.textOnSurface
                    font.pixelSize: Theme.fontSizeMedium
                    elide: Text.ElideRight
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 16
                    radius: 4
                    color: Theme.surfaceVariant

                    Rectangle {
                        objectName: "fill" + index
                        width: parent.width * modelData.count / root.most
                        height: parent.height
                        radius: 4
                        color: root.accent
                    }
                }

                Text {
                    Layout.preferredWidth: 24
                    text: modelData.count
                    color: Theme.textOnSurface
                    font.pixelSize: Theme.fontSizeMedium
                    font.bold: true
                    horizontalAlignment: Text.AlignRight
                }

                Text {
                    visible: root.hasNotes
                    Layout.preferredWidth: 40
                    text: modelData.note || ""
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeSmall
                    horizontalAlignment: Text.AlignRight
                }
            }
        }

        Text {
            objectName: "empty"
            visible: root.rows.length === 0
            text: root.emptyText
            color: Theme.textSecondary
            font.italic: true
        }
    }
}
