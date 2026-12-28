import QtQuick
import QtTest
import BookWorm
import "../../qml/logic/bookform.js" as Form

Item {
    id: page
    width: 900
    height: 900

    property var saved: null

    // One real picture under many names; the part after "?" is not opened.
    readonly property string image: Qt.resolvedUrl("../../src/img/png/main_icon.png")
        .toString().replace("file://", "") + "?"

    // What the form asked the catalogues for: { kind, url, callback }, numbered from 1.
    property var asked: []
    property var cancelled: []
    property var discarded: []

    property QtObject catalog: QtObject {
        function _ask(kind, url, callback) {
            page.asked.push({ kind: kind, url: url, callback: callback });
            return page.asked.length;
        }
        function get(url, callback) { return _ask("text", url, callback); }
        function fetchCover(url, callback) { return _ask("cover", url, callback); }
        function cancel(id) { page.cancelled.push(id); }
        function discardCover(path) { page.discarded.push(path); }
    }

    property QtObject bookController: QtObject {
        function getAllAuthors() { return ["Stanis\u0142aw Lem", "Isaac Asimov"]; }
        function getAllPublishers() { return []; }
        function getAllSeries() { return []; }
        function getSeriesForAuthor(a) { return []; }
        function getDefaultGenres() { return ["Fantasy", "Horror", "IT, Network"]; }
        function getAllTags() { return []; }
        function saveBook(data, isNew) {
            page.attempts.push({ data: data, isNew: isNew });
            return page.refusal;
        }
    }

    // As BookController.getBookDetails() returns it.
    readonly property var solaris: ({
        id: 7, title: "Solaris", author: "Stanis\u0142aw Lem", genre: "IT, Network, Security",
        pageCount: 207, currentPage: 70, startDate: "2026-09-01", endDate: "", rating: 0,
        status: "reading", notes: "n", isbn: "978", publisher: "P", publicationYear: 0,
        publicationDate: "", language: "Klingon", coverImagePath: "", itemType: "comic",
        isNonFiction: true, isPriority: true, audioMode: "audiobook", series: "S",
        summary: "sum", review: "rev", readCount: 3, tags: "a, b"
    })

    // What was handed over to be saved, and the answer to give.
    property var attempts: []
    property string refusal: ""

    BookForm {
        id: form
        onAccepted: page.saved = bookData
    }

    TestCase {
        name: "BookForm"
        when: windowShown

        function init() {
            Theme.language = "pl";
            page.saved = null;
            page.asked = [];
            page.cancelled = [];
            page.discarded = [];
            page.attempts = [];
            page.refusal = "";
        }
        function cleanup() { form.close(); tryCompare(form, "visible", false); }

        function open(mode, data) {
            form.mode = mode;
            form.editData = data;
            form.open();
            tryCompare(form, "opened", true);
        }
        function field(name) {
            var f = findChild(form.contentItem, name);
            verify(f, name);
            return f;
        }
        function save() { mouseClick(field("save")); }

        function test_saving_untouched_changes_nothing() {
            open("edit", page.solaris);
            save();
            verify(page.saved);
            for (var key in page.solaris)
                compare(page.saved[key], page.solaris[key], key);
        }

        function test_a_failed_save_keeps_the_form_data() {
            return [
                { tag: "add", mode: "add", isNew: true, key: "Failed to add book",
                  pl: "Nie uda\u0142o si\u0119 doda\u0107 ksi\u0105\u017Cki" },
                { tag: "edit", mode: "edit", isNew: false, key: "The ISBN is too long (up to 20 characters)",
                  pl: "ISBN jest za d\u0142ugi (do 20 znak\u00F3w)" }
            ];
        }
        function test_a_failed_save_keeps_the_form(d) {
            open(d.mode, d.mode === "edit" ? page.solaris : null);
            var typed = { title: "Eden", author: "Lem", currentPage: "12", pages: "300", year: "1959",
                          series: "S2", publisher: "Iskry", isbn: "12345678901234567890",
                          started: "01-09-2026", finished: "02-09-2026" };
            for (var name in typed)
                field(name).text = typed[name];
            field("genres").add("Horror");
            form.coverPath = "/tmp/cover.jpg";
            compare(field("problem").text, "");

            page.refusal = d.key;
            save();
            compare(page.attempts.length, 1);
            compare(page.attempts[0].isNew, d.isNew);
            compare(page.saved, null);
            wait(Theme.durationMedium);
            verify(form.opened);
            for (name in typed)
                compare(field(name).text, typed[name], name);
            verify(field("genres").selected.indexOf("Horror") >= 0);
            compare(form.coverPath, "/tmp/cover.jpg");

            var message = field("problem");
            verify(message.visible);
            compare(message.text, d.pl);
            verify(!message.truncated);
            Theme.language = "en";
            compare(message.text, d.key);

            // Put right, it saves and closes.
            page.refusal = "";
            field("isbn").text = "978";
            save();
            compare(page.saved.isbn, "978");
            compare(page.saved.title, "Eden");
            tryCompare(form, "visible", false);
        }

        // Said while typing, so that such a text never gets as far as the database.
        function test_text_too_long_cannot_be_saved_data() {
            return [
                { tag: "title", limit: 512, key: "The title is too long (up to 512 characters)" },
                { tag: "author", limit: 512, key: "The author is too long (up to 512 characters)" },
                { tag: "series", limit: 256, key: "The series name is too long (up to 256 characters)" },
                { tag: "publisher", limit: 256, key: "The publisher is too long (up to 256 characters)" },
                { tag: "isbn", limit: 20, key: "The ISBN is too long (up to 20 characters)" }
            ];
        }
        function test_text_too_long_cannot_be_saved(d) {
            open("edit", page.solaris);
            field(d.tag).text = "x".repeat(d.limit + 1);
            compare(field("problem").text, Theme.tr(d.key));
            verify(field("problem").text !== d.key);
            verify(!field("save").enabledState);
            save();
            compare(page.attempts.length, 0);
            compare(field(d.tag).text.length, d.limit + 1);   // nothing is cut off
            // Counted as the database does: the emoji is one character.
            field(d.tag).text = "x".repeat(d.limit - 1) + "\u{1F600}";
            compare(field("problem").text, "");
            save();
            compare(page.attempts.length, 1);
        }
        function test_genres_too_long_cannot_be_saved() {
            open("edit", page.solaris);
            field("genres").add("x".repeat(129));
            compare(field("problem").text, Theme.tr("The genres are too long (up to 128 characters together)"));
            verify(!field("save").enabledState);
        }

        // The longest reasons, in the space left by the buttons.
        function test_every_reason_fits_data() {
            return [{ tag: "The genres are too long (up to 128 characters together)" },
                    { tag: "The path to the cover is too long (up to 1024 characters)" },
                    { tag: "Failed to update book" }, { tag: "Book not found" }];
        }
        function test_every_reason_fits(d) {
            page.refusal = d.tag;
            open("edit", page.solaris);
            save();
            ["pl", "en"].forEach(language => {
                Theme.language = language;
                waitForRendering(form.contentItem);
                compare(field("problem").text, Theme.tr(d.tag));
                verify(!field("problem").truncated, language);
                verify(field("problem").height <= 60);
            });
        }

        function test_a_reason_does_not_outlive_the_form() {
            page.refusal = "Failed to update book";
            open("edit", page.solaris);
            save();
            verify(field("problem").text !== "");
            form.close();
            tryCompare(form, "visible", false);
            open("edit", page.solaris);
            compare(field("problem").text, "");
        }

        // A failed save leaves the downloaded cover with the form: still there to
        // save again, and thrown away only when the form is given up.
        function test_a_failed_save_keeps_the_downloaded_cover_data() {
            return [{ tag: "saved later", again: true }, { tag: "given up", again: false }];
        }
        function test_a_failed_save_keeps_the_downloaded_cover(d) {
            open("add", null);
            field("title").text = "Solaris";
            field("author").text = "Lem";
            var path = page.image + "1";
            form.coverPath = path;
            form._downloadedCover = path;

            page.refusal = "Failed to add book";
            save();
            verify(form.visible);
            compare(form.coverPath, path);
            compare(page.discarded, []);

            page.refusal = "";
            if (d.again)
                save();
            else
                form.reject();
            tryCompare(form, "visible", false);
            compare(page.discarded, d.again ? [] : [path]);
            if (d.again)
                compare(page.saved.coverImagePath, path);
        }

        function test_new_book_starts_empty() {
            open("add", null);
            compare(field("year").text, "");
            field("title").text = "T";
            field("author").text = "A";
            save();
            compare(page.saved.id, -1);
            compare(page.saved.publicationYear, 0);
            compare(page.saved.pageCount, 0);
            compare(page.saved.status, "planned");
            compare(page.saved.language, "Polish");
            compare(page.saved.genre, "");
            compare(page.saved.itemType, "book");
        }

        function test_a_new_book_does_not_inherit_the_last_one() {
            open("edit", page.solaris);
            form.close();
            tryCompare(form, "visible", false);
            open("add", null);
            compare(field("title").text, "");
            field("title").text = "T";
            field("author").text = "A";
            save();
            verify(!page.saved.readCount);
            verify(!page.saved.review);
            compare(page.saved.genre, "");
            compare(page.saved.tags, "");
        }

        function test_edited_fields_are_saved() {
            open("edit", page.solaris);
            field("currentPage").text = "103";
            field("year").text = "1961";
            field("genres").remove("Network");
            field("genres").add("horror");
            mouseClick(field("status-abandoned"));
            save();
            compare(page.saved.currentPage, 103);
            compare(page.saved.publicationYear, 1961);
            compare(page.saved.genre, "IT, Security, Horror");
            compare(page.saved.status, "abandoned");
            compare(page.saved.readCount, 3);
        }

        function test_fields_follow_the_status() {
            open("edit", page.solaris);
            verify(field("currentPage").visible);
            verify(!field("stars").visible);
            compare(field("percent").text, "/ 207 \u00B7 34%");
            mouseClick(field("status-read"));
            verify(!field("currentPage").visible);
            verify(field("stars").visible);
            form.rating = 5;
            mouseClick(field("status-reading"));
            save();
            compare(page.saved.rating, 0);
        }

        function test_filled_in_before_it_is_seen() {
            form.mode = "edit";
            form.editData = page.solaris;
            form.open();
            verify(!form.opened);
            compare(field("title").text, "Solaris");
            tryCompare(form, "opened", true);
        }

        function test_every_field_is_the_same_width_data() {
            return [{ tag: "reading" }, { tag: "read" }, { tag: "planned" }, { tag: "abandoned" }];
        }
        function test_every_field_is_the_same_width(d) {
            open("edit", page.solaris);
            form.status = d.tag;
            waitForRendering(form.contentItem);
            var width = field("type").width;
            var columns = [];
            ["format", "started", "finished", "pages", "year", "language",
             "series", "publisher", "isbn"].forEach(name => {
                fuzzyCompare(field(name).width, width, 1, name);
                var x = Math.round(field(name).mapToItem(form.contentItem, 0, 0).x);
                if (!columns.some(c => Math.abs(c - x) <= 1))
                    columns.push(x);
            });
            compare(columns.length, 3);
            if (d.tag !== "read")
                fuzzyCompare(field("currentPage").width, width, 1);
        }

        function test_type_is_shown_in_polish() {
            open("edit", page.solaris);
            compare(field("type").displayText, "Komiks");
        }

        function test_cannot_save_without_title_or_with_a_bad_date() {
            open("edit", page.solaris);
            field("title").text = " ";
            save();
            compare(page.saved, null);
            field("title").text = "T";
            field("started").text = "31-02-2026";
            save();
            compare(page.saved, null);
            field("started").text = "1-9-2026";
            save();
            compare(page.saved.startDate, "2026-09-01");
        }

        function test_dates_data() {
            return [
                { tag: "full", text: "01-09-2026", iso: "2026-09-01" },
                { tag: "short", text: "1.9.2026", iso: "2026-09-01" },
                { tag: "empty", text: "", iso: "" },
                { tag: "leap day", text: "29-02-2024", iso: "2024-02-29" },
                { tag: "no such day", text: "29-02-2026", iso: null },
                { tag: "half typed", text: "01-09", iso: null }
            ];
        }
        function test_dates(d) { compare(Form.toIso(d.text), d.iso); }

        // ── Filling in from the catalogues ──

        readonly property var found: ({
            source: "bn", title: "Solaris. Powie\u015B\u0107", author: "Stanis\u0142aw Lem",
            publisher: "Wydawnictwo Literackie", year: 1994, pages: 208, language: "English",
            isbn: "9788308024317", genre: "Powie\u015B\u0107 <b>polska</b>", coverUrl: ""
        })
        function edition(changes) { return Object.assign({}, found, changes); }
        function bookWith(changes) { return Object.assign({}, page.solaris, changes); }
        function choose(changes) { field("lookup").chosen(edition(changes)); }
        function last() { return page.asked[page.asked.length - 1]; }
        function summary() { return field("lookupSummary").text; }
        // Clicks right after a choice count as its double-click.
        function settle() {
            tryCompare(field("clickShield"), "visible", false);
        }
        function undo() {
            settle();
            mouseClick(field("lookupUndo"));
        }
        function close() { form.close(); tryCompare(form, "visible", false); }

        function test_choosing_fills_empty_fields_only() {
            open("add", null);
            field("title").text = "Moja";
            choose();
            compare(field("title").text, "Moja");
            compare(field("author").text, "Stanis\u0142aw Lem");
            compare(field("publisher").text, "Wydawnictwo Literackie");
            compare(field("year").text, "1994");
            compare(field("pages").text, "208");
            compare(field("isbn").text, "9788308024317");
            compare(summary(), "Uzupe\u0142niono z katalogu Biblioteka Narodowa: autor, wydawca, "
                               + "rok wydania, strony, j\u0119zyk, ISBN \u00B7 Szukam ok\u0142adki\u2026");
            compare(page.saved, null);
            verify(form.opened);
        }

        function test_nothing_to_fill() {
            open("edit", bookWith({ publicationYear: 1961, coverImagePath: page.image + "own.jpg" }));
            choose();
            compare(summary(), "Katalog nie mia\u0142 nic do dodania");
            verify(!field("lookupUndo").visible);
        }

        function test_language_of_a_new_book() {
            open("add", null);
            choose();
            compare(field("language").value, "English");
            close();

            open("add", null);
            field("language").value = "Polish";
            field("language").activated(0);
            choose();
            compare(field("language").value, "Polish");
            undo();
            compare(field("language").value, "Polish");
            close();

            open("edit", page.solaris);
            choose();
            compare(field("language").value, "Klingon");
            close();

            open("edit", bookWith({ language: "" }));
            choose();
            compare(field("language").value, "English");
            undo();
            compare(field("language").value, "Polish");
        }

        function test_a_language_that_stays_is_not_reported() {
            open("add", null);
            choose({ language: "Polish" });
            verify(summary().indexOf("j\u0119zyk") < 0, summary());
        }

        function test_undo_restores_only_what_was_filled() {
            open("add", null);
            field("title").text = "Moja";
            choose();
            field("pages").text = "300";
            undo();
            compare(field("title").text, "Moja");
            compare(field("pages").text, "300");
            compare(field("author").text, "");
            compare(field("publisher").text, "");
            compare(field("year").text, "");
            compare(field("isbn").text, "");
            compare(field("language").value, "Polish");
            verify(!field("lookupResult").visible);
        }

        function test_another_edition_replaces_the_first() {
            open("add", null);
            choose();
            last().callback(page.image + "first.jpg");
            field("pages").text = "300";
            choose({ publisher: "Interart", year: 0, genre: "" });
            compare(field("publisher").text, "Interart");
            compare(field("year").text, "");
            compare(field("pages").text, "300");
            compare(page.discarded, [page.image + "first.jpg"]);
            compare(form.coverPath, "");
            verify(!field("lookupGenre").visible);
            last().callback(page.image + "second.jpg");
            compare(form.coverPath, page.image + "second.jpg");
            undo();
            compare(field("publisher").text, "");
            compare(field("pages").text, "300");
        }

        function test_edit_starts_with_title_and_author() {
            open("edit", page.solaris);
            compare(field("lookup").text, "Solaris, Stanis\u0142aw Lem");
            compare(page.asked.length, 0);
            verify(!field("lookupResult").visible);
            close();
            // The bar reads one author after the last comma.
            open("edit", bookWith({ title: "Dobry omen", author: "Terry Pratchett, Neil Gaiman" }));
            compare(field("lookup").text, "Dobry omen, Terry Pratchett");
            close();
            open("add", null);
            compare(field("lookup").text, "");
        }

        function test_genre_is_only_a_hint() {
            open("edit", page.solaris);
            choose();
            var hint = field("lookupGenre");
            compare(hint.text, "Gatunek w katalogu: Powie\u015B\u0107 <b>polska</b>");
            compare(hint.textFormat, Text.PlainText);
            save();
            compare(page.saved.genre, page.solaris.genre);
        }

        function test_cover_is_fetched_when_missing() {
            open("add", null);
            choose();
            compare(page.asked.length, 1);
            compare(last().kind, "cover");
            verify(last().url.indexOf("covers.openlibrary.org/b/isbn/9788308024317") > 0, last().url);
            last().callback("");
            compare(last().kind, "text");
            verify(last().url.indexOf("e-isbn.pl") > 0, last().url);
            last().callback(true, "<ONIXMessage><Product><TitleDetail><TitleType>01</TitleType>"
                + "<TitleElement><TitleElementLevel>01</TitleElementLevel><TitleText>Solaris</TitleText>"
                + "</TitleElement></TitleDetail><SupportingResource><ResourceContentType>01"
                + "</ResourceContentType><ResourceLink>https://example.com/s.jpg</ResourceLink>"
                + "</SupportingResource></Product></ONIXMessage>");
            compare(last().kind, "cover");
            compare(last().url, "https://example.com/s.jpg");
            last().callback(page.image + "s.jpg");
            compare(form.coverPath, page.image + "s.jpg");
            compare(page.asked.length, 3);
            verify(summary().endsWith("ISBN; e-ISBN: ok\u0142adka"), summary());
            save();
            compare(page.saved.coverImagePath, page.image + "s.jpg");
        }

        function test_cover_named_by_the_edition() {
            open("add", null);
            choose({ source: "eisbn", coverUrl: "https://example.com/e.jpg" });
            last().callback("");
            compare(page.asked.length, 2);
            compare(last().url, "https://example.com/e.jpg");
            last().callback("");
            compare(page.asked.length, 2);
            compare(form.coverPath, "");
            close();

            open("add", null);
            choose({ source: "openlibrary", isbn: "", coverUrl: "https://example.com/o.jpg" });
            compare(last().url, "https://example.com/o.jpg");
            last().callback(page.image + "o.jpg");
            verify(summary().endsWith(", ok\u0142adka"), summary());
        }

        function test_no_cover_to_be_had_data() {
            return [{ tag: "no answer", ok: false, body: "" }, { tag: "nothing", ok: true, body: "" },
                    { tag: "unreadable", ok: true, body: "<html>" }];
        }
        function test_no_cover_to_be_had(d) {
            open("add", null);
            choose();
            last().callback("");
            last().callback(d.ok, d.body);
            compare(page.asked.length, 2);
            compare(form.coverPath, "");
            verify(summary().indexOf("ok\u0142adk") < 0, summary());
        }

        // Neither a field nor a cover to add.
        function test_nothing_filled_and_no_cover() {
            open("edit", bookWith({ publicationYear: 1961 }));
            choose();
            last().callback("");
            last().callback(true, "");
            compare(summary(), "Katalog nie mia\u0142 nic do dodania");
            verify(!field("lookupUndo").visible);
        }

        function test_malformed_cover_reply_ends_the_search() {
            open("add", null);
            choose();
            last().callback("");
            last().callback(true, "<ONIXMessage><Product><TitleDetail><TitleType>01</TitleType>"
                + "<TitleElement><TitleElementLevel>01</TitleElementLevel><TitleText>Solaris&#x110000;"
                + "</TitleText></TitleElement></TitleDetail></Product></ONIXMessage>");
            compare(form._coverRequest, -1);
            verify(summary().indexOf("Szukam") < 0, summary());
        }

        function test_loading_cover_is_announced_data() {
            return [{ tag: "arrives" }, { tag: "not found" }, { tag: "chosen by hand" }];
        }
        function test_loading_cover_is_announced(d) {
            open("add", null);
            choose();
            waitForRendering(form.contentItem);
            var undoX = field("lookupUndo").mapToItem(form.contentItem, 0, 0).x;
            verify(summary().startsWith("Uzupe\u0142niono"), summary());
            verify(summary().endsWith("Szukam ok\u0142adki\u2026"), summary());
            if (d.tag === "arrives") {
                last().callback(page.image + "a.jpg");
            } else if (d.tag === "chosen by hand") {
                form.setCover(page.image + "mine.jpg");
            } else {
                last().callback("");
                verify(summary().endsWith("Szukam ok\u0142adki\u2026"), summary());
                last().callback(true, "");
            }
            verify(summary().indexOf("Szukam") < 0, summary());
            verify(summary().startsWith("Uzupe\u0142niono"), summary());
            waitForRendering(form.contentItem);
            compare(field("lookupUndo").mapToItem(form.contentItem, 0, 0).x, undoX);
        }

        // Lists five editions and clicks the same place twice, as a double-click does.
        function clickTwice(rowIndex, x, y) {
            field("lookupText").text = "Solaris";
            mouseClick(field("lookupSearch"));
            last().callback(true, JSON.stringify({ bibs: [1, 2, 3, 4, 5].map(n => ({
                publicationYear: String(1990 + n), isbnIssn: "9788308024317",
                marc: { fields: [{ "245": { subfields: [{ a: "Solaris" }] } }] }
            })) }));
            waitForRendering(form.contentItem);
            var row = field("lookupResults").itemAtIndex(rowIndex);
            var at = row.mapToItem(form.contentItem, x < 0 ? row.width + x : x, y);
            mouseClick(form.contentItem, at.x, at.y);
            verify(field("lookupResult").visible);
            waitForRendering(form.contentItem);
            mouseClick(form.contentItem, at.x, at.y);
            return at;
        }
        function covers(item, at) {
            var p = item.mapFromItem(form.contentItem, at.x, at.y);
            return item.contains(p);
        }

        function test_double_click_does_not_undo() {
            open("add", null);
            var at = clickTwice(0, -5, 10);
            verify(covers(field("lookupUndo"), at));
            compare(field("title").text, "Solaris");
            verify(field("lookupResult").visible);
            undo();
            compare(field("title").text, "");
        }

        function test_double_click_does_not_open_the_file_dialog() {
            open("add", null);
            var at = clickTwice(3, 60, 24);
            verify(covers(field("coverArea"), at));
            verify(!findChild(form, "coverDialog").visible);
            compare(field("title").text, "Solaris");
        }

        function test_typing_goes_on_after_a_choice() {
            open("add", null);
            clickTwice(0, -5, 10);
            mouseClick(field("series"));
            verify(field("series").activeFocus);
            keyClick(Qt.Key_A);
            compare(field("series").text, "a");
        }

        // Open Library's answer about a number says nothing of the language.
        function test_language_of_a_foreign_book() {
            open("add", null);
            compare(field("language").value, "Polish");
            field("lookupText").text = "9780441172719";
            mouseClick(field("lookupSearch"));
            last().callback(true, "{\"bibs\":[]}");
            last().callback(true, "{\"bibs\":[]}");
            last().callback(true, JSON.stringify({ "ISBN:9780441172719": { title: "Dune",
                authors: [{ name: "Frank Herbert" }] } }));
            compare(field("title").text, "Dune");
            compare(field("language").value, "English");
            undo();
            compare(field("language").value, "Polish");
        }

        function test_no_isbn_no_cover() {
            open("add", null);
            choose({ isbn: "" });
            compare(page.asked.length, 0);
        }

        function test_looking_for_a_cover_can_be_undone() {
            open("edit", bookWith({ publicationYear: 1961 }));
            choose();
            compare(summary(), "Szukam ok\u0142adki\u2026");
            undo();
            compare(page.cancelled, [1]);
            verify(!field("lookupResult").visible);
            page.asked[0].callback(page.image + "late.jpg");
            compare(form.coverPath, "");
            compare(page.discarded, [page.image + "late.jpg"]);
        }

        function test_cover_of_the_book_is_kept() {
            open("edit", bookWith({ coverImagePath: page.image + "own.jpg" }));
            choose();
            compare(page.asked.length, 0);
            undo();
            compare(form.coverPath, page.image + "own.jpg");
            close();
            compare(page.discarded, []);
        }

        function test_cover_chosen_by_hand_meanwhile_wins() {
            open("add", null);
            choose();
            form.setCover(page.image + "mine.jpg");
            compare(page.cancelled, [1]);
            page.asked[0].callback(page.image + "late.jpg");
            compare(form.coverPath, page.image + "mine.jpg");
            compare(page.discarded, [page.image + "late.jpg"]);
            undo();
            compare(form.coverPath, page.image + "mine.jpg");
        }

        function test_cover_replaced_or_removed_by_hand_data() {
            return [{ tag: "replaced", path: page.image + "mine.jpg" }, { tag: "removed", path: "" }];
        }
        function test_cover_replaced_or_removed_by_hand(d) {
            open("add", null);
            choose();
            last().callback(page.image + "got.jpg");
            if (d.path !== "") {
                form.setCover(d.path);
            } else {
                settle();
                mouseClick(field("removeCover"));
            }
            compare(form.coverPath, d.path);
            compare(page.discarded, [page.image + "got.jpg"]);
            verify(summary().indexOf("ok\u0142adka") < 0, summary());
            close();
            compare(page.discarded.length, 1);
        }

        function test_unused_cover_is_discarded() {
            open("add", null);
            choose();
            last().callback(page.image + "a.jpg");
            close();
            compare(page.discarded, [page.image + "a.jpg"]);

            open("add", null);
            compare(form.coverPath, "");
            choose();
            last().callback(page.image + "b.jpg");
            undo();
            compare(form.coverPath, "");
            compare(page.discarded, [page.image + "a.jpg", page.image + "b.jpg"]);

            choose();
            last().callback(page.image + "c.jpg");
            save();
            tryCompare(form, "visible", false);
            compare(page.saved.coverImagePath, page.image + "c.jpg");
            open("add", null);
            compare(page.discarded.length, 2);
        }

        function test_closing_cancels_requests() {
            open("add", null);
            choose();
            field("lookup").text = "Solaris";
            settle();
            mouseClick(field("lookupSearch"));
            compare(page.asked.length, 2);
            close();
            compare(page.cancelled.slice().sort(), [1, 2]);
            page.asked[0].callback(page.image + "late.jpg");
            page.asked[1].callback(false, "");
            compare(form.coverPath, "");
            compare(page.discarded, [page.image + "late.jpg"]);
            open("edit", page.solaris);
            verify(!field("lookupResult").visible);
            verify(!field("lookup").busy);
            compare(field("lookup").message, "");
        }

        function test_enter_in_the_bar_only_searches() {
            open("edit", page.solaris);
            field("lookupText").forceActiveFocus();
            keyClick(Qt.Key_Return);
            compare(page.asked.length, 1);
            last().callback(true, JSON.stringify({ bibs: [{
                publicationYear: "1994", isbnIssn: "",
                marc: { fields: [{ "245": { subfields: [{ a: "Solaris" }] } }] }
            }] }));
            var list = field("lookupResults");
            tryCompare(list, "count", 1);
            waitForRendering(form.contentItem);
            mouseClick(list.itemAtIndex(0));
            compare(field("year").text, "1994");
            keyClick(Qt.Key_Return);
            wait(50);
            verify(form.opened);
            compare(page.saved, null);
        }

        function test_bar_spans_the_form_and_the_title_has_the_cursor() {
            open("add", null);
            waitForRendering(form.contentItem);
            verify(field("title").activeFocus);
            var bar = field("lookup");
            var isbn = field("isbn");
            compare(Math.round(bar.mapToItem(form.contentItem, bar.width, 0).x),
                    Math.round(isbn.mapToItem(form.contentItem, isbn.width, 0).x));
            compare(bar.parent.height, bar.height);
        }

        function test_genre_list() {
            compare(Form.split(" IT,, Network , it"), ["IT", "Network"]);
            compare(Form.split(""), []);
        }
    }
}
