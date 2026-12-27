import QtQuick
import QtQuick.Layouts
import BookWorm
import "../logic/statistics.js" as Stats

// One year of reading, with the year before beside it: books, then pages.
RowLayout {
    id: root

    property int year: 0
    property var booksPerYear: []

    readonly property var numbers: Stats.yearComparison(booksPerYear, year)

    spacing: Theme.spacingLarge
    uniformCellSizes: true

    Comparison {
        objectName: "yearBooks"
        name: "books"
        title: Theme.tr("Books in %1").arg(root.year)
        value: root.numbers.books
        previousName: "previousBooks"
        previous: root.numbers.previousBooks
    }
    Comparison {
        objectName: "yearPages"
        name: "pages"
        title: Theme.tr("Pages in %1").arg(root.year)
        value: root.numbers.pages
        previousName: "previousPages"
        previous: root.numbers.previousPages
    }

    component Comparison: Panel {
        id: panel
        property string name
        property string title
        property int value
        property string previousName
        property int previous
        readonly property int most: Math.max(1, value, previous)

        Layout.fillWidth: true
        implicitHeight: content.implicitHeight + Theme.spacingLarge * 2

        ColumnLayout {
            id: content
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: Theme.spacingLarge
            spacing: Theme.spacingMedium

            Text {
                objectName: panel.name + "Title"
                text: panel.title
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
                font.bold: true
            }
            YearBar {
                name: panel.name
                year: root.year
                value: panel.value
                most: panel.most
                accent: Theme.primary
                strong: true
            }
            YearBar {
                name: panel.previousName
                year: root.year - 1
                value: panel.previous
                most: panel.most
                accent: Theme.textSecondary
            }
        }
    }

    component YearBar: RowLayout {
        id: bar
        property string name
        property int year
        property int value
        property int most
        property color accent
        property bool strong: false

        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        Text {
            Layout.preferredWidth: 38
            text: bar.year
            color: bar.strong ? Theme.textOnSurface : Theme.textSecondary
            font.pixelSize: Theme.fontSizeMedium
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 12
            radius: 4
            color: Theme.surfaceVariant

            Rectangle {
                objectName: bar.name + "Bar"
                width: parent.width * bar.value / bar.most
                height: parent.height
                radius: 4
                color: bar.accent
            }
        }
        Text {
            objectName: bar.name
            Layout.preferredWidth: 60
            text: Theme.number(bar.value)
            color: bar.strong ? Theme.textOnSurface : Theme.textSecondary
            font.pixelSize: bar.strong ? Theme.fontSizeLarge : Theme.fontSizeMedium
            font.bold: bar.strong
            horizontalAlignment: Text.AlignRight
        }
    }
}
