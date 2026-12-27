import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import BookWorm

// One-line text field. Built on the Basic style because Material floats the
// placeholder into the outline, where it reads as a second label.
Basic.TextField {
    id: root

    property bool valid: true

    Layout.fillWidth: true
    implicitHeight: Theme.controlHeight
    leftPadding: 10
    rightPadding: 10
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    // Not the surrounding control's font, which Material makes bold in a dialog.
    font.family: Qt.application.font.family
    font.weight: Font.Normal
    font.pixelSize: Theme.fontSizeMedium
    color: Theme.textOnSurface
    placeholderTextColor: Theme.textSecondary
    selectionColor: Theme.primary
    selectedTextColor: Theme.textOnPrimary

    background: Rectangle {
        radius: Theme.radiusControl
        color: Theme.hover
        border.width: 1
        border.color: !root.valid ? Theme.error
                                  : (root.activeFocus || root.hovered ? Theme.primary : Theme.divider)
    }
}
