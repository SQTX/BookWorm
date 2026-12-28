import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BookWorm
import "../logic/booklookup.js" as Lookup

// Search field over the open catalogues: asks them one after another and offers
// the editions of the first one that has any.
ColumnLayout {
    id: root

    property alias text: field.text
    // Editions in this language are listed first.
    property string language: Theme.language === "pl" ? "Polish" : "English"
    readonly property bool busy: _pending >= 0
    property string message: ""

    signal chosen(var edition)

    property var _results: []
    property int _pending: -1
    // Tells a reply to the current search from one that arrives too late.
    property int _search: 0

    spacing: Theme.spacingMedium

    function search() {
        _stop();
        _results = [];
        message = "";
        var query = Lookup.parseQuery(field.text);
        if (query.kind === "badIsbn")
            message = Theme.tr("This ISBN has a typo");
        else if (query.kind !== "empty")
            _ask(query, Lookup.requests(query), 0, 0);
    }

    function reset(text) {
        _stop();
        _results = [];
        message = "";
        field.text = text || "";
    }

    function _stop() {
        ++_search;
        if (_pending >= 0)
            catalog.cancel(_pending);
        _pending = -1;
    }

    function _ask(query, list, index, failed) {
        if (index === list.length) {
            _pending = -1;
            message = failed === list.length ? Theme.tr("No connection to the catalogues")
                : failed > 0 ? Theme.tr("Not every catalogue answered. Try again later.")
                : Theme.tr("Nothing found. Check the spelling, including Polish letters.");
            return;
        }
        var search = _search;
        _pending = catalog.get(list[index].url, function (ok, body) {
            if (search !== root._search)
                return;
            var isbn = query.kind === "isbn" ? query.isbn13 : "";
            var editions = ok ? Lookup.parse(list[index].source, body, isbn) : null;
            if (editions && editions.length)
                root._offer(query, editions);
            else
                root._ask(query, list, index + 1, editions ? failed : failed + 1);
        });
    }

    function _offer(query, editions) {
        _pending = -1;
        // A number names one edition; a title may only look like the right one.
        if (query.kind === "isbn" && editions.length === 1)
            chosen(editions[0]);
        else
            _results = Lookup.order(editions, language);
    }

    function _choose(edition) {
        _results = [];
        chosen(edition);
    }

    Component.onDestruction: if (_pending >= 0) catalog.cancel(_pending)

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        FormInput {
            id: field
            objectName: "lookupText"
            placeholderText: Theme.tr("ISBN, or title, author")
            rightPadding: root.busy ? Theme.controlHeight : 10
            // Handled here so that Enter does not also press the dialog's button.
            Keys.onReturnPressed: root.search()
            Keys.onEnterPressed: root.search()

            BusyIndicator {
                anchors.right: parent.right
                anchors.rightMargin: Theme.spacingMedium
                anchors.verticalCenter: parent.verticalCenter
                width: 24
                height: 24
                padding: 0
                running: root.busy
                visible: running
                Material.accent: Theme.primary
            }
        }

        AppButton {
            objectName: "lookupSearch"
            visible: !root.busy
            Layout.preferredWidth: 110
            Layout.preferredHeight: Theme.controlHeight
            variant: "outline"
            text: Theme.tr("Search")
            onClicked: root.search()
        }
        AppButton {
            objectName: "lookupCancel"
            visible: root.busy
            Layout.preferredWidth: 110
            Layout.preferredHeight: Theme.controlHeight
            variant: "outline"
            text: Theme.tr("Cancel")
            onClicked: root._stop()
        }
    }

    Text {
        objectName: "lookupMessage"
        Layout.fillWidth: true
        visible: root.message !== ""
        text: root.message
        wrapMode: Text.WordWrap
        color: Theme.textSecondary
        font.pixelSize: Theme.fontSizeSmall
    }

    // Holds the scroll bar, which must stand beside the rows and not over them.
    Item {
        id: results
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(list.contentHeight, 220)
        visible: list.count > 0

        ListView {
            id: list
            objectName: "lookupResults"
            readonly property bool scrolls: contentHeight > height

            anchors.fill: parent
            anchors.rightMargin: scrolls ? 16 : 0
            model: root._results
            spacing: Theme.spacingSmall
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            // A list that fits leaves the wheel to the form around it.
            interactive: scrolls

            ScrollBar.vertical: PageScrollBar { page: results; flickable: list }
            WheelScroll { enabled: list.scrolls }

            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property string heading: [modelData.title, modelData.author]
                    .filter(part => part !== "").join(" \u00B7 ")
                readonly property string details: [
                    modelData.publisher,
                    modelData.year ? String(modelData.year) : "",
                    modelData.pages ? Theme.pages(modelData.pages) : "",
                    modelData.language ? Theme.tr(modelData.language) : ""
                ].filter(part => part !== "").join(" \u00B7 ")

                width: list.width
                height: 48
                radius: Theme.radiusControl
                color: mouse.containsMouse ? Theme.surfaceVariant : Theme.hover
                border.width: 1
                border.color: mouse.containsMouse ? Theme.primary : Theme.outline

                Accessible.role: Accessible.Button
                Accessible.name: heading + ", " + details
                Accessible.onPressAction: root._choose(modelData)

                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: Theme.spacingXS

                    Text {
                        objectName: "editionTitle"
                        width: parent.width
                        text: row.heading
                        textFormat: Text.PlainText
                        maximumLineCount: 1
                        elide: Text.ElideRight
                        color: Theme.textOnSurface
                        font.pixelSize: Theme.fontSizeMedium
                    }
                    Text {
                        objectName: "editionDetails"
                        width: parent.width
                        visible: text !== ""
                        text: row.details
                        textFormat: Text.PlainText
                        maximumLineCount: 1
                        elide: Text.ElideRight
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSizeSmall
                    }
                }

                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root._choose(row.modelData)
                }
            }
        }
    }
}
