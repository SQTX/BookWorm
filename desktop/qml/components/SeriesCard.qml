import QtQuick
import QtQuick.Layouts
import BookWorm
import "../logic/series.js" as Series

// A series as the shelf it is: every book by its cover, the unread ones faded.
Panel {
    id: root

    property var series: ({ name: "", total: 0, read: 0, books: [] })

    signal bookSelected(int bookId)
    signal editRequested()

    readonly property var books: Series.ordered(series.books)
    readonly property bool complete: series.read === series.total
    readonly property real rating: Series.averageRating(series.books)
    readonly property var authors: books.map(b => b.author).filter((a, i, all) => all.indexOf(a) === i)
    readonly property string standing: {
        if (complete)
            return Theme.tr("Read to the end");
        var now = books.find(b => b.status === "reading");
        if (now)
            return Theme.tr("Now reading") + ": " + now.title;
        return Theme.tr("Waiting") + ": " + Theme.books(series.total - series.read);
    }

    implicitHeight: column.implicitHeight + 2 * Theme.spacingLarge

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spacingLarge
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingLarge

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingXS

                Text {
                    Layout.fillWidth: true
                    text: root.series.name
                    color: Theme.textOnSurface
                    font.pixelSize: Theme.fontSizeLarge
                    font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: root.authors.join(", ")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeMedium
                    elide: Text.ElideRight
                }
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignTop
                spacing: Theme.spacingXS

                Text {
                    Layout.alignment: Qt.AlignRight
                    text: root.series.read + " / " + root.series.total
                    color: root.complete ? Theme.statusRead : Theme.textOnSurface
                    font.pixelSize: Theme.fontSizeLarge
                    font.bold: true
                }
                Text {
                    Layout.alignment: Qt.AlignRight
                    visible: root.rating > 0
                    text: "\u2605 " + Number(root.rating).toLocaleString(Qt.locale(Theme.language), "f", 1)
                    color: Theme.statusPlanned
                    font.pixelSize: Theme.fontSizeMedium
                }
            }
            IconButton {
                objectName: "edit-" + root.objectName
                Layout.alignment: Qt.AlignTop
                implicitWidth: 28
                implicitHeight: 28
                border.width: 0
                color: "transparent"
                iconSize: 14
                iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/edit.svg"
                tooltip: Theme.tr("Edit series")
                onClicked: root.editRequested()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 8
            radius: 4
            color: Theme.pressed

            Rectangle {
                width: root.series.total > 0 ? parent.width * root.series.read / root.series.total : 0
                height: parent.height
                radius: 4
                color: Theme.statusRead
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: 10

            Repeater {
                model: root.books

                CoverTile {
                    required property var modelData
                    book: modelData
                    hint: Theme.statusLabel(modelData.status)
                          + (modelData.rating > 0 ? "  \u00B7  \u2605 " + modelData.rating : "")
                    stripe: Theme.statusColor(modelData.status)
                    dimmed: modelData.status === "planned" || modelData.status === "abandoned"
                    onClicked: root.bookSelected(modelData.id)
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: root.standing
            color: root.complete ? Theme.statusRead : Theme.textSecondary
            font.pixelSize: Theme.fontSizeMedium
            elide: Text.ElideRight
        }
    }
}
