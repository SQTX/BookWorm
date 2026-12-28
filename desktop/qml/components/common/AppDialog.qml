import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BookWorm

// A question or a message: title, text and the buttons, on one surface.
//
// Not the header and the button box of the style: those bring a background and
// corners of their own, and buttons in the language of the system. Every button
// says what it does, and none has the focus, so Return never presses one.
Dialog {
    id: root

    property string text: ""
    property string acceptText: ""
    // Empty for a message, which only has to be read.
    property string cancelText: Theme.tr("Cancel")
    // A second way to go on, between the two.
    property string otherText: ""
    property bool destructive: false
    property bool acceptEnabled: true
    // Off where the answer may be refused: confirmed() then does the work, and
    // closes the window itself.
    property bool closesOnConfirm: true

    // What else the window holds, below the text.
    default property alias body: bodyColumn.data

    // The buttons can still be pressed while the window fades out: the second half
    // of a double click would delete or save once more.
    property bool _closing: false
    onAboutToShow: _closing = false
    onAboutToHide: _closing = true

    signal confirmed()
    signal otherChosen()

    modal: true
    focus: true   // Keys must not reach the page behind it.
    anchors.centerIn: Overlay.overlay
    width: 400
    padding: Theme.spacingXL
    topPadding: Theme.spacingXL   // The style has one of its own.
    standardButtons: Dialog.NoButton
    header: null
    footer: null

    Material.theme: Theme.isDark ? Material.Dark : Material.Light
    Material.accent: Theme.primary

    background: Panel { elevated: true }

    contentItem: ColumnLayout {
        spacing: Theme.spacingLarge

        Text {
            objectName: "dialogTitle"
            Layout.fillWidth: true
            text: root.title
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeTitle
            font.bold: true
            wrapMode: Text.Wrap
        }

        Text {
            objectName: "dialogText"
            Layout.fillWidth: true
            visible: text !== ""
            text: root.text
            textFormat: Text.PlainText
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeMedium
            wrapMode: Text.Wrap
            // A title may have 500 characters, and the buttons need their place.
            maximumLineCount: 6
            elide: Text.ElideRight
        }

        ColumnLayout {
            id: bodyColumn
            Layout.fillWidth: true
            visible: children.length > 0
            spacing: Theme.spacingMedium
        }

        // Side by side they share the width; one alone keeps its own.
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.fillWidth: root.cancelText !== ""
            Layout.topMargin: Theme.spacingSmall
            spacing: Theme.spacingMedium
            uniformCellSizes: true

            AppButton {
                objectName: "dialogCancel"
                Layout.fillWidth: true
                visible: root.cancelText !== ""
                variant: "outline"
                text: root.cancelText
                onClicked: if (!root._closing) root.reject()
            }
            AppButton {
                objectName: "dialogOther"
                Layout.fillWidth: true
                visible: root.otherText !== ""
                variant: "outline"
                text: root.otherText
                onClicked: if (!root._closing) root.otherChosen()
            }
            AppButton {
                objectName: "dialogAccept"
                Layout.fillWidth: true
                Layout.minimumWidth: 96
                variant: root.destructive ? "danger" : "primary"
                enabledState: root.acceptEnabled
                text: root.acceptText
                onClicked: {
                    if (root._closing)
                        return;
                    root.confirmed();
                    if (root.closesOnConfirm)
                        root.accept();
                }
            }
        }
    }
}
