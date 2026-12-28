import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs
import QtCore
import BookWorm
import "../logic/bookform.js" as Form
import "../logic/bookpage.js" as BookPage

Item {
    id: detailsPage

    property int bookId: -1
    property var bookData: ({})
    property var quotes: []
    property var highlights: []
    property var sessions: []
    property var loanHistory: []
    property var openLoan: ({})

    readonly property var stats: BookPage.reading(
        sessions,
        bookData.status === "reading" ? (bookData.pageCount || 0) - (bookData.currentPage || 0) : 0,
        Qt.formatDate(new Date(), "yyyy-MM-dd"))

    readonly property var aboutRows: {
        var forms = { audiobook: "Audiobook", audiobook_support: "Audiobook Support" };
        return known([
            { label: Theme.tr("Type"), value: Theme.typeLabel(bookData.itemType || "book")
                                              + (bookData.isNonFiction ? ", " + Theme.tr("Technical").toLowerCase() : "") },
            { label: Theme.tr("Format"), value: Theme.tr(forms[bookData.audioMode] || "") },
            { label: Theme.tr("Pages"), value: bookData.pageCount },
            { label: Theme.tr("Series name"), value: bookData.series },
            { label: Theme.tr("Language"), value: Theme.tr(bookData.language || "") },
            { label: Theme.tr("Publisher"), value: bookData.publisher },
            { label: Theme.tr("Published Year"), value: bookData.publicationYear },
            { label: Theme.tr("ISBN"), value: bookData.isbn }
        ]);
    }

    readonly property var readingRows: {
        var span = BookPage.daysBetween(bookData.startDate, bookData.endDate);
        return known([
            { label: Theme.tr("Started"), value: Form.toDisplay(bookData.startDate) },
            { label: Theme.tr("Finished"), value: Form.toDisplay(bookData.endDate) },
            { label: Theme.tr("Reading time"), value: span > 0 ? Theme.days(span) : "" },
            { label: Theme.tr("Days with reading"), value: stats.days },
            { label: Theme.tr("Pages per day"), value: stats.pace > 0 ? Math.round(stats.pace) : "" },
            { label: Theme.tr("Finish at this pace"), value: Form.toDisplay(stats.finish) },
            { label: Theme.tr("Times read"), value: bookData.readCount ? bookData.readCount + "\u00D7" : "" }
        ]);
    }

    readonly property var loanRows: loanHistory.map(l => ({
        label: (l.direction === "lent" ? Theme.tr("With") : Theme.tr("Borrowed from")) + " " + l.counterparty,
        value: Form.toDisplay(l.loanedOn)
               + (l.returnedOn ? " \u2192 " + Form.toDisplay(l.returnedOn) : "")
               + "  \u00B7  " + Theme.days(l.days)
               + (l.note ? "  \u00B7  " + l.note : "")
    }))

    signal back()
    signal bookDeleted()

    // Rows with something to say; an unknown year is 0.
    function known(rows) {
        return rows.filter(row => row.value).map(row => ({ label: row.label, value: String(row.value) }));
    }

    Component.onCompleted: loadData()
    Component.onDestruction: notesPanel.commit()

    // Saves what is being typed. When that fails the page has to stay, and the reason
    // is scrolled into view: it stands at the bottom of the notes, with the way to
    // discard them.
    function mayLeave() {
        if (notesPanel.commit())
            return true;
        scroller.contentY = Math.max(0, Math.min(scroller.contentHeight - scroller.height,
            mainColumn.y + notesPanel.y + notesPanel.height + Theme.pageMargin - scroller.height));
        return false;
    }

    // For leaving without saving: the library was replaced, and the number of this
    // book may be another one's now.
    function abandon() { notesPanel.discard(); }

    function loadData() {
        var book = bookController.getBookDetails(bookId);
        // Already deleted; the page is on its way out.
        if (book.id === undefined)
            return;
        bookData = book;
        quotes = bookController.getQuotesForBook(bookId);
        highlights = bookController.getHighlightsForBook(bookId);
        sessions = bookController.getSessionsForBook(bookId);
        loadLoans();
    }

    function loadLoans() {
        loanHistory = loans.forBook(bookId);
        openLoan = loans.openLoanFor(bookId);
    }

    function startReading() {
        var data = bookController.getBookDetails(bookId);
        data.status = "reading";
        if (!data.startDate)
            data.startDate = Qt.formatDate(new Date(), "yyyy-MM-dd");
        bookController.updateBook(data);
        loadData();
    }

    Connections {
        target: loans
        function onChanged() { detailsPage.loadLoans(); }
    }
    Connections {
        target: bookController
        function onBooksChanged() { detailsPage.loadData(); }
    }

    LoanDialog { id: loanDialog }

    UpdatePageDialog {
        id: updatePageDialog
        onPageSaved: (page) => {
            bookController.updateReadingProgress(detailsPage.bookId, page);
            detailsPage.loadData();
        }
        onFinishRequested: markAsReadDialog.open()
    }

    MarkAsReadDialog {
        id: markAsReadDialog
        objectName: "markAsReadDialog"
        bookId: detailsPage.bookId
        onAccepted: detailsPage.loadData()
    }

    // Per-book Markdown export (quotes, highlights, summary, review, notes).
    FileDialog {
        id: exportNoteDialog
        title: Theme.tr("Export MD")
        fileMode: FileDialog.SaveFile
        nameFilters: ["Markdown (*.md)"]
        defaultSuffix: "md"
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        currentFile: {
            var safe = (detailsPage.bookData.title || "book")
                       .replace(/[^\p{L}\p{N}]+/gu, "_").replace(/^_+|_+$/g, "");
            return currentFolder + "/" + (safe || "book") + ".md";
        }

        onAccepted: bookController.exportBookNotesToMarkdown(detailsPage.bookId, selectedFile)
    }

    Flickable {
        id: scroller
        anchors.fill: parent
        contentWidth: width
        contentHeight: mainColumn.implicitHeight + 2 * Theme.pageMargin
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: PageScrollBar { flickable: scroller }
        WheelScroll {}

        ColumnLayout {
            id: mainColumn
            width: Math.min(parent.width, Theme.contentMaxWidth) - 2 * Theme.pageMargin
            x: (parent.width - width) / 2
            y: Theme.pageMargin
            spacing: Theme.spacingLarge

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingMedium

                AppButton {
                    objectName: "back"
                    variant: "outline"
                    text: "\u2190  " + Theme.tr("Back")
                    onClicked: {
                        if (detailsPage.mayLeave())
                            detailsPage.back();
                    }
                }
                Item { Layout.fillWidth: true }
                AppButton {
                    variant: "outline"
                    iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/export.svg"
                    text: Theme.tr("Export MD")
                    onClicked: {
                        if (detailsPage.mayLeave())
                            exportNoteDialog.open();
                    }
                }
                AppButton {
                    objectName: "edit"
                    variant: "outline"
                    iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/edit.svg"
                    text: Theme.tr("Edit")
                    onClicked: {
                        if (!detailsPage.mayLeave())
                            return;
                        editDialog.editData = bookController.getBookDetails(detailsPage.bookId);
                        editDialog.open();
                    }
                }
                AppButton {
                    variant: "outline"
                    iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/delete.svg"
                    text: Theme.tr("Delete")
                    onClicked: deleteConfirm.open()
                }
            }

            BookHero {
                objectName: "hero"
                Layout.fillWidth: true
                book: detailsPage.bookData
                openLoan: detailsPage.openLoan
                onStartRequested: detailsPage.startReading()
                onUpdatePageRequested: updatePageDialog.openFor(detailsPage.bookData.title,
                                                                detailsPage.bookData.currentPage || 0,
                                                                detailsPage.bookData.pageCount || 0)
                onFinishRequested: markAsReadDialog.open()
                onLoanRequested: loanDialog.openFor(detailsPage.bookId, detailsPage.bookData.title || "", "lent")
                onReturnRequested: loans.endLoan(detailsPage.openLoan.id, "")
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingLarge

                FactsPanel {
                    objectName: "about"
                    title: Theme.tr("About the book")
                    rows: detailsPage.aboutRows
                }

                FactsPanel {
                    objectName: "reading"
                    title: Theme.tr("Reading history")
                    rows: detailsPage.readingRows

                    EmptyState {
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.spacingLarge
                        visible: detailsPage.readingRows.length === 0 && detailsPage.sessions.length === 0
                        compact: true
                        title: detailsPage.bookData.status === "planned"
                               ? Theme.tr("Not started yet") : Theme.tr("No dates or sessions yet")
                        hint: Theme.tr("Dates, pace and every reading day will show up here.")
                    }

                    SessionBars {
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.spacingLarge
                        visible: detailsPage.stats.perDay.length > 0
                        days: detailsPage.stats.perDay.slice(-14)
                    }
                }
            }

            FactsPanel {
                visible: detailsPage.loanRows.length > 0
                Layout.fillHeight: false
                title: Theme.tr("Lending")
                rows: detailsPage.loanRows
            }

            BookNotesPanel {
                id: notesPanel
                objectName: "notes"
                Layout.fillWidth: true
                bookId: detailsPage.bookId
                book: detailsPage.bookData
                quotes: detailsPage.quotes
                highlights: detailsPage.highlights
                onChanged: detailsPage.loadData()
            }
        }
    }

    BookForm {
        id: editDialog
        objectName: "editForm"
        mode: "edit"
        onAccepted: detailsPage.loadData()
    }

    // ── Delete confirmation ──
    Dialog {
        id: deleteConfirm
        title: Theme.tr("Delete Book")
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        anchors.centerIn: parent
        Material.theme: Theme.isDark ? Material.Dark : Material.Light
        Material.accent: Theme.primary

        width: 360

        background: Panel { elevated: true }

        Text {
            width: parent.width
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeMedium
            text: Theme.tr("Are you sure you want to delete") + " \"" + (bookData.title || "") + "\"?"
            wrapMode: Text.Wrap
        }

        onAccepted: {
            bookController.deleteBook(bookId);
            detailsPage.bookDeleted();
        }
    }
}
