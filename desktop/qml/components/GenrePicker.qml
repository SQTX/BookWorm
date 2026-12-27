import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form

// The genres of a book as removable tags, and a list to add more from.
Flow {
    id: root

    property var selected: []
    property var suggestions: []

    spacing: 6

    function add(name) {
        // "Horror, Crime" typed at once is two genres.
        var next = selected.slice();
        Form.split(name).forEach(part => {
            var known = Form.indexOf(suggestions, part);
            if (Form.indexOf(next, part) < 0)
                next.push(known >= 0 ? suggestions[known] : part);
        });
        selected = next;
    }

    function remove(name) {
        selected = selected.filter(other => other !== name);
    }

    Repeater {
        model: root.selected

        Chip {
            required property string modelData
            height: 28
            text: modelData + "  \u2715"
            selected: true
            onClicked: root.remove(modelData)
        }
    }

    Chip {
        id: addChip
        objectName: "addGenre"
        height: 28
        text: "+ " + Theme.tr("Add")
        onClicked: popup.open()

        Popup {
            id: popup
            y: parent.height + 4
            width: 320
            height: Math.min(column.implicitHeight + 16, 260)
            // Moves up instead of running past the edge of the window.
            margins: 8
            padding: 8
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            onOpened: filter.forceActiveFocus()
            onClosed: filter.text = ""

            background: Panel { radius: Theme.radiusControl }

            Flickable {
                anchors.fill: parent
                contentHeight: column.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ColumnLayout {
                    id: column
                    width: parent.width
                    spacing: Theme.spacingMedium

                    FormInput {
                        id: filter
                        placeholderText: Theme.tr("Search or add genre...")
                        onAccepted: {
                            root.add(text);
                            text = "";
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 4

                        Repeater {
                            model: {
                                var query = filter.text.trim().toLowerCase();
                                return root.suggestions.filter(name =>
                                    Form.indexOf(root.selected, name) < 0
                                    && name.toLowerCase().indexOf(query) >= 0);
                            }

                            Chip {
                                required property string modelData
                                text: modelData
                                onClicked: {
                                    root.add(modelData);
                                    filter.text = "";
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
