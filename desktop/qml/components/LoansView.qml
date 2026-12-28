import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BookWorm

// Who has your books, whose books you have, and what has come back. Open loans
// come longest-out first: without due dates, age is the only sign of a
// forgotten one.
Item {
    id: root

    property var openLoans: []
    property var pastLoans: []
    property bool showHistory: false

    signal bookSelected(int bookId)

    readonly property var lent: openLoans.filter(l => l.direction === "lent")
    readonly property var borrowed: openLoans.filter(l => l.direction === "borrowed")

    readonly property int columns: scroller.width >= 760 ? 2 : 1
    readonly property real cardWidth: (scroller.width - (columns - 1) * Theme.spacingLarge) / columns

    function reload() {
        openLoans = loans.openLoans();
        pastLoans = loans.history();
    }

    Component.onCompleted: reload()

    Connections {
        target: loans
        function onChanged() { root.reload(); }
    }
    // Deleting a book deletes its loans.
    Connections {
        target: bookController
        function onBooksChanged() { root.reload(); }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        spacing: Theme.sectionGap

        PageHeader {
            Layout.fillWidth: true
            title: Theme.tr("Lending")
            subtitle: Theme.tr("Lent out") + ": " + root.lent.length + "  \u00B7  "
                      + Theme.tr("Borrowed") + ": " + root.borrowed.length

            AppButton {
                visible: root.pastLoans.length > 0
                variant: "outline"
                text: (root.showHistory ? Theme.tr("Hide history") : Theme.tr("Show history"))
                      + " (" + root.pastLoans.length + ")"
                onClicked: root.showHistory = !root.showHistory
            }
        }

        Flickable {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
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

                Section {
                    title: Theme.tr("Lent out")
                    hint: Theme.tr("Books somebody else has right now")
                    rows: root.lent
                    tone: Theme.statusReading
                }
                Section {
                    title: Theme.tr("Borrowed")
                    hint: Theme.tr("Books here that belong to somebody else")
                    rows: root.borrowed
                    tone: Theme.statusPlanned
                }
                EmptyState {
                    width: parent.width
                    // Alone on the page it has all of it, and the page scrolls where
                    // that is too low. The history, when open, follows it.
                    height: root.showHistory && root.pastLoans.length > 0
                            ? 260 : Math.max(scroller.height, implicitHeight)
                    visible: root.openLoans.length === 0
                    icon: "qrc:/qt/qml/BookWorm/src/img/icons/lending.svg"
                    title: Theme.tr("Nothing is out on loan")
                    hint: Theme.tr("Right-click a book, or open it, to record that it changed hands.")
                }
                Section {
                    visible: root.showHistory && rows.length > 0
                    title: Theme.tr("Returned")
                    hint: Theme.tr("Loans that have come back")
                    rows: root.pastLoans
                    tone: Theme.textSecondary
                }
            }
        }
    }

    component Section: Column {
        id: section
        property string title
        property string hint
        property var rows: []
        property color tone

        width: column.width
        visible: rows.length > 0
        spacing: Theme.spacingMedium

        Column {
            spacing: Theme.spacingXS

            SectionLabel {
                text: section.title + "  \u00B7  " + section.rows.length
                accent: Theme.primary
            }
            Text {
                text: section.hint
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeSmall
            }
        }
        Grid {
            columns: root.columns
            spacing: Theme.spacingLarge

            Repeater {
                model: section.rows

                LoanCard {
                    required property var modelData
                    width: root.cardWidth
                    loan: modelData
                    tone: section.tone
                    onBookSelected: root.bookSelected(modelData.bookId)
                    onReturned: loans.endLoan(modelData.id, "")
                    onDeleteRequested: {
                        deleteConfirm.loan = modelData;
                        deleteConfirm.open();
                    }
                }
            }
        }
    }

    Dialog {
        id: deleteConfirm
        objectName: "deleteConfirm"
        property var loan: ({})

        title: Theme.tr("Delete from history")
        modal: true
        width: 360
        anchors.centerIn: parent
        standardButtons: Dialog.Cancel | Dialog.Yes
        Material.theme: Theme.isDark ? Material.Dark : Material.Light
        Material.accent: Theme.primary
        background: Panel { elevated: true }

        Text {
            width: parent.width
            text: Theme.tr("Are you sure you want to delete") + " \"" + (deleteConfirm.loan.title || "") + "\"?"
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeMedium
            wrapMode: Text.Wrap
        }

        onAccepted: loans.deleteLoan(loan.id)
    }
}
