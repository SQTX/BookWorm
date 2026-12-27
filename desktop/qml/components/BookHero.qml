import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form
import "../logic/readingprogress.js" as Progress

// The top of the book page: cover, what the book is, how far along it is and
// what can be done with it next.
Panel {
    id: root

    property var book: ({})
    property var openLoan: ({})

    signal startRequested()
    signal updatePageRequested()
    signal finishRequested()
    signal loanRequested()
    signal returnRequested()

    readonly property string status: book.status || "planned"
    readonly property bool onLoan: openLoan.id !== undefined
    readonly property string coverSource: book.coverImagePath ? "file://" + book.coverImagePath : ""
    readonly property int percent: Progress.percent(book.currentPage || 0, book.pageCount || 0)

    implicitHeight: 300 + 2 * Theme.spacingLarge

    // The cover again, blurred, so each book gives the page its own colour.
    Item {
        id: backdrop
        anchors.fill: parent
        anchors.margins: 1
        visible: false
        layer.enabled: true

        Image {
            anchors.fill: parent
            source: root.coverSource
            sourceSize.width: 200
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
    }
    Rectangle {
        id: backdropMask
        anchors.fill: backdrop
        radius: root.radius
        visible: false
        layer.enabled: true
    }
    MultiEffect {
        anchors.fill: backdrop
        source: backdrop
        visible: root.coverSource !== ""
        opacity: 0.22
        blurEnabled: true
        blur: 1
        blurMax: 64
        autoPaddingEnabled: false
        maskEnabled: true
        maskSource: backdropMask
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacingLarge
        spacing: Theme.spacingXL

        Rectangle {
            Layout.preferredWidth: 200
            Layout.preferredHeight: 300
            radius: Theme.radiusMedium
            color: Theme.surfaceVariant

            Image {
                id: cover
                anchors.fill: parent
                source: root.coverSource
                sourceSize.height: 600
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                visible: status === Image.Ready
            }
            Text {
                anchors.fill: parent
                anchors.margins: Theme.spacingLarge
                visible: !cover.visible
                text: root.book.title || ""
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeLarge
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                elide: Text.ElideRight
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingMedium

            Flow {
                Layout.fillWidth: true
                spacing: 6

                Chip {
                    interactive: false
                    selected: true
                    text: Theme.statusLabel(root.status)
                    accent: Theme.statusColor(root.status)
                    selectedText: root.status === "abandoned" ? "#FFFFFF" : "#1A1A1A"
                }
                Chip {
                    visible: root.book.isPriority || false
                    interactive: false
                    selected: true
                    text: Theme.tr("Priority")
                    accent: Theme.priority
                    selectedText: "#1A1A1A"
                }
                Chip {
                    visible: root.onLoan
                    interactive: false
                    text: root.onLoan
                          ? (root.openLoan.direction === "lent" ? Theme.tr("With") : Theme.tr("Borrowed from"))
                            + " " + root.openLoan.counterparty
                          : ""
                }
            }

            Text {
                Layout.fillWidth: true
                text: root.book.title || ""
                color: Theme.textOnSurface
                font.pixelSize: Theme.fontSizeHeader
                font.bold: true
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: root.book.author || ""
                color: Theme.textOnSurface
                opacity: 0.8
                font.pixelSize: Theme.fontSizeLarge
                elide: Text.ElideRight
            }

            Flow {
                Layout.fillWidth: true
                Layout.maximumHeight: 2 * Theme.chipHeight + 6
                clip: true
                spacing: 6

                Repeater {
                    model: Form.split((root.book.genre || "") + "," + (root.book.tags || ""))

                    Chip {
                        required property string modelData
                        interactive: false
                        text: modelData
                    }
                }
            }

            Item { Layout.fillHeight: true }

            // How far along
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.status === "reading" && root.percent >= 0
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: (root.book.currentPage || 0) + " / " + Theme.pages(root.book.pageCount || 0)
                        color: Theme.textOnSurface
                        font.pixelSize: Theme.fontSizeMedium
                    }
                    Text {
                        text: root.percent + "%"
                        color: Theme.textOnSurface
                        font.pixelSize: Theme.fontSizeLarge
                        font.bold: true
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 10
                    radius: 5
                    color: Theme.pressed

                    Rectangle {
                        width: parent.width * Math.max(0, root.percent) / 100
                        height: parent.height
                        radius: 5
                        color: Theme.statusReading
                    }
                }
            }

            // What it was worth
            Row {
                visible: root.status === "read"
                spacing: 4

                Repeater {
                    model: 6

                    Text {
                        required property int index
                        readonly property bool filled: index < (root.book.rating || 0)
                        text: filled ? "\u2605" : "\u2606"
                        color: filled ? Theme.statusPlanned : Theme.textSecondary
                        font.pixelSize: 28
                    }
                }
                Text {
                    readonly property var names: ["Not rated", "Bad", "Weak", "Average", "Good", "Very good", "Excellent"]
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: Theme.spacingMedium
                    text: Theme.tr(names[root.book.rating || 0])
                    color: Theme.textOnSurface
                    font.pixelSize: Theme.fontSizeMedium
                }
            }

            RowLayout {
                Layout.topMargin: Theme.spacingSmall
                spacing: Theme.spacingMedium

                AppButton {
                    objectName: "start"
                    visible: root.status === "planned" || root.status === "abandoned"
                    text: Theme.tr("Start Reading")
                    onClicked: root.startRequested()
                }
                AppButton {
                    objectName: "updatePage"
                    visible: root.status === "reading"
                    text: Theme.tr("Update page…")
                    onClicked: root.updatePageRequested()
                }
                AppButton {
                    objectName: "finish"
                    visible: root.status === "reading"
                    variant: "outline"
                    text: Theme.tr("Mark as Read") + "…"
                    onClicked: root.finishRequested()
                }
                AppButton {
                    variant: "outline"
                    text: root.onLoan ? Theme.tr("Mark as returned") : Theme.tr("Lend or borrow…")
                    onClicked: root.onLoan ? root.returnRequested() : root.loanRequested()
                }
            }
        }
    }
}
