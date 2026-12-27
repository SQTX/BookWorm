import QtQuick
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form

// One loan: the book, who has it or whose it is, and for how long.
Panel {
    id: root

    property var loan: ({})
    property color tone: Theme.primary
    readonly property bool closed: loan.returnedOn !== undefined && loan.returnedOn !== ""

    signal bookSelected()
    signal returned()
    signal deleteRequested()

    objectName: "loan-" + loan.id
    implicitHeight: 108 + 2 * Theme.cardPadding

    RowLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.spacingLarge

        CoverTile {
            book: ({ id: root.loan.bookId, title: root.loan.title, coverImagePath: root.loan.coverImagePath })
            onClicked: root.bookSelected()
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingXS

            Text {
                Layout.fillWidth: true
                text: root.loan.title
                color: Theme.textOnSurface
                font.pixelSize: Theme.fontSizeLarge
                font.bold: true
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: root.loan.author
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                visible: text !== ""
                text: root.loan.note || ""
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeSmall
                font.italic: true
                elide: Text.ElideRight
            }
            Item { Layout.fillHeight: true }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingMedium

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        Layout.fillWidth: true
                        text: Theme.tr(root.loan.direction === "lent" ? "with" : "from") + " " + root.loan.counterparty
                        color: root.tone
                        font.pixelSize: Theme.fontSizeMedium
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: (root.closed ? Form.toDisplay(root.loan.loanedOn) + " \u2192 " + Form.toDisplay(root.loan.returnedOn)
                                           : Theme.tr("since") + " " + Form.toDisplay(root.loan.loanedOn))
                              + (root.loan.days > 0 ? "  \u00B7  " + Theme.days(root.loan.days) : "")
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSizeSmall
                        elide: Text.ElideRight
                    }
                }
                AppButton {
                    objectName: "return-" + root.loan.id
                    visible: !root.closed
                    variant: "outline"
                    text: Theme.tr(root.loan.direction === "lent" ? "It is back" : "Given back")
                    onClicked: root.returned()
                }
                IconButton {
                    objectName: "delete-" + root.loan.id
                    visible: root.closed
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
        }
    }
}
