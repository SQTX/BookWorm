import QtQuick
import QtQuick.Layouts
import BookWorm
import "../logic/statistics.js" as Stats

// One year of reading, with the year before beside it.
Panel {
    id: root

    property int year: 0
    property var booksPerYear: []

    readonly property var numbers: Stats.yearComparison(booksPerYear, year)

    implicitHeight: row.implicitHeight + Theme.cardPadding * 2

    RowLayout {
        id: row
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: Theme.spacingLarge
        anchors.rightMargin: Theme.spacingLarge
        spacing: Theme.spacingLarge * 2

        Text {
            objectName: "year"
            text: String(root.year)
            color: Theme.primary
            font.pixelSize: 34
            font.bold: true
        }

        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            color: Theme.divider
        }

        Figure {
            name: "books"
            value: root.numbers.books
            caption: Theme.tr("Books")
            previousName: "previousBooks"
            previous: root.numbers.previousBooks
        }

        Figure {
            name: "pages"
            value: root.numbers.pages
            caption: Theme.tr("Pages")
            previousName: "previousPages"
            previous: root.numbers.previousPages
        }
    }

    component Figure: ColumnLayout {
        property string name
        property int value
        property string caption
        property string previousName
        property int previous

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: 2

        Text {
            objectName: parent.name
            text: String(parent.value)
            color: Theme.textOnSurface
            font.pixelSize: 26
            font.bold: true
        }
        Text {
            objectName: parent.previousName
            text: parent.caption + " \u00B7 " + (root.year - 1) + ": " + parent.previous
            color: Theme.textSecondary
            font.pixelSize: Theme.fontSizeMedium
        }
    }
}
