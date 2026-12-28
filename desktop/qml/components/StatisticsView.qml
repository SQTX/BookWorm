import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BookWorm

Item {
    id: statisticsPage

    ColumnLayout {
        id: shellColumn
        anchors.fill: parent
        spacing: Theme.sectionGap

        // ═══════════════════════════════════
        // Header + Year filter
        // ═══════════════════════════════════
        PageHeader {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.pageMargin
            Layout.rightMargin: Theme.pageMargin
            Layout.topMargin: Theme.pageMargin
            title: Theme.tr("Statistics")
            subtitle: statsProvider.selectedYear === 0
                      ? Theme.tr("All time")
                      : String(statsProvider.selectedYear)
            // The TabBar directly below already draws a line; a second one here
            // would stack two rules a few pixels apart.
            showRule: false

            FilterSelect {
                objectName: "yearFilter"
                Layout.preferredWidth: 200
                font.pixelSize: Theme.fontSizeMedium
                options: [{ value: 0, label: Theme.tr("All time") }]
                         .concat(statsProvider.availableYears.map(y => ({ value: y, label: String(y) })))
                value: statsProvider.selectedYear
                onChosen: year => statsProvider.selectedYear = year
            }
        }

        // ═══════════════════════════════════
        // Tabs
        // ═══════════════════════════════════
        TabBar {
            id: statsTabs
            Layout.fillWidth: true
            Layout.leftMargin: Theme.pageMargin
            Layout.rightMargin: Theme.pageMargin
            Material.accent: Theme.primary

            background: Rectangle {
                color: "transparent"

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: Theme.outline
                }
            }

            TabButton { text: Theme.tr("Overview") }
            TabButton { text: Theme.tr("Sessions") }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: statsTabs.currentIndex

            StatisticsOverview { }
            StatisticsSessions { }
        }
    }
}
