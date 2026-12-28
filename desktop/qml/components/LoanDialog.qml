import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form

// Records that a book changed hands: lent to somebody, or borrowed from them.
Dialog {
    id: root

    property int bookId: -1
    property string bookTitle: ""
    property string direction: "lent"   // lent | borrowed

    // Asked again on opening, so a window left open overnight knows the date.
    property string today: ""
    readonly property string isoDate: Form.toIso(dateField.text) || ""
    readonly property bool dateValid: isoDate !== "" && isoDate <= today
    readonly property bool valid: personField.text.trim() !== "" && !personField.tooLong && dateValid

    signal saved()
    // The book already has an open loan; the caller explains.
    signal refused()

    modal: true
    anchors.centerIn: Overlay.overlay
    width: 520
    padding: Theme.spacingXL
    standardButtons: Dialog.NoButton
    closePolicy: Dialog.NoAutoClose
    header: null
    footer: null

    background: Panel { elevated: true }

    function openFor(id, title, dir) {
        bookId = id;
        bookTitle = title;
        direction = dir || "lent";
        today = Qt.formatDate(new Date(), "yyyy-MM-dd");
        personField.text = "";
        noteField.text = "";
        dateField.text = Form.toDisplay(today);
        open();
        personField.forceActiveFocus();
    }

    function save() {
        if (!valid)
            return;
        var ok = loans.startLoan(bookId, direction, personField.text.trim(), isoDate, noteField.text.trim());
        close();
        if (ok)
            saved();
        else
            refused();
    }

    contentItem: ColumnLayout {
        spacing: 14

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXS

            Text {
                text: Theme.tr("Lending")
                color: Theme.textOnSurface
                font.pixelSize: Theme.fontSizeTitle
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                text: root.bookTitle
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
                elide: Text.ElideRight
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMedium
            uniformCellSizes: true

            Repeater {
                model: [{ key: "lent", label: "I lent it out" }, { key: "borrowed", label: "I borrowed it" }]

                Chip {
                    required property var modelData
                    objectName: "direction-" + modelData.key
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 32
                    text: Theme.tr(modelData.label)
                    selected: root.direction === modelData.key
                    onClicked: root.direction = modelData.key
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingLarge
            uniformCellSizes: true

            FormField {
                label: root.direction === "lent" ? Theme.tr("Who has it") : Theme.tr("Whose is it")
                SuggestInput {
                    id: personField
                    objectName: "person"
                    limit: 256
                    placeholderText: Theme.tr("Name")
                    source: () => loans.people()
                    Keys.onReturnPressed: root.save()
                }
            }
            FormField {
                label: Theme.tr("Date")
                FormInput {
                    id: dateField
                    objectName: "date"
                    placeholderText: "DD-MM-YYYY"
                    maximumLength: 10
                    validator: RegularExpressionValidator { regularExpression: /[0-9.\/\-]*/ }
                    valid: activeFocus || root.dateValid
                    Keys.onReturnPressed: root.save()
                }
            }
        }

        FormField {
            label: Theme.tr("Note") + " (" + Theme.tr("optional") + ")"
            FormInput {
                id: noteField
                objectName: "note"
                placeholderText: Theme.tr("Anything worth remembering")
                Keys.onReturnPressed: root.save()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spacingMedium
            spacing: Theme.spacingMedium

            // Always there, so that it also pushes the buttons to the right.
            Text {
                objectName: "problem"
                Layout.fillWidth: true
                text: personField.tooLong ? Theme.tr("The name is too long (up to 256 characters)") : ""
                color: Theme.error
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
            }
            AppButton {
                variant: "ghost"
                text: Theme.tr("Cancel")
                onClicked: root.reject()
            }
            AppButton {
                objectName: "save"
                text: Theme.tr("Save")
                enabledState: root.valid
                onClicked: root.save()
            }
        }
    }
}
