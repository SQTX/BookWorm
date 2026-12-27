import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtTest
import BookWorm

// Needs the BookWorm module: run through tests/run-qml-tests.sh.
Rectangle {
    id: page
    width: 700
    height: 560
    color: Theme.background


    BookContextMenu {
        id: menu
        parent: page
        bookTitle: "The Left Hand of Darkness"
        pageCount: 340
        currentPage: 120
        rating: 4
    }
    UpdatePageDialog { id: dialog }

    SignalSpy { id: updateSpy; target: menu; signalName: "updatePageRequested" }
    SignalSpy { id: deleteSpy; target: menu; signalName: "deleteRequested" }
    SignalSpy { id: returnSpy; target: menu; signalName: "returnRequested" }
    SignalSpy { id: loanSpy; target: menu; signalName: "loanRequested" }
    SignalSpy { id: savedSpy; target: dialog; signalName: "pageSaved" }
    SignalSpy { id: finishSpy; target: dialog; signalName: "finishRequested" }

    TestCase {
        name: "BookMenu"
        when: windowShown

        function entry(name) {
            for (var i = 0; i < menu.count; ++i)
                if (menu.itemAt(i).objectName === name)
                    return menu.itemAt(i);
            fail("no entry " + name);
        }

        function openMenu(status) {
            menu.status = status;
            menu.popup(page, 20, 20);
            tryCompare(menu, "opened", true);
        }

        function openDialog(from, total) {
            dialog.openFor("The Left Hand of Darkness", from, total);
            tryCompare(dialog, "opened", true);
        }

        function field() { return findChild(dialog.contentItem, "pageField"); }
        function label() { return findChild(dialog.contentItem, "previewLabel").text; }

        function type(text) {
            for (var i = 0; i < text.length; ++i)
                keyClick(text[i]);
        }

        function init() {
            Theme.language = "en";
            [updateSpy, deleteSpy, returnSpy, loanSpy, savedSpy, finishSpy].forEach(s => s.clear());
        }

        function cleanup() {
            menu.close();
            dialog.close();
            tryCompare(menu, "visible", false);
            tryCompare(dialog, "visible", false);
        }

        function test_entries_follow_status_data() {
            return [
                { tag: "reading",   start: false, update: true,  finish: true },
                { tag: "planned",   start: true,  update: false, finish: false },
                { tag: "read",      start: false, update: false, finish: false },
                { tag: "abandoned", start: false, update: false, finish: false }
            ];
        }
        function test_entries_follow_status(d) {
            openMenu(d.tag);
            compare(entry("startReading").visible, d.start);
            compare(entry("updatePage").visible, d.update);
            compare(entry("markAsRead").visible, d.finish);
            ["priority", "loan", "edit", "delete"].forEach(n => verify(entry(n).visible, n));
        }

        function test_summary() {
            openMenu("reading");
            var summary = findChild(entry("header"), "summary");
            compare(summary.text, "page 120 of 340  ·  35%");
            menu.status = "read";
            compare(summary.text, "★★★★☆☆");
        }

        function test_clicks_reach_the_right_action() {
            openMenu("reading");
            mouseClick(entry("updatePage"));
            compare(updateSpy.count, 1);
            compare(deleteSpy.count, 0);
        }

        function test_loan_entry_switches() {
            menu.onLoan = true;
            openMenu("read");
            mouseClick(entry("loan"));
            compare(returnSpy.count, 1);
            compare(loanSpy.count, 0);
            menu.onLoan = false;
        }

        function test_typing_replaces_and_enter_saves() {
            openDialog(120, 340);
            type("145");
            compare(field().text, "145");
            compare(label(), "43%  ·  +25 pages");
            keyClick(Qt.Key_Return);
            compare(savedSpy.count, 1);
            compare(savedSpy.signalArguments[0][0], 145);
        }

        function test_past_the_end_is_not_saved() {
            openDialog(120, 340);
            type("999");
            compare(label(), "This book has 340 pages");
            keyClick(Qt.Key_Return);
            compare(savedSpy.count, 0);
            verify(dialog.visible);
        }

        function test_last_page_offers_finishing() {
            openDialog(120, 340);
            type("340");
            compare(findChild(dialog.contentItem, "finishButton").variant, "primary");
            keyClick(Qt.Key_Return);
            compare(finishSpy.count, 1);
            compare(savedSpy.count, 0);
        }

        function test_finishing_keeps_a_typed_page_data() {
            return [
                { tag: "unknown length", page: 200, total: 0,   typed: "250", saved: 1 },
                { tag: "before the end", page: 200, total: 340, typed: "250", saved: 1 },
                { tag: "not changed",    page: 200, total: 340, typed: "200", saved: 0 },
                { tag: "past the end",   page: 200, total: 340, typed: "999", saved: 0 },
                { tag: "emptied",        page: 200, total: 340, typed: "",    saved: 0 }
            ];
        }
        function test_finishing_keeps_a_typed_page(d) {
            openDialog(d.page, d.total);
            field().text = d.typed;
            mouseClick(findChild(dialog.contentItem, "finishButton"));
            compare(finishSpy.count, 1);
            compare(savedSpy.count, d.saved);
            if (d.saved)
                compare(savedSpy.signalArguments[0][0], Number(d.typed));
        }

        function test_unknown_length_can_be_saved() {
            openDialog(0, 0);
            type("80");
            compare(label(), "+80 pages");
            keyClick(Qt.Key_Return);
            compare(savedSpy.signalArguments[0][0], 80);
        }

        function test_step_then_enter() {
            openDialog(120, 340);
            mouseClick(findChild(dialog.contentItem, "step25"));
            compare(field().text, "145");
            keyClick(Qt.Key_Return);
            compare(savedSpy.signalArguments[0][0], 145);
        }

        function test_correction_in_polish() {
            Theme.language = "pl";
            openDialog(120, 340);
            type("98");
            compare(label(), "29%  ·  korekta: −22 strony");
        }

        function test_polish_page_nouns() {
            Theme.language = "pl";
            compare([1, 2, 5, 12, 22, 25, 112].map(Theme.pages).join(", "),
                    "1 strona, 2 strony, 5 stron, 12 stron, 22 strony, 25 stron, 112 stron");
        }
    }
}
