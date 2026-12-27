import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BookWorm
import "../logic/achievements.js" as Achievements

// Everything that can be earned. The locked ones stay readable: a goal nobody
// can see is not a goal.
Item {
    id: root

    property var allEntries: []
    property string filter: "all"   // all | unlocked | locked

    readonly property var groups: Achievements.groups(allEntries, filter)
    readonly property var nearest: filter === "unlocked" ? [] : Achievements.nearest(allEntries, columns)
    readonly property real share: achievements.totalCount > 0
                                  ? achievements.unlockedCount / achievements.totalCount : 0

    readonly property int columns: Math.max(1, Math.floor((scroller.width + gap) / (300 + gap)))
    readonly property int gap: 12
    readonly property real cardWidth: (scroller.width - (columns - 1) * gap) / columns

    readonly property var familyNames: ({
        library: "Your library", read: "Books read", year: "Books read this year", pages: "Pages read",
        series: "Whole series", genres: "Genres", streak: "Days in a row", rereads: "Read again",
        ratings: "Rated books", notes: "Quotes and highlights"
    })

    function reload() {
        allEntries = achievements.entries();
    }

    Component.onCompleted: reload()

    Connections {
        target: achievements
        function onChanged() { root.reload(); }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        spacing: Theme.sectionGap

        PageHeader {
            Layout.fillWidth: true
            title: Theme.tr("Achievements")
            subtitle: Theme.tr("Unlocked") + ": " + achievements.unlockedCount + " / " + achievements.totalCount

            Row {
                spacing: Theme.spacingSmall

                Repeater {
                    model: [{ key: "all", label: "All" }, { key: "unlocked", label: "Unlocked" },
                            { key: "locked", label: "Locked" }]

                    Chip {
                        required property var modelData
                        text: Theme.tr(modelData.label)
                        selected: root.filter === modelData.key
                        onClicked: root.filter = modelData.key
                    }
                }
            }
        }

        EmptyState {
            objectName: "empty"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.groups.length === 0
            icon: "qrc:/qt/qml/BookWorm/src/img/icons/achievements.svg"
            title: root.filter === "unlocked" ? Theme.tr("Nothing unlocked yet") : Theme.tr("Everything is unlocked")
            hint: root.filter === "unlocked" ? Theme.tr("Finish a book to earn your first one")
                                             : Theme.tr("There is nothing left to earn")
        }

        Flickable {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.groups.length > 0
            clip: true
            contentWidth: width
            contentHeight: column.implicitHeight
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: PageScrollBar { page: root; flickable: scroller }
            WheelScroll {}

            Column {
                id: column
                width: parent.width
                spacing: Theme.spacingXL

                Panel {
                    visible: root.filter === "all"
                    width: parent.width
                    height: 76

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spacingLarge
                        spacing: Theme.spacingLarge

                        Text {
                            text: achievements.unlockedCount + " / " + achievements.totalCount
                            color: Theme.textOnSurface
                            font.pixelSize: 24
                            font.bold: true
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 10
                            radius: 5
                            color: Theme.pressed

                            Rectangle {
                                width: parent.width * root.share
                                height: parent.height
                                radius: 5
                                color: Theme.primary
                            }
                        }
                        Text {
                            text: Math.round(100 * root.share) + "%"
                            color: Theme.primary
                            font.pixelSize: Theme.fontSizeTitle
                            font.bold: true
                        }
                    }
                }

                Section {
                    visible: root.nearest.length > 0
                    title: Theme.tr("Almost there")
                    entries: root.nearest
                    prefix: "nearest-"
                }

                Repeater {
                    model: root.groups

                    Section {
                        required property var modelData
                        title: Theme.tr(root.familyNames[modelData.family] || modelData.family)
                        count: modelData.unlocked + " / " + modelData.total
                        entries: modelData.entries
                    }
                }
            }
        }
    }

    component Section: Column {
        id: section
        property string title
        property string count: ""
        property string prefix: ""
        property var entries: []

        width: column.width
        spacing: Theme.spacingMedium

        SectionLabel {
            text: section.title + (section.count !== "" ? "  \u00B7  " + section.count : "")
            accent: Theme.primary
        }
        Grid {
            columns: root.columns
            spacing: root.gap

            Repeater {
                model: section.entries

                AchievementCard {
                    required property var modelData
                    required property int index
                    objectName: section.prefix !== "" ? section.prefix + index : "achievement-" + modelData.key
                    width: root.cardWidth
                    entry: modelData
                }
            }
        }
    }
}
