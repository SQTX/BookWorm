import QtQuick
import QtQuick.Layouts
import BookWorm

// A titled panel of label and value rows: [{ label, value }]. Anything put
// inside follows the rows.
Panel {
    id: root

    property string title
    property var rows: []
    default property alias content: column.data

    Layout.fillWidth: true
    Layout.fillHeight: true
    // Panels sharing a row share its width, whatever they contain.
    Layout.minimumWidth: 0
    Layout.preferredWidth: 1
    implicitHeight: column.implicitHeight + 2 * Theme.spacingLarge

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spacingLarge
        spacing: 0

        SectionLabel {
            Layout.bottomMargin: Theme.spacingMedium
            text: root.title
            accent: Theme.primary
        }

        Repeater {
            model: root.rows

            ColumnLayout {
                id: row
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    visible: row.index > 0
                    color: Theme.outline
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 7
                    Layout.bottomMargin: 7
                    spacing: Theme.spacingLarge

                    Text {
                        Layout.preferredWidth: 140
                        Layout.alignment: Qt.AlignTop
                        text: row.modelData.label
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSizeMedium
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: row.modelData.value
                        color: Theme.textOnSurface
                        font.pixelSize: Theme.fontSizeMedium
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }
}
