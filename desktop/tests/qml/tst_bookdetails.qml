import QtQuick
import QtTest
import BookWorm
import "../../qml/logic/bookpage.js" as BookPage

Item {
    id: page
    width: 1130
    height: 900

    property var calls: []
    property var book: ({})
    property var sessions: []
    property var quotes: []
    property string refusal: ""

    property QtObject bookController: QtObject {
        signal booksChanged()
        function getBookDetails(id) { return page.book; }
        function getQuotesForBook(id) { return page.quotes; }
        function getHighlightsForBook(id) { return []; }
        function getSessionsForBook(id) { return page.sessions; }
        function updateSummary(id, text) { page.calls.push("summary " + text); return true; }
        function updateReview(id, text) { page.calls.push("review " + text); return true; }
        function updateBook(data) { page.calls.push("update " + data.status + " " + data.notes + " " + data.readCount); return true; }
        function saveBook(data, isNew) {
            page.calls.push("save " + data.id + " " + data.title + " " + isNew);
            if (page.refusal === "")
                page.book = data;
            return page.refusal;
        }
        function updateReadingProgress(id, p) { page.calls.push("progress " + p); }
        function markAsRead(id, rating, review) { page.calls.push("read " + rating); }
        function addQuote(id, text, p) { page.calls.push("quote " + text + " " + p); page.quotes = [{ id: 1, quote: text, page: p }]; }
        function addHighlight(id, title, p, note) { page.calls.push("highlight " + title + " " + p + " " + note); }
        function removeQuote(id) { page.calls.push("remove " + id); page.quotes = []; }
        function getAllAuthors() { return []; }
        function getDefaultGenres() { return []; }
    }
    property QtObject loans: QtObject {
        signal changed()
        function forBook(id) { return []; }
        function openLoanFor(id) { return ({}); }
        function people() { return []; }
    }

    readonly property var solaris: ({
        id: 7, title: "Solaris", author: "Lem", genre: "IT, Network", pageCount: 200, currentPage: 80,
        startDate: "2026-09-01", endDate: "", rating: 0, status: "reading", notes: "old", isbn: "",
        publisher: "", publicationYear: 0, language: "Polish", coverImagePath: "", itemType: "book",
        isNonFiction: false, isPriority: true, audioMode: "none", series: "", summary: "", review: "",
        readCount: 3, tags: ""
    })

    Component { id: details; BookDetails { width: page.width; height: page.height; bookId: 7 } }

    TestCase {
        name: "BookDetails"
        when: windowShown

        function init() {
            Theme.language = "pl";
            page.refusal = ""; page.calls = []; page.sessions = []; page.quotes = [];
            page.book = page.solaris;
        }
        function make(changes) {
            page.book = Object.assign({}, page.solaris, changes || {});
            var view = createTemporaryObject(details, page);
            waitForRendering(view);
            return view;
        }
        function part(view, name) { var p = findChild(view, name); verify(p, name); return p; }

        function test_an_edit_is_saved_once_and_shown() {
            var view = make({});
            var form = part(view, "editForm");
            form.editData = page.book;
            form.open();
            tryCompare(form, "opened", true);
            findChild(form.contentItem, "title").text = "Eden";

            page.refusal = "Failed to update book";
            mouseClick(findChild(form.contentItem, "save"));
            compare(page.calls, ["save 7 Eden false"]);
            verify(form.visible);
            compare(view.bookData.title, "Solaris");

            page.refusal = "";
            page.calls = [];
            mouseClick(findChild(form.contentItem, "save"));
            compare(page.calls, ["save 7 Eden false"]);
            compare(view.bookData.title, "Eden");
            tryCompare(form, "visible", false);
        }

        function test_panels_side_by_side_are_equal_data() {
            return [{ tag: "reading" }, { tag: "read" }, { tag: "planned" }, { tag: "abandoned" }];
        }
        function test_panels_side_by_side_are_equal(d) {
            var view = make({ status: d.tag });
            var about = part(view, "about"), reading = part(view, "reading");
            fuzzyCompare(about.width, reading.width, 1);
            compare(about.height, reading.height);
            var hero = part(view, "hero"), notes = part(view, "notes");
            compare(hero.width, notes.width);
            compare(hero.x, notes.x);
        }

        function test_main_action_follows_the_status_data() {
            return [
                { tag: "reading", shown: ["updatePage", "finish"], hidden: ["start"] },
                { tag: "planned", shown: ["start"], hidden: ["updatePage", "finish"] },
                { tag: "read", shown: [], hidden: ["start", "updatePage", "finish"] }
            ];
        }
        function test_main_action_follows_the_status(d) {
            var view = make({ status: d.tag });
            d.shown.forEach(n => verify(part(view, n).visible, n));
            d.hidden.forEach(n => verify(!part(view, n).visible, n));
        }

        function test_starting_a_planned_book() {
            var view = make({ status: "planned" });
            mouseClick(part(view, "start"));
            compare(page.calls, ["update reading old 3"]);
        }

        function test_unknown_facts_are_left_out() {
            var view = make();
            var labels = part(view, "about").rows.map(r => r.label);
            verify(labels.indexOf("Strony") >= 0);
            verify(labels.indexOf("ISBN") < 0);
            verify(labels.indexOf("Rok wydania") < 0);
        }

        function test_typed_text_is_saved_when_leaving() {
            var view = make();
            mouseClick(part(view, "tab-summary"));
            part(view, "noteText").text = "abc";
            mouseClick(part(view, "tab-notes"));
            compare(page.calls, ["summary abc"]);
            compare(part(view, "noteText").text, "old");
            part(view, "noteText").text = "new";
            mouseClick(part(view, "back"));
            compare(page.calls, ["summary abc", "update reading new 3"]);
        }

        function test_text_left_alone_is_not_saved() {
            var view = make();
            ["summary", "notes", "quotes"].forEach(t => mouseClick(part(view, "tab-" + t)));
            mouseClick(part(view, "back"));
            compare(page.calls, []);
        }

        function test_pace_counts_days_not_sessions() {
            var stats = BookPage.reading([
                { date: "2026-09-01", pageStart: 0, pageEnd: 20, source: "manual" },
                { date: "2026-09-03", pageStart: 20, pageEnd: 60, source: "manual" },
                { date: "2026-09-03", pageStart: 60, pageEnd: 200, source: "completion" }
            ], 120, "2026-09-30");
            compare(stats.days, 2);
            compare(stats.pace, 30);
            compare(stats.finish, "2026-10-04");
            compare(stats.perDay.map(d => d.pages), [20, 180]);
            compare(BookPage.reading([], 120, "2026-09-30").finish, "");
        }

        function test_days_between() {
            compare(BookPage.daysBetween("2026-09-01", "2026-09-01"), 1);
            compare(BookPage.daysBetween("2026-10-20", "2026-11-02"), 14);
            compare(BookPage.daysBetween("", "2026-11-02"), 0);
        }
    }
}
