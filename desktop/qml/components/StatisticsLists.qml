import QtQuick
import QtQuick.Layouts
import BookWorm

// The most read authors beside the years of reading.
RowLayout {
    spacing: Theme.spacingLarge
    uniformCellSizes: true

    RankedBars {
        objectName: "authors"
        Layout.fillWidth: true
        Layout.fillHeight: true
        title: Theme.tr("Favourite authors")
        emptyText: Theme.tr("No author with two finished books yet")
        rows: statsProvider.topAuthors.map(a => ({
            label: a.author, count: a.count,
            note: a.avgRating > 0 ? Theme.number(a.avgRating, 1) + " \u2605" : ""
        }))
    }

    Panel {
        objectName: "yearly"
        Layout.fillWidth: true
        Layout.fillHeight: true
        implicitHeight: yearlyColumn.implicitHeight + Theme.spacingLarge * 2

        ColumnLayout {
            id: yearlyColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.spacingLarge
            spacing: Theme.spacingMedium

            Text {
                text: Theme.tr("Yearly Reading Stats")
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
                font.bold: true
            }

            // Header row
            Row {
                Layout.fillWidth: true

                Text {
                    width: parent.width * 0.14
                    text: Theme.tr("Year")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeSmall
                    font.bold: true
                }
                Text {
                    width: parent.width * 0.18
                    text: Theme.tr("Books")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeSmall
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                }
                Text {
                    width: parent.width * 0.26
                    text: Theme.tr("Total Pages")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeSmall
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                }
                Text {
                    width: parent.width * 0.21
                    text: Theme.tr("Avg Pages")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeSmall
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                }
                Text {
                    width: parent.width * 0.21
                    text: Theme.tr("Avg Rating")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeSmall
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                }
            }

            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

            // Data rows
            Repeater {
                model: statsProvider.booksPerYear

                Row {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true

                    Text {
                        width: parent.width * 0.14
                        text: modelData.year
                        color: Theme.textOnSurface
                        font.pixelSize: Theme.fontSizeMedium
                        font.bold: true
                    }
                    Text {
                        width: parent.width * 0.18
                        text: modelData.count
                        color: Theme.primary
                        font.pixelSize: Theme.fontSizeMedium
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                    }
                    Text {
                        width: parent.width * 0.26
                        text: Theme.number(modelData.totalPages)
                        color: Theme.textOnSurface
                        font.pixelSize: Theme.fontSizeMedium
                        horizontalAlignment: Text.AlignHCenter
                    }
                    Text {
                        width: parent.width * 0.21
                        text: modelData.avgPages
                        color: Theme.textOnSurface
                        font.pixelSize: Theme.fontSizeMedium
                        horizontalAlignment: Text.AlignHCenter
                    }
                    Text {
                        width: parent.width * 0.21
                        text: modelData.avgRating > 0
                              ? Theme.number(modelData.avgRating, 1) + " \u2605"
                              : "\u2014"
                        color: Theme.statusPlanned
                        font.pixelSize: Theme.fontSizeMedium
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
            }

            // Empty state
            Text {
                visible: statsProvider.booksPerYear.length === 0
                text: Theme.tr("No yearly data yet")
                color: Theme.textSecondary
                font.italic: true
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: Theme.spacingMedium
            }
        }
    }
}
