import QtQuick
import QtTest
import BookWorm
import "../../qml/logic/bookform.js" as Form

Item {
    id: page
    width: 900
    height: 900

    property var saved: null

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

        function init() { Theme.language = "pl"; page.saved = null; }
        function cleanup() {
            form.close();
            tryCompare(form, "visible", false);
            page.attempts = [];
            page.refusal = "";
        }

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
                          series: "S2", publisher: "Iskry", isbn: "123456789012345678901",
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

        function test_genre_list() {
            compare(Form.split(" IT,, Network , it"), ["IT", "Network"]);
            compare(Form.split(""), []);
        }
    }
}
