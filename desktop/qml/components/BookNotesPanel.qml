import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import BookWorm

// Everything written about a book, one kind at a time. As five panels under each
// other they were five empty boxes for most books.
Panel {
    id: root

    property int bookId: -1
    property var book: ({})
    property var quotes: []
    property var highlights: []

    // Something was written; the page should read the book again.
    signal changed()

    property string tab: "quotes"
    readonly property bool isText: tab === "summary" || tab === "review" || tab === "notes"
    readonly property var entries: tab === "quotes" ? quotes : highlights
    readonly property bool dirty: isText && field.text.trim() !== _saved.trim()

    property string _saved: ""
    // Why the last attempt to save the text failed, as a translation key.
    property string _failure: ""

    readonly property var tabs: {
        var list = [
            { key: "quotes",     label: Theme.tr("Quotes"),       count: quotes.length },
            { key: "highlights", label: Theme.tr("Highlights"),   count: highlights.length },
            { key: "notes",      label: Theme.tr("Notes"),        text: book.notes || "" },
            { key: "summary",    label: Theme.tr("Book summary"), text: book.summary || "" }
        ];
        // There is nothing to review before the book has been read.
        if (book.status === "read" || book.status === "abandoned" || book.review)
            list.push({ key: "review", label: Theme.tr("Review"), text: book.review || "" });
        return list;
    }

    function _load() {
        _saved = isText ? (book[tab] || "") : "";
        field.text = _saved;
        _failure = "";
    }

    // Saves what has been typed. Called on every way out, so nothing is lost; when it
    // returns false the text is not saved and the way out should not be taken.
    function commit() {
        if (!dirty)
            return true;
        var text = field.text.trim();
        if (tab === "summary")
            _failure = bookController.updateSummary(bookId, text);
        else if (tab === "review")
            _failure = bookController.updateReview(bookId, text);
        else
            _failure = bookController.updateNotes(bookId, text);
        if (_failure !== "")
            return false;
        _saved = text;
        changed();
        return true;
    }

    // Forgets what is being typed.
    function discard() {
        _load();
    }

    function select(key) {
        if (!commit())
            return;
        tab = key;
        _load();
    }

    // Read again after an edit elsewhere, but never over unsaved typing.
    onBookChanged: if (!dirty) _load()

    implicitHeight: column.implicitHeight + 2 * Theme.spacingLarge

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spacingLarge
        spacing: Theme.spacingLarge

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMedium

            Repeater {
                model: root.tabs

                Chip {
                    required property var modelData
                    objectName: "tab-" + modelData.key
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 32
                    text: modelData.label
                          + (modelData.count > 0 ? "  " + modelData.count : (modelData.text ? "  \u2713" : ""))
                    selected: root.tab === modelData.key
                    onClicked: root.select(modelData.key)
                }
            }
        }

        // ── Quotes and highlights ──
        EmptyState {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spacingMedium
            Layout.bottomMargin: Theme.spacingMedium
            visible: !root.isText && root.entries.length === 0
            compact: true
            title: root.tab === "quotes" ? Theme.tr("No quotes yet") : Theme.tr("No highlights yet")
            hint: root.tab === "quotes" ? Theme.tr("Keep the sentences worth coming back to.")
                                        : Theme.tr("Mark a place in the book and what you want to remember from it.")
            actionText: root.tab === "quotes" ? Theme.tr("Add Quote") : Theme.tr("Add Highlight")
            onActionClicked: addDialog.openFor(root.tab)
        }

        Repeater {
            model: root.isText ? [] : root.entries

            RowLayout {
                id: entry
                required property var modelData
                Layout.fillWidth: true
                spacing: Theme.spacingMedium

                Rectangle {
                    Layout.preferredWidth: 3
                    Layout.fillHeight: true
                    radius: 1.5
                    color: Theme.primary
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSmall

                    Text {
                        Layout.fillWidth: true
                        text: entry.modelData.quote !== undefined
                              ? "\u201E" + entry.modelData.quote + "\u201D" : entry.modelData.title
                        color: Theme.textOnSurface
                        font.pixelSize: Theme.fontSizeMedium
                        font.italic: entry.modelData.quote !== undefined
                        font.bold: entry.modelData.quote === undefined
                        wrapMode: Text.Wrap
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: entry.modelData.note || ""
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSizeMedium
                        wrapMode: Text.Wrap
                    }
                    Text {
                        visible: entry.modelData.page > 0
                        text: Theme.tr("Page") + " " + entry.modelData.page
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSizeSmall
                    }
                }
                IconButton {
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: 28
                    implicitHeight: 28
                    border.width: 0
                    color: "transparent"
                    iconSize: 14
                    iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/delete.svg"
                    tooltip: Theme.tr("Delete")
                    onClicked: {
                        if (entry.modelData.quote !== undefined)
                            bookController.removeQuote(entry.modelData.id);
                        else
                            bookController.removeHighlight(entry.modelData.id);
                        root.changed();
                    }
                }
            }
        }

        AppButton {
            visible: !root.isText && root.entries.length > 0
            variant: "outline"
            text: root.tab === "quotes" ? Theme.tr("Add Quote") : Theme.tr("Add Highlight")
            onClicked: addDialog.openFor(root.tab)
        }

        // ── Summary, review, notes ──
        Basic.TextArea {
            id: field
            objectName: "noteText"
            Layout.fillWidth: true
            Layout.minimumHeight: 120
            visible: root.isText
            padding: 10
            wrapMode: TextEdit.Wrap
            selectByMouse: true
            font.family: Qt.application.font.family
            font.pixelSize: Theme.fontSizeMedium
            color: Theme.textOnSurface
            placeholderTextColor: Theme.textSecondary
            placeholderText: root.tab === "summary" ? Theme.tr("Write a brief summary of the book...")
                           : root.tab === "review" ? Theme.tr("Write your review...")
                                                   : Theme.tr("Anything worth writing down...")
            onEditingFinished: root.commit()
            background: Rectangle {
                radius: Theme.radiusControl
                color: Theme.hover
                border.width: 1
                border.color: field.activeFocus ? Theme.primary : Theme.divider
            }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.isText
            spacing: Theme.spacingMedium

            // Always there, so that it also pushes the buttons to the right.
            Text {
                objectName: "noteProblem"
                Layout.fillWidth: true
                text: root._failure !== "" && root.dirty ? Theme.tr(root._failure) : ""
                color: Theme.error
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
            }
            // The way out when it can never be saved, as for a book deleted elsewhere.
            AppButton {
                objectName: "noteDiscard"
                visible: root._failure !== "" && root.dirty
                variant: "ghost"
                text: Theme.tr("Discard changes")
                onClicked: root.discard()
            }
            AppButton {
                text: Theme.tr("Save")
                enabledState: root.dirty
                onClicked: root.commit()
            }
        }
    }

    AddNoteDialog {
        id: addDialog
        objectName: "addNote"
        bookId: root.bookId
        onAccepted: root.changed()
    }
}
