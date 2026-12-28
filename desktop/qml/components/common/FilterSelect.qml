import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BookWorm

// A drop-down over [{ value, label }] above a list. It shows `value`, which
// belongs to somebody else, and asks for another with chosen():
//
//     FilterSelect { options: […]; value: x.filter; onChosen: v => x.filter = v }
//
// Labels are for reading only. A ComboBox goes back to its first entry whenever
// its model changes, as it does with the language, so the entry is looked up by
// value again. A value that is no longer offered stays in the list.
ComboBox {
    id: root

    property var options: []
    property var value

    signal chosen(var value)

    readonly property var choices: options.some(o => o.value === value)
        ? options : options.concat([{ value: value, label: String(value) }])
    readonly property int place: choices.findIndex(o => o.value === value)

    function _show() { currentIndex = place; }

    Layout.preferredHeight: Theme.controlHeight
    font.pixelSize: Theme.fontSizeSmall
    Material.accent: Theme.primary
    model: choices
    textRole: "label"
    displayText: place >= 0 ? choices[place].label : ""

    onActivated: index => chosen(choices[index].value)
    onModelChanged: _show()
    onPlaceChanged: _show()
    Component.onCompleted: _show()
}
