import QtQuick
import QtQuick.Layouts
import BookWorm

// A label above whatever control is put inside.
ColumnLayout {
    property string label

    // Its content must not widen one cell of a row at the cost of the others.
    Layout.fillWidth: true
    Layout.minimumWidth: 0
    Layout.preferredWidth: 1
    spacing: Theme.spacingSmall

    Text {
        Layout.fillWidth: true
        text: parent.label
        elide: Text.ElideRight
        color: Theme.textSecondary
        font.pixelSize: Theme.fontSizeSmall
    }
}
