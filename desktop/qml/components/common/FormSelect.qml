import QtQuick
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import BookWorm

// A drop-down over [{ value, label }], matching FormInput. A `value` that is not
// among the options is offered as it is, so opening a form cannot change it.
Basic.ComboBox {
    id: root

    property var options: []
    property string value

    readonly property var choices: options.some(o => o.value === value) || value === ""
        ? options : options.concat([{ value: value, label: value }])
    readonly property int chosen: choices.findIndex(o => o.value === value)

    Layout.fillWidth: true
    implicitHeight: Theme.controlHeight
    leftPadding: 10
    // Not the surrounding control's font, which Material makes bold in a dialog.
    font.family: Qt.application.font.family
    font.weight: Font.Normal
    font.pixelSize: Theme.fontSizeMedium
    model: choices
    textRole: "label"
    displayText: chosen >= 0 ? choices[chosen].label : ""

    onActivated: index => value = choices[index].value
    // The list opens on the current choice.
    onPressedChanged: if (pressed) currentIndex = chosen

    contentItem: Text {
        text: root.displayText
        color: Theme.textOnSurface
        font: root.font
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }

    indicator: Text {
        x: root.width - width - 10
        anchors.verticalCenter: parent.verticalCenter
        text: "\u25BE"
        color: Theme.textSecondary
        font.pixelSize: Theme.fontSizeMedium
    }

    background: Rectangle {
        radius: Theme.radiusControl
        color: Theme.hover
        border.width: 1
        border.color: root.activeFocus || root.hovered ? Theme.primary : Theme.divider
    }

    delegate: Basic.ItemDelegate {
        id: row
        required property var modelData
        required property int index

        width: ListView.view.width
        height: 30
        highlighted: root.highlightedIndex === index

        contentItem: Text {
            text: row.modelData.label
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeMedium
            font.bold: row.modelData.value === root.value
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: Theme.radiusSmall
            color: row.highlighted ? Theme.surfaceVariant : "transparent"
        }
    }

    popup: Basic.Popup {
        y: root.height + 2
        width: root.width
        height: Math.min(contentItem.implicitHeight + 12, 260)
        // Moves up instead of running past the edge of the window.
        margins: 8
        padding: 6

        background: Panel { radius: Theme.radiusControl }

        contentItem: ListView {
            implicitHeight: contentHeight
            clip: true
            model: root.popup.visible ? root.delegateModel : null
            currentIndex: root.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
        }
    }
}
