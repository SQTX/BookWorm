import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import BookWorm

Rectangle {
    id: card

    required property int bookId
    required property string title
    required property string author
    required property int rating
    required property string status
    required property string coverImagePath
    required property string genre
    required property int pageCount
    required property int currentPage
    required property bool isNonFiction
    required property bool isPriority
    required property string audioMode
    required property string tags
    required property int readCount

    /**
     * Who has this copy, or an empty string.
     *
     * Held rather than bound: holderOf() is an invokable, not a property, so a
     * binding on it would never re-evaluate. Refreshed when a loan changes,
     * which is the only thing that can alter the answer.
     */
    property string holder: ""
    property bool lentOut: false

    function refreshHolder() {
        card.holder = loans.holderOf(card.bookId);
        card.lentOut = loans.isLentOut(card.bookId);
    }
    Component.onCompleted: card.refreshHolder()

    Connections {
        target: loans
        function onChanged() { card.refreshHolder(); }
    }

    signal clicked()
    signal rightClicked(real mouseX, real mouseY)

    width: 180
    height: 300
    radius: Theme.radiusMedium
    color: Theme.surface
    clip: true

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (mouse) => {
            if (mouse.button === Qt.RightButton)
                card.rightClicked(mouse.x, mouse.y)
            else
                card.clicked()
        }
    }

    Column {
        anchors.fill: parent
        spacing: 0

        // ── Status bar (full width) ──
        Rectangle {
            width: parent.width
            height: 22
            color: Theme.statusColor(card.status)
            radius: Theme.radiusMedium

            // Square off bottom corners
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: Theme.radiusMedium
                color: parent.color
            }

            Row {
                id: statusRow
                objectName: "statusRow"
                // Centred, until a name on the right needs the room.
                x: card.holder === "" ? (parent.width - width) / 2 : 6
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3

                ToolButton {
                    width: 16; height: 16
                    anchors.verticalCenter: parent.verticalCenter
                    focusPolicy: Qt.NoFocus
                    icon.source: {
                        switch (card.status) {
                            case "reading":   return "qrc:/qt/qml/BookWorm/src/img/icons/status-reading.svg";
                            case "read":      return "qrc:/qt/qml/BookWorm/src/img/icons/status-read.svg";
                            case "abandoned": return "qrc:/qt/qml/BookWorm/src/img/icons/status-abondoned.svg";
                            default:          return "qrc:/qt/qml/BookWorm/src/img/icons/status-planed.svg";
                        }
                    }
                    icon.width: 12; icon.height: 12
                    icon.color: "#000000"
                    padding: 0
                    background: Item {}
                    onClicked: card.clicked()
                }

                Text {
                    text: Theme.statusLabel(card.status)
                    color: "#000000"
                    font.pixelSize: 11
                    font.bold: true
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            // ── Feature icons (right side) ──
            Row {
                objectName: "marksRow"
                anchors.right: parent.right
                anchors.rightMargin: 2
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                layoutDirection: Qt.RightToLeft

                // On loan. Deliberately the loudest thing on the status bar
                // after the status itself — a book you cannot find is the
                // problem this whole feature exists to prevent.
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: card.holder !== ""
                    width: holderLabel.width + 10
                    height: 15
                    radius: Theme.radiusPill
                    color: "#000000"
                    opacity: 0.72

                    Text {
                        id: holderLabel
                        anchors.centerIn: parent
                        // What the status and the icons leave, and the name gives way.
                        readonly property real room: card.width - statusRow.width - 24
                            - (readTally.visible ? readTally.width + 2 : 0)
                            - (card.isNonFiction ? 20 : 0)
                            - (audioMark.visible ? 20 : 0)
                        width: Math.max(12, Math.min(implicitWidth, room, 60))
                        elide: Text.ElideRight
                        text: card.holder
                        color: "#FFFFFF"
                        font.pixelSize: 9
                        font.bold: true
                    }
                }

                // Reread tally — shown only when finished more than once.
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    id: readTally
                    visible: card.readCount > 1
                    text: "↻" + card.readCount
                    color: "#000000"
                    font.pixelSize: 11
                    font.bold: true
                }

                ToolButton {
                    width: 18; height: 18
                    visible: card.isNonFiction
                    focusPolicy: Qt.NoFocus
                    icon.source: "qrc:/qt/qml/BookWorm/src/img/icons/techbook.svg"
                    icon.width: 14; icon.height: 14
                    icon.color: "#000000"
                    padding: 0
                    background: Item {}
                    onClicked: card.clicked()
                }

                ToolButton {
                    width: 18; height: 18
                    id: audioMark
                    visible: card.audioMode === "audiobook" || card.audioMode === "audiobook_support"
                    focusPolicy: Qt.NoFocus
                    icon.source: card.audioMode === "audiobook"
                        ? "qrc:/qt/qml/BookWorm/src/img/icons/audiobook.svg"
                        : "qrc:/qt/qml/BookWorm/src/img/icons/audobook-support.svg"
                    icon.width: 14; icon.height: 14
                    icon.color: "#000000"
                    padding: 0
                    background: Item {}
                    onClicked: card.clicked()
                }
            }
        }

        // ── Separator line between status bar and cover ──
        Rectangle {
            width: parent.width
            height: 1
            color: Theme.divider
        }

        // ── Cover image ──
        // 6:9 book format → height = width * (9/6) = width * 1.5
        // Available for cover: card.height - statusBar(22) - infoArea(~100) ≈ 178
        // width * 1.5 = 180 * 1.5 = 270, but we cap at available space
        Rectangle {
            width: parent.width
            height: Math.min(parent.width * 1.4, card.height - 23 - infoCol.implicitHeight)
            color: Theme.surfaceVariant
            clip: true

            Image {
                objectName: "cover"
                anchors.fill: parent
                opacity: card.lentOut ? 0.45 : 1
                // A layer per card is not free, so only the few that are out get one.
                layer.enabled: card.lentOut
                layer.effect: MultiEffect { saturation: -1 }
                source: card.coverImagePath ? "file://" + card.coverImagePath : ""
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                visible: status === Image.Ready
            }

            Text {
                anchors.centerIn: parent
                text: "\u{1F4D6}"
                font.pixelSize: 40
                visible: !card.coverImagePath || card.coverImagePath === ""
                opacity: 0.3
            }

            // Not on the shelf. A borrowed book gets no ribbon: it is here.
            Rectangle {
                objectName: "loanRibbon"
                visible: card.lentOut
                anchors.centerIn: parent
                width: parent.width + parent.height
                height: 26
                rotation: -30
                color: Theme.primary

                Text {
                    objectName: "ribbonLabel"
                    anchors.centerIn: parent
                    text: Theme.tr("On loan")
                    color: Theme.textOnPrimary
                    font.pixelSize: 13
                    font.bold: true
                }
            }
        }

        // ── Info area ──
        Column {
            id: infoCol
            width: parent.width
            padding: Theme.spacingMedium
            topPadding: 6
            bottomPadding: 6
            spacing: 3
            opacity: card.lentOut ? 0.6 : 1

            // Title
            Text {
                width: parent.width - parent.padding * 2
                text: card.title
                color: Theme.textOnSurface
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideRight
                maximumLineCount: 2
                wrapMode: Text.Wrap
                lineHeight: 1.1
            }

            // Author
            Text {
                width: parent.width - parent.padding * 2
                text: card.author
                color: Theme.textSecondary
                font.pixelSize: 11
                elide: Text.ElideRight
                maximumLineCount: 1
            }

            // ── Stars — only when read and has rating ──
            Row {
                spacing: 1
                visible: card.status === "read" && card.rating > 0

                Repeater {
                    model: 6
                    Text {
                        required property int index
                        text: index < card.rating ? "\u2605" : "\u2606"
                        color: index < card.rating ? Theme.primary : Theme.textSecondary
                        font.pixelSize: 14
                    }
                }
            }

            // ── Reading progress — only when reading ──
            Column {
                width: parent.width - parent.padding * 2
                visible: card.status === "reading" && card.pageCount > 0
                spacing: 2

                Rectangle {
                    width: parent.width
                    height: 4
                    radius: 2
                    color: Theme.surfaceVariant

                    Rectangle {
                        width: card.pageCount > 0
                            ? parent.width * Math.min(card.currentPage / card.pageCount, 1.0)
                            : 0
                        height: parent.height
                        radius: 2
                        color: Theme.statusReading
                    }
                }

                Text {
                    text: {
                        var pct = card.pageCount > 0
                            ? Math.round((card.currentPage / card.pageCount) * 100) : 0;
                        return card.currentPage + "/" + card.pageCount + "  (" + pct + "%)";
                    }
                    color: Theme.statusReading
                    font.pixelSize: 10
                    font.bold: true
                }
            }

            // ── Genre tags ──
            Flow {
                width: parent.width - parent.padding * 2
                spacing: 4
                visible: card.genre !== "" || card.tags !== ""

                Repeater {
                    model: {
                        var items = [];
                        if (card.genre)
                            items.push(card.genre);
                        if (card.tags) {
                            var tagList = card.tags.split(",");
                            for (var i = 0; i < tagList.length && items.length < 3; i++) {
                                var t = tagList[i].trim();
                                if (t && t !== card.genre)
                                    items.push(t);
                            }
                        }
                        return items;
                    }

                    Rectangle {
                        required property string modelData
                        implicitWidth: tagText.implicitWidth + 8
                        implicitHeight: 16
                        radius: 3
                        color: Theme.surfaceVariant

                        Text {
                            id: tagText
                            anchors.centerIn: parent
                            text: modelData
                            color: Theme.textSecondary
                            font.pixelSize: 9
                        }
                    }
                }
            }
        }
    }

    // ── Hover border overlay (on top of all content) ──
    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusMedium
        color: "transparent"
        border.width: 2
        border.color: mouseArea.containsMouse ? Theme.statusColor(card.status)
                    : (card.isPriority ? Theme.priority : "transparent")

        Behavior on border.color { ColorAnimation { duration: 150 } }
    }
}
