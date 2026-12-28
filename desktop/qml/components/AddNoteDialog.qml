import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form

// Adds a quote or a highlight. Accepted only once it is saved.
Dialog {
    id: dialog

    property int bookId: -1
    property string kind: "quotes"
    // Why the last attempt to save failed, as a translation key.
    property string _failure: ""
    readonly property bool isQuote: kind === "quotes"
    readonly property string mainText: (isQuote ? longField.text : titleField.text).trim()
    readonly property string note: longField.text.trim()
    readonly property int page: Form.toNumber(pageField.text)

    function openFor(which) {
        kind = which;
        titleField.text = "";
        longField.text = "";
        pageField.text = "";
        _failure = "";
        open();
    }

    function save() {
        _failure = isQuote ? bookController.addQuote(bookId, mainText, page)
                           : bookController.addHighlight(bookId, mainText, page, note);
        if (_failure === "")
            accept();
    }

    modal: true
    anchors.centerIn: Overlay.overlay
    width: 480
    padding: Theme.spacingXL
    standardButtons: Dialog.NoButton
    header: null
    footer: null
    onOpened: isQuote ? longField.forceActiveFocus() : titleField.forceActiveFocus()

    background: Panel { elevated: true }

    contentItem: ColumnLayout {
        spacing: 12

        Text {
            text: dialog.isQuote ? Theme.tr("Add Quote") : Theme.tr("Add Highlight")
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeTitle
            font.bold: true
        }

        FormField {
            visible: !dialog.isQuote
            label: Theme.tr("Title") + " *"
            FormInput { id: titleField; objectName: "entryTitle"; limit: 256 }
        }
        FormField {
            label: dialog.isQuote ? Theme.tr("Quote text") + " *" : Theme.tr("Note")

            Basic.TextArea {
                id: longField
                objectName: "entryText"
                Layout.fillWidth: true
                Layout.minimumHeight: 100
                padding: 10
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                font.family: Qt.application.font.family
                font.pixelSize: Theme.fontSizeMedium
                color: Theme.textOnSurface
                background: Rectangle {
                    radius: Theme.radiusControl
                    color: Theme.hover
                    border.width: 1
                    border.color: longField.activeFocus ? Theme.primary : Theme.divider
                }
            }
        }
        FormField {
            label: Theme.tr("Page")
            FormInput {
                id: pageField
                objectName: "entryPage"
                validator: IntValidator { bottom: 0; top: 99999 }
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
                text: titleField.tooLong ? Theme.tr("The highlight title is too long (up to 256 characters)")
                    : dialog._failure !== "" ? Theme.tr(dialog._failure) : ""
                color: Theme.error
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
            }
            AppButton {
                variant: "ghost"
                text: Theme.tr("Cancel")
                onClicked: dialog.reject()
            }
            AppButton {
                objectName: "entrySave"
                text: Theme.tr("Add")
                enabledState: dialog.mainText !== "" && !titleField.tooLong
                onClicked: dialog.save()
            }
        }
    }
}
