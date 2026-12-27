import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BookWorm
import "../logic/series.js" as Series

// Names a series and marks, on the covers, which books belong to it.
Dialog {
    id: dialog

    // Name of the series being changed; empty for a new one.
    property string original: ""
    property var books: []
    property var picked: []

    readonly property string name: nameField.text.trim()
    // Taking another series' name would silently merge the two.
    readonly property bool nameTaken: name.toLowerCase() !== original.toLowerCase()
        && books.some(b => b.series.toLowerCase() === name.toLowerCase() && b.series !== "")
    readonly property bool valid: name !== "" && !nameTaken && (picked.length > 0 || original !== "")

    objectName: "seriesForm"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(820, parent ? parent.width - 60 : 820)
    height: Math.min(680, parent ? parent.height - 60 : 680)
    padding: Theme.spacingXL
    standardButtons: Dialog.NoButton
    closePolicy: Dialog.NoAutoClose
    header: null
    footer: null

    background: Panel { elevated: true }

    function openFor(seriesName) {
        original = seriesName;
        books = bookController.getBooksWithSeries();
        picked = seriesName === "" ? [] : books.filter(b => b.series === seriesName).map(b => b.id);
        nameField.text = seriesName;
        searchField.text = "";
        grid.positionViewAtBeginning();
        open();
        if (seriesName === "")
            nameField.forceActiveFocus();
        else
            searchField.forceActiveFocus();
    }

    function toggle(id) {
        picked = picked.indexOf(id) >= 0 ? picked.filter(p => p !== id) : picked.concat([id]);
    }

    contentItem: ColumnLayout {
        spacing: 14

        Text {
            text: dialog.original === "" ? Theme.tr("New series") : Theme.tr("Edit series")
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeTitle
            font.bold: true
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingLarge
            uniformCellSizes: true

            FormField {
                label: Theme.tr("Name of the series")
                FormInput {
                    id: nameField
                    objectName: "name"
                    maximumLength: 256
                    valid: !dialog.nameTaken
                }
            }
            FormField {
                label: Theme.tr("Find a book")
                FormInput {
                    id: searchField
                    objectName: "search"
                    placeholderText: Theme.tr("Title, author or series")
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            GridView {
                id: grid
                anchors.fill: parent
                // Room for the scroll bar next to the covers, not over them.
                anchors.rightMargin: 14
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: Series.pickable(dialog.books, dialog.original, searchField.text)

                readonly property int columns: Math.max(1, Math.floor(width / 124))
                cellWidth: Math.floor(width / columns)
                cellHeight: 214

                ScrollBar.vertical: ScrollBar {
                    parent: grid.parent
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    policy: grid.contentHeight > grid.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                }
                WheelScroll {}

                delegate: Item {
                    id: tile
                    required property var modelData
                    readonly property bool chosen: dialog.picked.indexOf(modelData.id) >= 0
                    readonly property bool elsewhere: modelData.series !== "" && modelData.series !== dialog.original

                    width: grid.cellWidth
                    height: grid.cellHeight

                    Column {
                        anchors.fill: parent
                        anchors.margins: 6
                        spacing: Theme.spacingXS

                        Item {
                            width: parent.width
                            height: 150

                            CoverTile {
                                id: cover
                                objectName: "pick-" + tile.modelData.id
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 100
                                height: 150
                                book: tile.modelData
                                hint: tile.modelData.author
                                dimmed: !tile.chosen
                                onClicked: dialog.toggle(tile.modelData.id)
                                Accessible.role: Accessible.CheckBox
                                Accessible.checkable: true
                                Accessible.checked: tile.chosen
                                Accessible.onToggleAction: clicked()
                            }
                            Rectangle {
                                anchors.fill: cover
                                visible: tile.chosen
                                color: "transparent"
                                radius: Theme.radiusSmall
                                border.width: 3
                                border.color: Theme.primary
                            }
                            Rectangle {
                                anchors.right: cover.right
                                anchors.top: cover.top
                                anchors.margins: 7
                                width: 24
                                height: 24
                                radius: 12
                                color: tile.chosen ? Theme.primary : Theme.surface
                                border.width: tile.chosen ? 0 : 2
                                border.color: Theme.textSecondary

                                Text {
                                    anchors.centerIn: parent
                                    visible: tile.chosen
                                    text: "\u2713"
                                    color: Theme.textOnPrimary
                                    font.pixelSize: 15
                                    font.bold: true
                                }
                            }
                        }
                        Text {
                            width: parent.width
                            text: tile.modelData.title
                            color: Theme.textOnSurface
                            font.pixelSize: Theme.fontSizeSmall
                            font.bold: tile.chosen
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                        }
                        // Choosing a book of another series moves it here.
                        Text {
                            width: parent.width
                            text: tile.elsewhere ? tile.modelData.series : tile.modelData.author
                            color: tile.elsewhere ? Theme.priority : Theme.textSecondary
                            font.pixelSize: Theme.fontSizeSmall
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            EmptyState {
                anchors.fill: parent
                visible: grid.count === 0
                compact: true
                title: Theme.tr("No books found")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMedium

            Text {
                Layout.fillWidth: true
                readonly property int moved: dialog.books.filter(b => b.series !== "" && b.series !== dialog.original
                                                                 && dialog.picked.indexOf(b.id) >= 0).length
                text: dialog.nameTaken ? Theme.tr("A series with this name already exists")
                    : dialog.picked.length === 0 && dialog.original !== ""
                        ? Theme.tr("With no books the series will disappear. The books stay.")
                    : Theme.tr("Selected") + ": " + Theme.books(dialog.picked.length)
                      + (moved > 0 ? "  \u00B7  " + Theme.tr("moved from another series") + ": " + moved : "")
                color: dialog.nameTaken ? Theme.error : Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
                elide: Text.ElideRight
            }
            AppButton {
                variant: "ghost"
                text: Theme.tr("Cancel")
                onClicked: dialog.reject()
            }
            AppButton {
                objectName: "save"
                text: Theme.tr("Save")
                enabledState: dialog.valid
                onClicked: if (bookController.setSeriesBooks(dialog.original, dialog.name, dialog.picked)) dialog.close()
            }
        }
    }
}
