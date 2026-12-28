import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import BookWorm
import "../../logic/bookform.js" as Form

// One-line text field. Built on the Basic style because Material floats the
// placeholder into the outline, where it reads as a second label.
Basic.TextField {
    id: root

    property bool valid: true
    // The most characters its column holds; 0 when there is no limit. Longer text stays
    // in the field, marked: cutting it off would lose the end of what was pasted.
    property int limit: 0
    readonly property bool tooLong: limit > 0 && Form.isLonger(text.trim(), limit)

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
        border.color: !root.valid || root.tooLong ? Theme.error
                                  : (root.activeFocus || root.hovered ? Theme.primary : Theme.divider)
    }
}
