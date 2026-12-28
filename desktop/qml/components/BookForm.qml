import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import QtQuick.Dialogs
import BookWorm
import "../logic/bookform.js" as Form
import "../logic/booklookup.js" as Lookup

// Saves the book itself and stays open when that fails; `accepted` means it is saved.
Dialog {
    id: formDialog

    property string mode: "add"
    property var editData: null
    property var bookData: ({})

    // Choices made by clicking; everything typed lives in its field.
    property string coverPath: ""
    property string status: "planned"
    property int rating: 0

    // Why the last attempt to save failed, as a translation key.
    property string _failure: ""

    readonly property bool isRead: status === "read"
    readonly property bool isReading: status === "reading"

    // The edition taken from a catalogue, and what it changed: { field: { was, now } }.
    property var _edition: null
    property var _filled: ({})
    // A downloaded cover belongs to nobody until the book is saved.
    property string _downloadedCover: ""
    property string _coverSource: ""
    property int _coverRequest: -1
    property bool _languagePicked: false

    // Why the form cannot be saved yet; empty when it can.
    readonly property string problem: {
        if (titleField.text.trim() === "") return Theme.tr("Title is required");
        if (authorField.text.trim() === "") return Theme.tr("Author is required");
        if (!startedField.valid || !finishedField.valid) return Theme.tr("Write dates as DD-MM-YYYY");
        if (titleField.tooLong) return Theme.tr("The title is too long (up to 512 characters)");
        if (authorField.tooLong) return Theme.tr("The author is too long (up to 512 characters)");
        if (seriesField.tooLong) return Theme.tr("The series name is too long (up to 256 characters)");
        if (publisherField.tooLong) return Theme.tr("The publisher is too long (up to 256 characters)");
        if (isbnField.tooLong) return Theme.tr("The ISBN is too long (up to 20 characters)");
        if (Form.isLonger(genrePicker.selected.join(", "), 128))
            return Theme.tr("The genres are too long (up to 128 characters together)");
        return "";
    }

    title: ""
    modal: true
    closePolicy: Dialog.NoAutoClose
    standardButtons: Dialog.NoButton
    width: Math.min(620, parent.width - 48)
    height: Math.min(780, parent.height - 48)

    anchors.centerIn: parent

    // Was pinned to Material.Dark, so the form stayed dark while the rest of the
    // app was in the light theme — text fields and combo popups came out with the
    // wrong contrast.
    Material.theme: Theme.isDark ? Material.Dark : Material.Light
    Material.accent: Theme.primary

    header: Item {}
    padding: 0

    background: Panel {
        radius: Theme.radiusLarge
        elevated: true
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationMedium }
            NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: Theme.durationMedium; easing.type: Theme.easeOut }
        }
    }
    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast }
            NumberAnimation { property: "scale"; from: 1; to: 0.98; duration: Theme.durationFast }
        }
    }

    // Only a finished book has a rating.
    onIsReadChanged: if (!isRead) rating = 0

    // Before the opening animation, or the previous book shows through it.
    onAboutToShow: {
        var book = (mode === "edit" && editData) ? editData : {};

        doubleClick.stop();
        _dropCover();
        _edition = null;
        _filled = {};
        _languagePicked = false;
        // One author is enough, and a comma would be read as part of the title.
        lookupBar.reset([book.title, (book.author || "").split(",")[0].trim()]
            .filter(part => part).join(", "));

        genrePicker.suggestions = Form.split(bookController.getDefaultGenres().join(","));

        titleField.text       = book.title || "";
        authorField.text      = book.author || "";
        coverPath             = book.coverImagePath || "";
        typeSelect.value      = book.itemType || "book";
        formatSelect.value    = book.audioMode || "none";
        technicalCheck.checked = book.isNonFiction || false;
        priorityCheck.checked = book.isPriority || false;
        status                = book.status || "planned";
        rating                = book.rating || 0;
        currentPageField.text = book.currentPage || "";
        pagesField.text       = book.pageCount || "";
        startedField.text     = Form.toDisplay(book.startDate);
        finishedField.text    = Form.toDisplay(book.endDate);
        genrePicker.selected  = Form.split(book.genre);
        seriesField.text      = book.series || "";
        languageSelect.value  = book.language || (Theme.language === "pl" ? "Polish" : "English");
        yearField.text        = book.publicationYear || "";
        publisherField.text   = book.publisher || "";
        isbnField.text        = book.isbn || "";
        notesField.text       = book.notes || "";

        _failure = "";
        scroller.contentY = 0;
    }
    onOpened: if (mode === "add") titleField.forceActiveFocus()
    // Saving closes the form as well; from here on the cover is the book's.
    onAccepted: _downloadedCover = ""
    onClosed: {
        _dropCover();
        lookupBar.reset("");
    }
    Component.onDestruction: _dropCover()

    // Starts from the book as it was, so what the form does not show (rereads,
    // tags, review…) is saved back unchanged.
    function collectData() {
        var original = (mode === "edit" && editData) ? editData : { id: -1, tags: "" };
        bookData = Object.assign({}, original, {
            title:           titleField.text,
            author:          authorField.text,
            coverImagePath:  coverPath,
            itemType:        typeSelect.value,
            audioMode:       formatSelect.value,
            isNonFiction:    technicalCheck.checked,
            isPriority:      priorityCheck.checked,
            status:          status,
            rating:          rating,
            currentPage:     Form.toNumber(currentPageField.text),
            pageCount:       Form.toNumber(pagesField.text),
            startDate:       Form.toIso(startedField.text),
            endDate:         Form.toIso(finishedField.text),
            genre:           genrePicker.selected.join(", "),
            series:          seriesField.text.trim(),
            language:        languageSelect.value,
            publicationYear: Form.toNumber(yearField.text),
            publisher:       publisherField.text,
            isbn:            isbnField.text,
            notes:           notesField.text
        });
    }

    // ── Filling in from a catalogue ──

    readonly property var _inputs: ({
        title: titleField, author: authorField, publisher: publisherField,
        publicationYear: yearField, pageCount: pagesField, isbn: isbnField
    })

    function _value(key) { return key === "language" ? languageSelect.value : _inputs[key].text; }
    function _setValue(key, value) {
        if (key === "language") {
            languageSelect.value = value;
        } else {
            _inputs[key].text = value;
            // A long name would otherwise show its end.
            _inputs[key].cursorPosition = 0;
        }
    }

    function _applyEdition(edition) {
        _takeBack();

        var current = {};
        Object.keys(_inputs).forEach(key => current[key] = _value(key));
        // The form proposes a language, which is not the user's choice.
        current.language = _languagePicked ? languageSelect.value
            : mode === "edit" && editData ? editData.language : "";

        var filled = {};
        var offered = Lookup.fill(current, edition);
        Object.keys(offered).forEach(key => {
            var was = _value(key);
            var now = String(offered[key]);
            if (now === was)
                return;
            _setValue(key, now);
            filled[key] = { was: was, now: now };
        });
        _filled = filled;
        _edition = edition;
        if (coverPath === "")
            _findCover(edition);
    }

    // Undoes the last edition, except where the user has changed something since.
    function _takeBack() {
        Object.keys(_filled).forEach(key => {
            if (_value(key) === _filled[key].now && !(key === "language" && _languagePicked))
                _setValue(key, _filled[key].was);
        });
        if (_downloadedCover !== "")
            coverPath = "";
        _dropCover();
        _filled = {};
        _edition = null;
    }

    function _findCover(edition) {
        var named = { source: edition.source, url: edition.coverUrl };
        if (edition.isbn === "") {
            _fetchCovers([named]);
        } else {
            _fetchCovers([{ source: "openlibrary", url: Lookup.openLibraryCover(edition.isbn) }, named],
                         edition.coverUrl === "" ? edition.isbn : "");
        }
    }

    // Tries the addresses in turn; then e-ISBN, when given a number to ask it about.
    function _fetchCovers(addresses, isbn) {
        var next = addresses.find(address => address.url !== "");
        if (next) {
            var rest = addresses.slice(addresses.indexOf(next) + 1);
            var id = catalog.fetchCover(next.url, path => {
                if (id !== _coverRequest || coverPath !== "") {
                    if (path !== "")
                        catalog.discardCover(path);
                } else if (path !== "") {
                    _coverRequest = -1;
                    _downloadedCover = path;
                    _coverSource = next.source;
                    coverPath = path;
                } else {
                    _fetchCovers(rest, isbn);
                }
            });
            _coverRequest = id;
        } else if (isbn) {
            var request = catalog.get(Lookup.coverRequest(isbn), (ok, body) => {
                if (request !== _coverRequest)
                    return;
                var editions = ok ? Lookup.parse("eisbn", body, isbn) : null;
                _fetchCovers((editions || []).map(e => ({ source: "eisbn", url: e.coverUrl })));
            });
            _coverRequest = request;
        } else {
            _coverRequest = -1;
        }
    }

    // Forgets a cover that is on its way or was downloaded and not saved.
    function _dropCover() {
        if (_coverRequest >= 0)
            catalog.cancel(_coverRequest);
        if (_downloadedCover !== "")
            catalog.discardCover(_downloadedCover);
        _coverRequest = -1;
        _downloadedCover = "";
        _coverSource = "";
    }

    // The user's own choice of cover; "" removes it.
    function setCover(path) {
        coverPath = path;
        _dropCover();
        if (Object.keys(_filled).length === 0)
            _edition = null;
    }

    readonly property string _summary: {
        if (!_edition)
            return "";
        var catalogues = { bn: "Biblioteka Narodowa", openlibrary: "Open Library", eisbn: "e-ISBN" };
        var labels = { title: "Title *", author: "Author *", publisher: "Publisher",
                       publicationYear: "Published Year", pageCount: "Pages", language: "Language" };
        var names = Object.keys(_filled).map(key => key === "isbn" ? "ISBN"
            : Theme.tr(labels[key]).replace(" *", "").toLowerCase());
        var parts = [];
        if (_coverSource === _edition.source)
            names.push(Theme.tr("cover"));
        if (names.length)
            parts.push(catalogues[_edition.source] + ": " + names.join(", "));
        if (_coverSource !== "" && _coverSource !== _edition.source)
            parts.push(catalogues[_coverSource] + ": " + Theme.tr("cover"));

        var notes = [];
        if (parts.length)
            notes.push(Theme.tr("Filled in from %1").arg(parts.join("; ")));
        // Saving does not wait for the cover, so it must show that one is coming.
        if (_coverRequest >= 0)
            notes.push(Theme.tr("Looking for a cover\u2026"));
        return notes.length ? notes.join(" \u00B7 ") : Theme.tr("The catalogue had nothing to add");
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ── Header ──
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 52

            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spacingXL
                anchors.verticalCenter: parent.verticalCenter
                text: mode === "add" ? Theme.tr("Add New Book") : Theme.tr("Edit Book")
                color: Theme.textOnSurface
                font.pixelSize: Theme.fontSizeTitle
                font.bold: true
            }

            ToolButton {
                anchors.right: parent.right
                anchors.rightMargin: Theme.spacingMedium
                anchors.verticalCenter: parent.verticalCenter
                text: "\u2715"
                font.pixelSize: 16
                Material.foreground: Theme.textSecondary
                onClicked: formDialog.reject()
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.divider }

        // ── Scrollable content ──
        Flickable {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: content.implicitHeight + Theme.spacingLarge * 2
            clip: true
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: PageScrollBar { flickable: scroller }
            WheelScroll {}

            ColumnLayout {
                id: content
                x: Theme.spacingXL
                y: Theme.spacingLarge
                width: parent.width - Theme.spacingXL * 2
                spacing: 12

                // Everything below sits on three equal columns.
                readonly property real columnWidth: (width - 2 * Theme.spacingLarge) / 3

                // ── Open catalogues ──
                ColumnLayout {
                    id: lookupSection
                    Layout.fillWidth: true
                    spacing: Theme.spacingMedium

                    BookLookupBar {
                        id: lookupBar
                        objectName: "lookup"
                        Layout.fillWidth: true
                        onChosen: edition => {
                            doubleClick.restart();
                            formDialog._applyEdition(edition);
                        }
                    }

                    RowLayout {
                        objectName: "lookupResult"
                        Layout.fillWidth: true
                        visible: formDialog._edition !== null
                        spacing: Theme.spacingMedium

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingXS

                            LookupNote { objectName: "lookupSummary"; text: formDialog._summary }
                            LookupNote {
                                readonly property string genre: formDialog._edition ? formDialog._edition.genre : ""
                                objectName: "lookupGenre"
                                visible: genre !== ""
                                text: Theme.tr("Genre in the catalogue") + ": " + genre
                            }
                        }

                        // As wide as the Search button above it.
                        AppButton {
                            objectName: "lookupUndo"
                            Layout.preferredWidth: 110
                            Layout.preferredHeight: Theme.chipHeight
                            Layout.alignment: Qt.AlignTop
                            // Level with the first line of text, which is lower than a button.
                            Layout.topMargin: -Theme.spacingSmall
                            visible: Object.keys(formDialog._filled).length > 0
                                     || formDialog._coverSource !== "" || formDialog._coverRequest >= 0
                            variant: "ghost"
                            text: Theme.tr("Undo")
                            onClicked: formDialog._takeBack()
                        }
                    }
                }

                // ── What the book is ──
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingLarge

                    // Cover picker
                    Item {
                        Layout.fillHeight: true
                        Layout.preferredWidth: content.columnWidth

                        Rectangle {
                            id: coverArea
                            objectName: "coverArea"
                            anchors.fill: parent
                            radius: Theme.radiusMedium
                            color: Theme.surfaceVariant
                            border.width: coverMouse.containsMouse ? 2 : 0
                            border.color: Theme.primary

                            Image {
                                id: coverImage
                                anchors.fill: parent
                                source: coverPath ? "file://" + coverPath : ""
                                anchors.margins: 6
                                fillMode: Image.PreserveAspectFit
                                visible: status === Image.Ready
                                clip: true
                            }

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: Theme.spacingSmall
                                visible: !coverImage.visible

                                Image {
                                    Layout.alignment: Qt.AlignHCenter
                                    source: "qrc:/qt/qml/BookWorm/src/img/icons/book-cover.svg"
                                    sourceSize.width: 36
                                    sourceSize.height: 36
                                    opacity: 0.4
                                }
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: Theme.tr("Add Cover")
                                    color: Theme.textSecondary
                                    font.pixelSize: Theme.fontSizeSmall
                                }
                            }

                            Rectangle {
                                anchors.fill: parent
                                radius: Theme.radiusMedium
                                color: Qt.rgba(0, 0, 0, 0.5)
                                visible: coverImage.visible && coverMouse.containsMouse

                                Text {
                                    anchors.centerIn: parent
                                    text: Theme.tr("Change")
                                    color: "#FFFFFF"
                                    font.pixelSize: Theme.fontSizeMedium
                                    font.bold: true
                                }
                            }

                            MouseArea {
                                id: coverMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: fileDialog.open()
                            }
                        }

                        ToolButton {
                            objectName: "removeCover"
                            anchors.top: parent.top
                            anchors.right: parent.right
                            anchors.topMargin: -6
                            anchors.rightMargin: -6
                            visible: coverPath !== ""
                            width: 22; height: 22

                            background: Rectangle { radius: 11; color: Theme.error }
                            contentItem: Text {
                                text: "\u2715"; color: "#FFFFFF"; font.pixelSize: 10
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: formDialog.setCover("")
                        }

                        ClickShield { anchors.fill: parent; anchors.margins: -6 }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 10

                        FormField {
                            label: Theme.tr("Title *")
                            FormInput { id: titleField; objectName: "title"; limit: 512; font.bold: true }
                        }

                        FormField {
                            label: Theme.tr("Author *")
                            SuggestInput {
                                id: authorField
                                objectName: "author"
                                limit: 512
                                source: () => bookController.getAllAuthors()
                            }
                        }

                        Columns {
                            FormField {
                                label: Theme.tr("Type")
                                FormSelect {
                                    id: typeSelect
                                    objectName: "type"
                                    options: ["book", "article", "newspaper", "magazine", "comic",
                                              "manga", "thesis", "workbook", "other"]
                                        .map(key => ({ value: key, label: Theme.typeLabel(key) }))
                                }
                            }
                            FormField {
                                label: Theme.tr("Format")
                                FormSelect {
                                    id: formatSelect
                                    objectName: "format"
                                    options: [
                                        { value: "none",              label: Theme.tr("Standard") },
                                        { value: "audiobook",         label: Theme.tr("Audiobook") },
                                        { value: "audiobook_support", label: Theme.tr("Audiobook Support") }
                                    ]
                                }
                            }
                        }

                        Columns {
                            FormCheck { id: technicalCheck; text: Theme.tr("Technical"); Material.accent: Theme.secondary }
                            FormCheck { id: priorityCheck; text: Theme.tr("Priority"); Material.accent: Theme.priority }
                        }
                    }
                }

                // ── Where you are with it ──
                Section { text: Theme.tr("Status") }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingMedium

                    Repeater {
                        model: ["reading", "read", "planned", "abandoned"]

                        Chip {
                            required property string modelData
                            objectName: "status-" + modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 32
                            text: Theme.statusLabel(modelData)
                            accent: Theme.statusColor(modelData)
                            selectedText: modelData === "abandoned" ? "#FFFFFF" : "#1A1A1A"
                            selected: formDialog.status === modelData
                            onClicked: formDialog.status = modelData
                        }
                    }
                }

                Columns {
                    FormField {
                        readonly property var names: ["Not rated", "Bad", "Weak", "Average", "Good", "Very good", "Excellent"]

                        visible: formDialog.isRead
                        label: Theme.tr("Rating") + " \u00B7 " + Theme.tr(names[formDialog.rating])

                        // Star rating (0-6)
                        Row {
                            objectName: "stars"
                            Layout.preferredHeight: Theme.controlHeight
                            spacing: 4

                            Repeater {
                                model: 6

                                Text {
                                    required property int index
                                    readonly property bool filled: index < formDialog.rating
                                    height: Theme.controlHeight
                                    verticalAlignment: Text.AlignVCenter
                                    text: filled ? "\u2605" : "\u2606"
                                    color: filled ? Theme.statusPlanned : Theme.textSecondary
                                    font.pixelSize: 24

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        // The star already chosen clears the rating.
                                        onClicked: formDialog.rating = formDialog.rating === parent.index + 1
                                                                       ? 0 : parent.index + 1
                                    }
                                }
                            }
                        }
                    }
                    FormField {
                        visible: !formDialog.isRead
                        label: Theme.tr("Current page")

                        FormInput {
                            id: currentPageField
                            objectName: "currentPage"
                            rightPadding: percent.visible ? percent.width + 16 : 10
                            validator: IntValidator { bottom: 0; top: 99999 }

                            Text {
                                id: percent
                                readonly property int total: Form.toNumber(pagesField.text)
                                objectName: "percent"
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                visible: total > 0
                                text: total > 0
                                      ? "/ " + total + " \u00B7 " + Math.min(100, Math.round(
                                            100 * Form.toNumber(currentPageField.text) / total)) + "%"
                                      : ""
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontSizeSmall
                            }
                        }
                    }
                    DateField { id: startedField; label: Theme.tr("Started"); name: "started" }
                    DateField { id: finishedField; label: Theme.tr("Finished"); name: "finished" }
                }

                // ── Details ──
                Section { text: Theme.tr("Details") }

                Columns {
                    FormField {
                        label: Theme.tr("Pages")
                        FormInput {
                            id: pagesField
                            objectName: "pages"
                            validator: IntValidator { bottom: 0; top: 99999 }
                        }
                    }
                    FormField {
                        label: Theme.tr("Published Year")
                        FormInput {
                            id: yearField
                            objectName: "year"
                            validator: IntValidator { bottom: 0; top: 2100 }
                        }
                    }
                    FormField {
                        label: Theme.tr("Language")
                        FormSelect {
                            id: languageSelect
                            objectName: "language"
                            onActivated: formDialog._languagePicked = true
                            options: ["Polish", "English", "German", "French", "Spanish", "Italian",
                                      "Russian", "Japanese", "Chinese", "Korean", "Other"]
                                .map(name => ({ value: name, label: Theme.tr(name) }))
                        }
                    }
                }

                Columns {
                    FormField {
                        label: Theme.tr("Series name")
                        SuggestInput {
                            id: seriesField
                            objectName: "series"
                            limit: 256
                            // With an author given, only that author's series.
                            source: () => authorField.text.trim() !== ""
                                          ? bookController.getSeriesForAuthor(authorField.text.trim())
                                          : bookController.getAllSeries()
                        }
                    }
                    FormField {
                        label: Theme.tr("Publisher")
                        SuggestInput {
                            id: publisherField
                            objectName: "publisher"
                            limit: 256
                            source: () => bookController.getAllPublishers()
                        }
                    }
                    FormField {
                        label: Theme.tr("ISBN")
                        FormInput { id: isbnField; objectName: "isbn"; limit: 20 }
                    }
                }

                FormField {
                    label: Theme.tr("Genres")
                    GenrePicker {
                        id: genrePicker
                        objectName: "genres"
                        Layout.fillWidth: true
                    }
                }

                // ── Notes ──
                Section { text: Theme.tr("Notes") }

                Basic.TextArea {
                    id: notesField
                    Layout.fillWidth: true
                    Layout.minimumHeight: 80
                    padding: 10
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    font.family: Qt.application.font.family
                    font.weight: Font.Normal
                    font.pixelSize: Theme.fontSizeMedium
                    color: Theme.textOnSurface
                    background: Rectangle {
                        radius: Theme.radiusControl
                        color: Theme.hover
                        border.width: 1
                        border.color: notesField.activeFocus ? Theme.primary : Theme.divider
                    }
                }
            }

            ClickShield {
                objectName: "clickShield"
                width: scroller.width
                height: content.y + lookupSection.height + content.spacing
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.divider }

        // ── Footer ──
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 60
            Layout.leftMargin: Theme.spacingXL
            Layout.rightMargin: Theme.spacingXL
            spacing: Theme.spacingMedium

            Text {
                objectName: "problem"
                Layout.fillWidth: true
                text: formDialog.problem || (formDialog._failure !== "" ? Theme.tr(formDialog._failure) : "")
                color: Theme.error
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            AppButton {
                variant: "ghost"
                text: Theme.tr("Cancel")
                onClicked: formDialog.reject()
            }

            AppButton {
                objectName: "save"
                text: mode === "add" ? Theme.tr("Add Book") : Theme.tr("Save")
                enabledState: formDialog.problem === ""
                onClicked: {
                    formDialog.collectData();
                    formDialog._failure = bookController.saveBook(formDialog.bookData, mode === "add");
                    if (formDialog._failure !== "")
                        return;
                    formDialog.accepted();
                    formDialog.close();
                }
            }
        }
    }

    // Choosing a result moves the form up, and the second click of a double-click
    // would press whatever has come under the pointer.
    Timer { id: doubleClick; interval: Application.styleHints.mouseDoubleClickInterval }

    component ClickShield: MouseArea {
        visible: doubleClick.running
    }

    component Section: SectionLabel {
        Layout.topMargin: Theme.spacingMedium
        accent: Theme.primary
    }

    component LookupNote: Text {
        Layout.fillWidth: true
        // Catalogue text is shown as it is, never as markup.
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        color: Theme.textSecondary
        font.pixelSize: Theme.fontSizeSmall
    }

    // A row of equal cells, whatever their contents would like to be.
    component Columns: RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingLarge
        uniformCellSizes: true
    }

    component FormCheck: CheckBox {
        Layout.fillWidth: true
        leftPadding: 0
        topPadding: 0
        bottomPadding: 0
        implicitHeight: 28
        font.family: Qt.application.font.family
        font.weight: Font.Normal
        font.pixelSize: Theme.fontSizeMedium
        Material.foreground: Theme.textOnSurface
    }

    component DateField: FormField {
        id: dateField
        property string name
        property alias text: input.text
        readonly property bool valid: Form.toIso(input.text) !== null

        FormInput {
            id: input
            objectName: dateField.name
            rightPadding: 34
            placeholderText: "DD-MM-YYYY"
            maximumLength: 10
            validator: RegularExpressionValidator { regularExpression: /[0-9.\/\-]*/ }
            // Not while it is still being typed.
            valid: activeFocus || dateField.valid

            IconButton {
                anchors.right: parent.right
                anchors.rightMargin: 3
                anchors.verticalCenter: parent.verticalCenter
                width: 28
                height: 28
                border.width: 0
                color: "transparent"
                iconSize: 16
                iconSource: "qrc:/qt/qml/BookWorm/src/img/icons/calendar.svg"
                tooltip: Theme.tr("Set today")
                onClicked: input.text = Qt.formatDate(new Date(), "dd-MM-yyyy")
            }
        }
    }

    FileDialog {
        id: fileDialog
        objectName: "coverDialog"
        title: Theme.tr("Select Cover Image")
        nameFilters: ["Image files (*.png *.jpg *.jpeg *.webp)"]
        onAccepted: {
            var path = selectedFile.toString();
            if (path.startsWith("file://"))
                path = path.substring(7);
            formDialog.setCover(path);
        }
    }
}
