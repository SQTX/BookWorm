import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BookWorm
import "../logic/series.js" as Series

Item {
    id: seriesPage

    signal bookSelected(int bookId)

    property var seriesData: []

    function reload() { seriesData = bookController.getSeriesList(); }

    Component.onCompleted: reload()

    Connections {
        target: bookController
        function onBooksChanged() { seriesPage.reload(); }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        spacing: Theme.sectionGap

        PageHeader {
            Layout.fillWidth: true
            title: Theme.tr("Series")
            subtitle: seriesPage.seriesData.length > 0
                      ? Theme.seriesCount(seriesPage.seriesData.length) + "  \u00B7  " + Theme.tr("read to the end") + ": "
                        + seriesPage.seriesData.filter(s => s.read === s.total).length
                      : ""

            AppButton {
                objectName: "newSeries"
                text: Theme.tr("New series")
                onClicked: seriesDialog.openFor("")
            }
        }

        EmptyState {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: seriesPage.seriesData.length === 0
            icon: "qrc:/qt/qml/BookWorm/src/img/icons/book-cover.svg"
            title: Theme.tr("No series yet")
            hint: Theme.tr("Give a series a name and mark the books that belong to it.")
            actionText: Theme.tr("New series")
            onActionClicked: seriesDialog.openFor("")
        }

        Flickable {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: grid.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            visible: seriesPage.seriesData.length > 0

            ScrollBar.vertical: PageScrollBar { page: seriesPage; flickable: scroller }
            WheelScroll {}

            GridLayout {
                id: grid
                width: parent.width
                columns: width >= 1500 ? 3 : (width >= 760 ? 2 : 1)
                rowSpacing: Theme.spacingLarge
                columnSpacing: Theme.spacingLarge
                uniformCellWidths: true

                Repeater {
                    model: seriesPage.seriesData

                    SeriesCard {
                        required property var modelData
                        required property int index
                        objectName: "series-" + index
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 1
                        series: modelData
                        onBookSelected: id => seriesPage.bookSelected(id)
                        onEditRequested: seriesDialog.openFor(modelData.name)
                    }
                }
            }
        }
    }

    SeriesDialog { id: seriesDialog }
}
