import QtQuick
import QtTest
import QtQuick.Controls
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
        function updateSummary(id, text) { page.calls.push("summary " + text); return page.refusal; }
        function updateReview(id, text) { page.calls.push("review " + text); return page.refusal; }
        function updateNotes(id, text) { page.calls.push("notes " + text); return page.refusal; }
        function updateBook(data) { page.calls.push("update " + data.status + " " + data.notes + " " + data.readCount); return true; }
        function saveBook(data, isNew) {
            page.calls.push("save " + data.id + " " + data.title + " " + isNew);
            if (page.refusal === "")
                page.book = data;
            return page.refusal;
        }
        function updateReadingProgress(id, p) { page.calls.push("progress " + p); }
        function markAsRead(id, rating, review) { page.calls.push("read " + rating + " " + review); return page.refusal; }
        function addQuote(id, text, p) {
            page.calls.push("quote " + text + " " + p);
            if (page.refusal === "")
                page.quotes = [{ id: 1, quote: text, page: p }];
            return page.refusal;
        }
        function addHighlight(id, title, p, note) { page.calls.push("highlight " + title + " " + p + " " + note); return page.refusal; }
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
            compare(page.calls, ["summary abc", "notes new"]);
        }

        function addEntry(view, kind) {
            mouseClick(part(view, "tab-" + kind));
            var dialog = part(view, "addNote");
            dialog.openFor(kind);
            tryCompare(dialog, "opened", true);
            return dialog;
        }
        function test_a_failed_entry_keeps_the_dialog_data() {
            return [
                { tag: "quotes", call: "quote long 12", key: "Failed to add quote",
                  pl: "Nie uda\u0142o si\u0119 doda\u0107 cytatu" },
                { tag: "highlights", call: "highlight T 12 long",
                  key: "The highlight title is too long (up to 256 characters)",
                  pl: "Nazwa fragmentu jest za d\u0142uga (do 256 znak\u00F3w)" }
            ];
        }
        function test_a_failed_entry_keeps_the_dialog(d) {
            var view = make();
            var dialog = addEntry(view, d.tag);
            var field = name => findChild(dialog.contentItem, name);
            field("entryTitle").text = "T";
            field("entryText").text = "long";
            field("entryPage").text = "12";
            page.refusal = d.key;
            mouseClick(field("entrySave"));
            compare(page.calls, [d.call]);
            wait(300);
            verify(dialog.opened);
            compare(field("entryTitle").text, "T");
            compare(field("entryText").text, "long");
            compare(field("entryPage").text, "12");
            verify(field("problem").visible);
            compare(field("problem").text, d.pl);
            Theme.language = "en";
            compare(field("problem").text, d.key);

            page.refusal = "";
            mouseClick(field("entrySave"));
            compare(page.calls, [d.call, d.call]);
            tryCompare(dialog, "visible", false);
            dialog.openFor(d.tag);
            compare(field("problem").text, "");
        }

        function test_a_highlight_title_too_long_cannot_be_added() {
            var view = make();
            var dialog = addEntry(view, "highlights");
            var field = name => findChild(dialog.contentItem, name);
            field("entryTitle").text = "x".repeat(257);
            compare(field("problem").text, "Nazwa fragmentu jest za d\u0142uga (do 256 znak\u00F3w)");
            mouseClick(field("entrySave"));
            compare(page.calls, []);
            field("entryTitle").text = "x".repeat(256);
            compare(field("problem").text, "");
            mouseClick(field("entrySave"));
            compare(page.calls.length, 1);
        }

        function test_a_failed_text_stays_data() {
            return [{ tag: "summary", saved: "" }, { tag: "review", saved: "" }, { tag: "notes", saved: "old" }];
        }
        function test_a_failed_text_stays(d) {
            var view = make({ status: "read" });
            mouseClick(part(view, "tab-" + d.tag));
            part(view, "noteText").text = "abc";
            page.refusal = "Failed to update book";
            var left = 0;
            view.back.connect(() => left++);
            waitForRendering(view);

            // Every way out of the text keeps it on the screen.
            mouseClick(part(view, "tab-quotes"));
            compare(page.calls.length, 1);
            compare(part(view, "notes").tab, d.tag);
            mouseClick(part(view, "back"));
            compare(left, 0);
            // Scrolled away by now, to show the reason.
            part(view, "edit").clicked();
            verify(!part(view, "editForm").visible);
            verify(!view.mayLeave());
            view.loadData();
            compare(part(view, "noteText").text, "abc");
            compare(page.calls.length, 4);
            page.calls.forEach(call => compare(call, d.tag + " abc"));

            verify(part(view, "noteProblem").visible);
            compare(part(view, "noteProblem").text, "Nie uda\u0142o si\u0119 zapisa\u0107 ksi\u0105\u017Cki");
            Theme.language = "en";
            compare(part(view, "noteProblem").text, "Failed to update book");

            page.refusal = "";
            page.calls = [];
            part(view, "back").clicked();
            compare(page.calls, [d.tag + " abc"]);
            compare(left, 1);
            compare(part(view, "noteProblem").text, "");
        }

        // The reason is below the fold in a small window.
        function test_a_refused_way_out_shows_the_reason() {
            page.height = 500;
            var view = make();
            part(view, "notes").select("summary");
            part(view, "noteText").text = "abc";
            waitForRendering(view);
            page.refusal = "Failed to update book";
            verify(!view.mayLeave());
            waitForRendering(view);
            var problem = part(view, "noteProblem");
            var bottom = problem.mapToItem(view, 0, problem.height).y;
            page.height = 900;
            verify(bottom > 0 && bottom <= 500, bottom);
        }

        // A book deleted elsewhere can never be saved; there has to be a way out.
        function test_unsaved_text_can_be_discarded() {
            var view = make();
            mouseClick(part(view, "tab-notes"));
            verify(!part(view, "noteDiscard").visible);
            part(view, "noteText").text = "abc";
            page.refusal = "Book not found";
            verify(!view.mayLeave());
            waitForRendering(view);
            verify(part(view, "noteDiscard").visible);
            part(view, "noteDiscard").clicked();
            compare(part(view, "noteText").text, "old");
            compare(part(view, "noteProblem").text, "");
            page.calls = [];
            verify(view.mayLeave());
            compare(page.calls, []);
        }

        // After a restore the number of the book may be another book's.
        function test_an_abandoned_page_saves_nothing() {
            var view = details.createObject(page);
            waitForRendering(view);
            mouseClick(part(view, "tab-notes"));
            part(view, "noteText").text = "abc";
            view.abandon();
            view.destroy();
            wait(0);
            compare(page.calls, []);
        }

        function test_a_failed_finish_keeps_the_review() {
            var view = make();
            var dialog = part(view, "markAsReadDialog");
            mouseClick(part(view, "finish"));
            tryCompare(dialog, "opened", true);
            var field = name => findChild(dialog.contentItem, name);
            field("finishReview").text = "good";
            mouseClick(field("star-5"));
            var ok = findChild(dialog.footer, "finishButtons").standardButton(DialogButtonBox.Ok);
            page.refusal = "Failed to update book";
            mouseClick(ok);
            compare(page.calls, ["read 5 good"]);
            wait(300);
            verify(dialog.opened);
            compare(field("finishReview").text, "good");
            compare(dialog.rating, 5);
            verify(field("problem").visible);
            compare(field("problem").text, "Nie uda\u0142o si\u0119 zapisa\u0107 ksi\u0105\u017Cki");
            Theme.language = "en";
            compare(field("problem").text, "Failed to update book");

            page.refusal = "";
            page.book = Object.assign({}, page.book, { status: "read" });
            mouseClick(ok);
            compare(page.calls, ["read 5 good", "read 5 good"]);
            tryCompare(dialog, "visible", false);
            compare(view.bookData.status, "read");
            dialog.open();
            compare(field("finishReview").text, "");
            compare(field("problem").text, "");
            dialog.reject();
            compare(page.calls.length, 2);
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
