import QtQuick
import QtQuick.Controls
import BookWorm

// A text field that offers matching names while it is being typed in.
FormInput {
    id: root

    // Returns every name worth offering; asked again on each change.
    property var source: () => []
    property var matches: []

    onTextEdited: {
        var query = text.trim().toLowerCase();
        matches = query.length < 2 ? []
            : source().filter(name => name.toLowerCase().indexOf(query) >= 0);
        if (matches.length > 0)
            popup.open();
        else
            popup.close();
    }
    onActiveFocusChanged: if (!activeFocus) closeSoon.start()

    // Losing focus to a click on a suggestion must not close it before the click.
    Timer {
        id: closeSoon
        interval: 150
        onTriggered: popup.close()
    }

    Popup {
        id: popup
        y: root.height + 2
        width: root.width
        height: Math.min(list.contentHeight + 12, 160)
        // Moves up instead of running past the edge of the window.
        margins: 8
        padding: 6
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Panel { radius: Theme.radiusControl }

        ListView {
            id: list
            anchors.fill: parent
            model: root.matches
            clip: true

            delegate: Rectangle {
                required property string modelData

                width: list.width
                height: Theme.chipHeight
                radius: Theme.radiusSmall
                color: mouse.containsMouse ? Theme.surfaceVariant : "transparent"

                Text {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    verticalAlignment: Text.AlignVCenter
                    text: parent.modelData
                    color: Theme.textOnSurface
                    font.pixelSize: Theme.fontSizeSmall
                    elide: Text.ElideRight
                }
                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.text = parent.modelData;
                        popup.close();
                    }
                }
            }
        }
    }
}
