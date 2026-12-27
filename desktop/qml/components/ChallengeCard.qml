import QtQuick
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form
import "../logic/challenges.js" as Challenges

// One challenge: how far along, whether that is far enough by now, and the
// books finished on the way.
Panel {
    id: root

    property var challenge: ({})
    property var books: []

    signal editRequested()
    signal deleteRequested()
    signal bookSelected(int bookId)

    readonly property var info: Challenges.info(challenge, Qt.formatDate(new Date(), "yyyy-MM-dd"))
    readonly property bool active: info.state === "active"
    readonly property bool upcoming: info.state === "upcoming"
    readonly property bool countsBooks: challenge.metric === "books"
    readonly property color tone: info.state === "done" ? Theme.statusRead
                                : info.state === "missed" ? Theme.textSecondary : Theme.primary

    function amount(n) {
        return countsBooks ? Theme.books(n) : Theme.pages(n);
    }

    readonly property string pace: {
        if (!active && !upcoming)
            return "\u2014";
        if (countsBooks && info.perDay < 1) {
            var every = Math.floor(1 / info.perDay + 1e-9);
            return Theme.books(1) + " " + (every > 1 ? Theme.tr("every") + " " + Theme.days(every) : Theme.tr("a day"));
        }
        return amount(Math.ceil(info.perDay)) + " " + Theme.tr("a day");
    }

    readonly property var figures: [
        { label: Theme.tr("Still to go"),
          value: info.state === "done" ? Theme.tr("Target reached") : amount(info.left), color: Theme.textOnSurface },
        { label: upcoming ? Theme.tr("Until it starts") : Theme.tr("Time left"),
          value: upcoming ? Theme.days(info.daysToStart)
               : info.daysLeft > 0 ? Theme.days(info.daysLeft)
               : (info.state === "active" ? Theme.tr("Last day") : Theme.tr("Time is up")), color: Theme.textOnSurface },
        { label: Theme.tr("Pace needed"), value: pace, color: Theme.textOnSurface },
        { label: Theme.tr("Against the plan"),
          value: !active ? "\u2014"
               : info.ahead === 0 ? Theme.tr("On plan")
               : amount(Math.abs(info.ahead)) + " " + (info.ahead > 0 ? Theme.tr("ahead") : Theme.tr("behind")),
          color: !active || info.ahead === 0 ? Theme.textOnSurface
               : info.ahead > 0 ? Theme.statusRead : Theme.priority }
    ]

    implicitHeight: column.implicitHeight + 2 * Theme.spacingLarge

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spacingLarge
        spacing: Theme.spacingLarge

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMedium

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                Text {
                    Layout.fillWidth: true
                    text: root.challenge.name
                    color: Theme.textOnSurface
                    font.pixelSize: Theme.fontSizeTitle
                    font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    text: Form.toDisplay(root.challenge.createdAt) + " \u2192 " + Form.toDisplay(root.challenge.deadline)
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeMedium
                }
            }
            Chip {
                Layout.alignment: Qt.AlignTop
                visible: !root.active && !root.upcoming
                interactive: false
                selected: true
                accent: root.tone
                selectedText: root.info.state === "done" ? "#1A1A1A" : Theme.surface
                text: root.info.state === "done" ? Theme.tr("Completed") : Theme.tr("Expired")
            }
            IconButton {
                objectName: "edit-" + root.challenge.id
                Layout.alignment: Qt.AlignTop
                implicitWidth: 28
                implicitHeight: 28
                border.width: 0
                color: "transparent"
                iconSize: 14
                iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/edit.svg"
                tooltip: Theme.tr("Edit")
                onClicked: root.editRequested()
            }
            IconButton {
                objectName: "delete-" + root.challenge.id
                Layout.alignment: Qt.AlignTop
                implicitWidth: 28
                implicitHeight: 28
                border.width: 0
                color: "transparent"
                iconSize: 14
                iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/delete.svg"
                tooltip: Theme.tr("Delete")
                onClicked: root.deleteRequested()
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: {
                        var c = root.challenge;
                        return c.metric === "pages_per_day"
                            ? Math.round(c.currentValue) + " / " + Theme.pages(c.targetValue) + " " + Theme.tr("a day")
                            : c.currentValue + " / " + root.amount(c.targetValue);
                    }
                    color: Theme.textOnSurface
                    font.pixelSize: Theme.fontSizeLarge
                    font.bold: true
                }
                Text {
                    text: Math.round(root.challenge.progress * 100) + "%"
                    color: root.tone
                    font.pixelSize: Theme.fontSizeTitle
                    font.bold: true
                }
            }

            Rectangle {
                id: track
                Layout.fillWidth: true
                Layout.preferredHeight: 10
                radius: 5
                color: Theme.pressed

                Rectangle {
                    width: parent.width * Math.min(1, root.challenge.progress)
                    height: parent.height
                    radius: 5
                    color: root.tone
                }
                // Where an even pace would be today.
                Rectangle {
                    visible: root.active
                    x: Math.min(parent.width - width, parent.width * root.info.expected)
                    y: -4
                    width: 2
                    height: parent.height + 8
                    color: Theme.textOnSurface
                }
            }
            Text {
                visible: root.active
                text: Theme.tr("The line marks where an even pace would be today.")
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeSmall
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMedium
            uniformCellSizes: true

            Repeater {
                model: root.figures

                Rectangle {
                    required property var modelData
                    required property int index
                    objectName: "figure-" + index
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 62
                    radius: Theme.radiusControl
                    color: Theme.hover

                    Column {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4

                        Text {
                            width: parent.width
                            text: parent.parent.modelData.label
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeSmall
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            text: parent.parent.modelData.value
                            color: parent.parent.modelData.color
                            font.pixelSize: 16
                            font.bold: true
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 11
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: root.books.length > 0
            spacing: Theme.spacingMedium

            SectionLabel {
                text: Theme.tr("Finished in this time") + "  \u00B7  " + root.books.length
                accent: Theme.primary
            }
            Flow {
                Layout.fillWidth: true
                spacing: 10

                Repeater {
                    model: root.books

                    CoverTile {
                        required property var modelData
                        book: modelData
                        hint: Form.toDisplay(modelData.endDate)
                        onClicked: root.bookSelected(modelData.id)
                    }
                }
            }
        }
    }
}
