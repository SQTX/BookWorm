import QtQuick
import QtQuick.Controls
import BookWorm

// A small cover that opens its book. Shows the title when there is no picture.
Item {
    id: root

    property var book: ({})
    // Under the title in the tooltip.
    property string hint: ""
    // Drawn as a stripe along the bottom; transparent for none.
    property color stripe: "transparent"
    property bool dimmed: false

    signal clicked()

    Accessible.role: Accessible.Button
    Accessible.name: book.title || ""
    Accessible.onPressAction: clicked()

    objectName: "cover-" + book.id
    implicitWidth: 72
    implicitHeight: 108

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusSmall
        color: Theme.surfaceVariant
        clip: true
        opacity: root.dimmed && !mouse.containsMouse ? 0.45 : 1
        Behavior on opacity { NumberAnimation { duration: Theme.durationFast } }

        Text {
            anchors.fill: parent
            anchors.margins: 6
            visible: !image.visible
            text: root.book.title || ""
            color: Theme.textSecondary
            font.pixelSize: 10
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            elide: Text.ElideRight
        }
        Image {
            id: image
            anchors.fill: parent
            source: root.book.coverImagePath ? "file://" + root.book.coverImagePath : ""
            sourceSize.height: 216
            asynchronous: true
            fillMode: Image.PreserveAspectCrop
            visible: status === Image.Ready
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 4
            color: root.stripe
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusSmall
        color: "transparent"
        border.width: mouse.containsMouse ? 2 : 0
        border.color: Theme.primary
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
    ToolTip.visible: mouse.containsMouse
    ToolTip.delay: 300
    ToolTip.text: (book.title || "") + (hint !== "" ? "\n" + hint : "")
}
