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

    BookForm {
        id: form
        onAccepted: page.saved = bookData
    }

    TestCase {
        name: "BookForm"
        when: windowShown

        function init() { Theme.language = "pl"; page.saved = null; }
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
