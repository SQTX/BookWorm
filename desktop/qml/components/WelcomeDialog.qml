import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BookWorm

// The first start: a new library, or the one in a backup. It stays until one of
// the two has worked, so it has no way out of its own. Main.qml does the work.
Dialog {
    id: root

    // While an archive is read or loaded.
    property bool busy: false
    // Why the last attempt failed, already translated.
    property string problem: ""
    // The archive to ask about; no name means that there is none.
    property string archiveName: ""
    property int archiveBooks: 0

    readonly property bool _asking: archiveName !== ""

    signal newLibrary()
    signal loadBackup()
    signal backupAccepted()

    function ask(name, books) {
        problem = "";
        archiveBooks = books;
        archiveName = name;
    }

    modal: true
    focus: true   // Keys must not reach the page behind it.
    anchors.centerIn: Overlay.overlay
    width: 560
    padding: Theme.spacingXXL
    topPadding: Theme.spacingXXL   // The style has one of its own without a title.
    standardButtons: Dialog.NoButton
    closePolicy: Popup.NoAutoClose
    header: null
    footer: null

    background: Panel {
        radius: Theme.radiusLarge
        elevated: true
    }

    component Choice: AppButton {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.preferredHeight: 48
        variant: "outline"
        enabledState: !root.busy
    }

    contentItem: ColumnLayout {
        spacing: Theme.spacingXL

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingLarge

            Image {
                Layout.alignment: Qt.AlignHCenter
                source: "qrc:/qt/qml/BookWorm/src/img/png/main_icon_radius.png"
                sourceSize: Qt.size(144, 144)
                Layout.preferredWidth: 72
                Layout.preferredHeight: 72
            }
            Text {
                objectName: "title"
                Layout.fillWidth: true
                text: root._asking ? Theme.tr("Load this backup?") : Theme.tr("Welcome to BookWorm")
                color: Theme.textOnSurface
                font.pixelSize: Theme.fontSizeTitle
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall
            visible: root._asking

            Text {
                objectName: "archiveName"
                Layout.fillWidth: true
                text: root.archiveName
                textFormat: Text.PlainText
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
            Text {
                objectName: "archiveBooks"
                Layout.fillWidth: true
                text: Theme.tr("Contents: %1").arg(Theme.books(root.archiveBooks))
                color: Theme.textOnSurface
                font.pixelSize: Theme.fontSizeMedium
                horizontalAlignment: Text.AlignHCenter
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingLarge
            uniformCellSizes: true
            visible: !root._asking

            Choice {
                objectName: "newLibrary"
                text: Theme.tr("Start a new library")
                iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/add-book.svg"
                onClicked: root.newLibrary()
            }
            Choice {
                objectName: "loadBackup"
                text: Theme.tr("Load from a backup…")
                iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/inport.svg"
                onClicked: root.loadBackup()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingLarge
            uniformCellSizes: true
            visible: root._asking

            Choice {
                objectName: "cancel"
                text: Theme.tr("Cancel")
                onClicked: root.archiveName = ""
            }
            Choice {
                objectName: "accept"
                variant: "primary"
                text: Theme.tr("Load")
                onClicked: root.backupAccepted()
            }
        }

        Text {
            objectName: "problem"
            Layout.fillWidth: true
            visible: text !== ""
            text: root.busy ? Theme.tr("One moment…") : root.problem
            textFormat: Text.PlainText
            color: root.busy ? Theme.textSecondary : Theme.error
            font.pixelSize: Theme.fontSizeMedium
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }

        Text {
            objectName: "hint"
            Layout.fillWidth: true
            visible: !root._asking
            text: Theme.tr("Coming from version 1.9 or earlier? Make a backup there first (Settings → Backup), then load it here.")
            color: Theme.textSecondary
            font.pixelSize: Theme.fontSizeSmall
            lineHeight: 1.3
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }
    }
}
