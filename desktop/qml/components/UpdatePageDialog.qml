import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BookWorm
import "../logic/readingprogress.js" as Progress

// "I am on page …" — the one thing done to a book every day.
//
// Opens with the number selected, so typing replaces it and Enter saves. A plain
// text field rather than a SpinBox: an editable SpinBox does not report what is
// being typed until it loses focus, which left the preview a step behind.
Dialog {
    id: dialog

    property string bookTitle: ""
    property int pageCount: 0
    property int currentPage: 0

    signal pageSaved(int page)
    signal finishRequested()

    readonly property var _preview: Progress.preview(currentPage, pageField.text, pageCount)
    readonly property bool _canSave: _preview.kind !== "empty" && _preview.kind !== "over"
    readonly property bool _atEnd: _preview.kind === "finish"

    function openFor(title, page, total) {
        bookTitle = title;
        currentPage = page;
        pageCount = total;
        pageField.text = String(page);
        open();
    }

    function _save() {
        if (!_canSave)
            return;
        var page = _preview.page;
        close();
        pageSaved(page);
    }

    // A page typed short of the end is saved first: finishing records only the
    // rest of the way, and nothing at all when the book has no page count.
    function _finish() {
        var preview = _preview;
        var typed = _canSave && !_atEnd && preview.page !== currentPage;
        close();
        if (typed)
            pageSaved(preview.page);
        finishRequested();
    }

    modal: true
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 380
    padding: Theme.spacingXL
    title: ""
    header: null
    Material.accent: Theme.primary

    onOpened: {
        pageField.forceActiveFocus();
        pageField.selectAll();
    }

    background: Rectangle {
        radius: Theme.radiusCard
        color: Theme.surface
        border.width: 1
        border.color: Theme.divider
    }

    contentItem: ColumnLayout {
        spacing: Theme.spacingLarge

        Text {
            Layout.fillWidth: true
            text: dialog.bookTitle
            textFormat: Text.PlainText
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeLarge
            font.bold: true
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMedium

            Text {
                text: Theme.tr("I am on page")
                color: Theme.textOnSurface
                font.pixelSize: Theme.fontSizeMedium
            }

            TextField {
                id: pageField
                objectName: "pageField"
                Layout.preferredWidth: 96
                horizontalAlignment: TextInput.AlignHCenter
                font.pixelSize: Theme.fontSizeLarge
                font.bold: true
                color: Theme.textOnSurface
                selectByMouse: true
                maximumLength: 5
                inputMethodHints: Qt.ImhDigitsOnly
                validator: RegularExpressionValidator { regularExpression: /\d*/ }
                Accessible.name: Theme.tr("Current page")
                onAccepted: dialog._atEnd ? dialog._finish() : dialog._save()
            }

            Text {
                visible: dialog.pageCount > 0
                text: Theme.tr("of %1").arg(dialog.pageCount)
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
            }

            Item { Layout.fillWidth: true }
        }

        RowLayout {
            spacing: Theme.spacingMedium

            Repeater {
                model: [10, 25, 50]
                AppButton {
                    required property int modelData
                    objectName: "step" + modelData
                    text: "+" + modelData
                    variant: "outline"
                    onClicked: {
                        pageField.text = String(Progress.step(dialog.currentPage, pageField.text,
                                                              modelData, dialog.pageCount));
                        pageField.forceActiveFocus();
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMedium

            Rectangle {
                Layout.fillWidth: true
                visible: dialog.pageCount > 0
                implicitHeight: 6
                radius: 3
                color: Theme.surfaceVariant

                Rectangle {
                    width: parent.width * Math.max(dialog._preview.percent, 0) / 100
                    height: parent.height
                    radius: 3
                    color: dialog._preview.kind === "over" ? Theme.error : Theme.statusReading
                    Behavior on width { NumberAnimation { duration: Theme.durationFast } }
                }
            }

            Text {
                objectName: "previewLabel"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSizeSmall
                color: dialog._preview.kind === "over" ? Theme.priority
                     : dialog._preview.delta > 0 ? Theme.statusReading : Theme.textSecondary
                text: {
                    var p = dialog._preview;
                    var change;
                    switch (p.kind) {
                        case "empty":   return Theme.tr("Enter a page number");
                        case "over":    return Theme.tr("This book has %1").arg(Theme.pages(dialog.pageCount));
                        case "same":    change = Theme.tr("no change"); break;
                        case "back":    change = Theme.tr("correction: %1").arg("\u2212" + Theme.pages(-p.delta)); break;
                        default:        change = p.delta > 0 ? "+" + Theme.pages(p.delta) : Theme.tr("no change");
                    }
                    return p.percent >= 0 ? p.percent + "%  ·  " + change : change;
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spacingMedium
            spacing: Theme.spacingMedium

            AppButton {
                objectName: "finishButton"
                variant: dialog._atEnd ? "primary" : "ghost"
                text: Theme.tr("Finished it…")
                onClicked: dialog._finish()
            }

            Item { Layout.fillWidth: true }

            AppButton {
                variant: "outline"
                text: Theme.tr("Cancel")
                onClicked: dialog.close()
            }
            AppButton {
                objectName: "saveButton"
                variant: dialog._atEnd ? "outline" : "primary"
                enabledState: dialog._canSave
                text: Theme.tr("Save")
                onClicked: dialog._save()
            }
        }
    }
}
