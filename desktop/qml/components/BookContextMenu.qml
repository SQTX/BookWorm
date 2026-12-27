import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BookWorm
import "../logic/readingprogress.js" as Progress

// The right-click menu of a book card.
//
// Opens with the book it is about, because with a full grid behind it nothing
// else says which card was clicked. Below that: what this book's status makes
// likely, then what applies to any book, then deletion on its own.
//
// Emits what was chosen and touches neither the database nor the controllers.
Menu {
    id: menu

    property string bookTitle: ""
    property string status: ""
    property int pageCount: 0
    property int currentPage: 0
    property int rating: 0
    property bool isPriority: false
    property bool onLoan: false

    signal startReadingRequested()
    signal updatePageRequested()
    signal markAsReadRequested()
    signal priorityToggled()
    signal loanRequested()
    signal returnRequested()
    signal editRequested()
    signal deleteRequested()

    readonly property bool _reading: status === "reading"
    readonly property bool _planned: status === "planned"
    readonly property int _percent: Progress.percent(currentPage, pageCount)

    // The classic theme's error colour is a dark red that all but disappears
    // against its own surface when used for text.
    readonly property color _destructive: Theme.currentTheme === "classic"
                                          ? Qt.lighter(Theme.error, 1.6) : Theme.error

    readonly property string _summary: {
        if (_reading) {
            if (pageCount <= 0)
                return Theme.tr("page %1").arg(currentPage);
            return Theme.tr("page %1 of %2").arg(currentPage).arg(pageCount) + "  ·  " + _percent + "%";
        }
        if (status === "read" && rating > 0)
            return "\u2605".repeat(rating) + "\u2606".repeat(6 - rating);
        if (status === "read")
            return Theme.statusLabel(status) + "  ·  " + Theme.tr("Not rated");
        if (pageCount > 0)
            return Theme.statusLabel(status) + "  ·  " + Theme.pages(pageCount);
        return Theme.statusLabel(status);
    }

    width: 280
    // Near the bottom or right edge the menu shifts to stay whole.
    margins: Theme.spacingMedium
    topPadding: 0
    bottomPadding: Theme.spacingSmall

    background: Rectangle {
        radius: Theme.radiusMedium
        color: Theme.surface
        border.width: 1
        border.color: Theme.divider
    }

    component Entry: MenuItem {
        id: entry

        property bool shown: true
        property bool emphasised: false
        property string iconName: ""
        property color tint: Theme.textSecondary

        visible: shown
        height: shown ? 40 : 0
        font.pixelSize: Theme.fontSizeMedium
        // The Material style gives menu items its own medium-weight face, which
        // reads as bold and leaves the emphasised entry nothing to stand out by.
        font.family: Qt.application.font.family
        font.weight: emphasised ? Font.DemiBold : Font.Normal
        icon.source: "qrc:/qt/qml/BookWorm/src/img/icons/" + iconName + ".svg"
        icon.color: tint
        icon.width: 18
        icon.height: 18
        Material.foreground: Theme.textOnSurface

        background: Rectangle {
            x: Theme.spacingSmall
            width: entry.width - 2 * Theme.spacingSmall
            height: entry.height
            radius: Theme.radiusSmall
            color: {
                if (entry.down)
                    return Theme.pressed;
                if (entry.emphasised)
                    return Qt.alpha(entry.tint, entry.highlighted ? 0.32 : 0.18);
                return entry.highlighted ? Theme.hover : "transparent";
            }
        }
    }

    component Divider: MenuSeparator {
        property bool shown: true
        visible: shown
        height: shown ? implicitHeight : 0
        topPadding: Theme.spacingSmall
        bottomPadding: Theme.spacingSmall
        contentItem: Rectangle { implicitHeight: 1; color: Theme.divider }
    }

    Item {
        objectName: "header"
        implicitHeight: headerColumn.implicitHeight + 2 * Theme.cardPadding

        ColumnLayout {
            id: headerColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.cardPadding
            anchors.leftMargin: Theme.spacingLarge
            anchors.rightMargin: Theme.spacingLarge
            spacing: Theme.spacingSmall

            Text {
                Layout.fillWidth: true
                text: menu.bookTitle
                textFormat: Text.PlainText
                color: Theme.textOnSurface
                font.pixelSize: Theme.fontSizeMedium
                font.bold: true
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Text {
                objectName: "summary"
                Layout.fillWidth: true
                text: menu._summary
                // The planned and abandoned colours are too faint for small text
                // on the light theme.
                color: menu._reading || menu.status === "read"
                       ? Theme.statusColor(menu.status) : Theme.textSecondary
                font.pixelSize: Theme.fontSizeSmall
                elide: Text.ElideRight
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spacingXS
                visible: menu._reading && menu.pageCount > 0
                implicitHeight: 4
                radius: 2
                color: Theme.surfaceVariant

                Rectangle {
                    width: parent.width * Math.max(menu._percent, 0) / 100
                    height: parent.height
                    radius: 2
                    color: Theme.statusReading
                }
            }
        }
    }

    Divider {}

    Entry {
        objectName: "startReading"
        shown: menu._planned
        emphasised: true
        text: Theme.tr("Start Reading")
        iconName: "status-reading"
        tint: Theme.statusReading
        onTriggered: menu.startReadingRequested()
    }
    Entry {
        objectName: "updatePage"
        shown: menu._reading
        emphasised: true
        text: Theme.tr("Update page…")
        iconName: "status-reading"
        tint: Theme.statusReading
        onTriggered: menu.updatePageRequested()
    }
    Entry {
        objectName: "markAsRead"
        shown: menu._reading
        text: Theme.tr("Mark as Read") + "…"
        iconName: "status-read"
        tint: Theme.statusRead
        onTriggered: menu.markAsReadRequested()
    }

    Divider { shown: menu._planned || menu._reading }

    Entry {
        objectName: "priority"
        text: menu.isPriority ? Theme.tr("Remove Priority") : Theme.tr("Set Priority")
        iconName: menu.isPriority ? "star-empty" : "star-full"
        tint: Theme.priority
        onTriggered: menu.priorityToggled()
    }
    Entry {
        objectName: "loan"
        text: menu.onLoan ? Theme.tr("Mark as returned") : Theme.tr("Lend or borrow…")
        iconName: "lending"
        onTriggered: menu.onLoan ? menu.returnRequested() : menu.loanRequested()
    }
    Entry {
        objectName: "edit"
        text: Theme.tr("Edit") + "…"
        iconName: "edit"
        onTriggered: menu.editRequested()
    }

    Divider {}

    Entry {
        objectName: "delete"
        text: Theme.tr("Delete") + "…"
        iconName: "delete"
        tint: menu._destructive
        Material.foreground: menu._destructive
        onTriggered: menu.deleteRequested()
    }
}
