import QtQuick
import QtQuick.Layouts
import BookWorm

// The top of the statistics overview: totals, this year against the last one,
// what the library is made of and how its books were rated.
ColumnLayout {
    id: root

    // The year being compared with the one before it.
    property int year: 0

    spacing: Theme.spacingLarge

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingLarge
        uniformCellSizes: true

        StatCard {
            objectName: "totalBooks"
            value: Theme.number(statsProvider.totalBooks)
            label: Theme.tr("Total Books")
            accent: Theme.primary
        }
        StatCard {
            objectName: "booksRead"
            value: Theme.number(statsProvider.totalBooksRead)
            label: Theme.tr("Books Read")
            accent: Theme.statusRead
        }
        StatCard {
            objectName: "pagesRead"
            value: Theme.number(statsProvider.totalPagesRead)
            label: Theme.tr("Pages Read")
            accent: Theme.secondary
        }
        StatCard {
            objectName: "averagePages"
            value: statsProvider.averagePagesPerBook > 0
                   ? Theme.number(statsProvider.averagePagesPerBook) : "\u2014"
            label: Theme.tr("Avg Pages/Book")
            accent: Theme.statusReading
        }
    }

    YearSummary {
        Layout.fillWidth: true
        year: root.year
        booksPerYear: statsProvider.booksPerYear
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingLarge
        uniformCellSizes: true

        LibraryShares {
            objectName: "library"
            Layout.fillWidth: true
            Layout.fillHeight: true
            counts: statsProvider.statusDistribution
        }

        RankedBars {
            objectName: "ratings"
            Layout.fillWidth: true
            Layout.fillHeight: true
            title: Theme.tr("Average Rating")
            emptyText: Theme.tr("No ratings yet")
            accent: Theme.statusPlanned
            labelWidth: 32
            rows: statsProvider.ratingDistribution.map(r => ({
                label: r.rating + " \u2605", count: r.count
            }))

            RowLayout {
                visible: statsProvider.averageRating > 0
                spacing: Theme.spacingMedium

                Text {
                    objectName: "averageRating"
                    text: Theme.number(statsProvider.averageRating, 1)
                    color: Theme.textOnSurface
                    font.pixelSize: 30
                    font.bold: true
                }
                Text {
                    Layout.alignment: Qt.AlignBaseline
                    text: Theme.tr("out of 6")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeMedium
                }
                Item { Layout.fillWidth: true }
                Repeater {
                    model: 6
                    Text {
                        required property int index
                        readonly property bool lit: index < Math.round(statsProvider.averageRating)
                        text: lit ? "\u2605" : "\u2606"
                        color: lit ? Theme.statusPlanned : Theme.textSecondary
                        font.pixelSize: 22
                    }
                }
            }
        }
    }

    component StatCard: Panel {
        id: statCard
        property string value
        property string label

        Layout.fillWidth: true
        implicitHeight: figures.implicitHeight + Theme.spacingLarge * 2
        interactive: true

        ColumnLayout {
            id: figures
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: Theme.spacingLarge
            spacing: Theme.spacingSmall

            Text {
                Layout.fillWidth: true
                text: statCard.label
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
                font.bold: true
                elide: Text.ElideRight
            }
            Text {
                text: statCard.value
                color: statCard.accent
                font.pixelSize: 30
                font.bold: true
            }
        }
    }
}
