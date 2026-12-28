import QtQuick
import QtTest
import BookWorm

Item {
    id: root
    width: 1130
    height: 800

    property var calls: []

    function loan(id, title, direction, who, days) {
        return { id: id, bookId: id * 10, title: title, author: "Autor", coverImagePath: "", note: id === 1 ? "oddaje w maju" : "",
                 direction: direction, counterparty: who, loanedOn: "2026-12-01",
                 returnedOn: id === 4 ? "2026-12-20" : "", days: days };
    }

    property QtObject bookController: QtObject { signal booksChanged() }
    property QtObject loans: QtObject {
        signal changed()
        property int lentOutCount: 2
        property int borrowedCount: 1
        function openLoans() {
            return [root.loan(1, "Dune", "lent", "Ania", 1),
                    root.loan(2, "A very long title that goes on and on, and then on for a good while longer than any column could hold it", "lent", "Kasia", 5),
                    root.loan(3, "Solaris", "borrowed", "Aleksandra Kowalska-Nowakowska", 0)];
        }
        function history() { return [root.loan(4, "It", "lent", "Ola", 19)]; }
        function people() { return ["Ania", "Kasia"]; }
        function endLoan(id, date) { root.calls.push("end " + id); return true; }
        function deleteLoan(id) { root.calls.push("delete " + id); return true; }
        function startLoan(book, direction, who, date, note) {
            root.calls.push([book, direction, who, date, note].join("|"));
            return true;
        }
    }

    Component { id: view; LoansView { width: root.width; height: root.height; onBookSelected: id => root.calls.push("open " + id) } }
    Component { id: dialog; LoanDialog {} }

    TestCase {
        name: "LoansView"
        when: windowShown

        function init() { Theme.language = "pl"; root.calls = []; root.width = 1130; }
        function make() {
            var v = createTemporaryObject(view, root);
            v.showHistory = true;
            waitForRendering(v);
            return v;
        }
        function part(v, name) { var p = findChild(v, name); verify(p, name); return p; }

        function test_a_name_too_long_cannot_be_saved() {
            var form = createTemporaryObject(dialog, root);
            form.openFor(7, "Dune", "lent");
            tryCompare(form, "opened", true);
            var field = name => findChild(form.contentItem, name);
            field("person").text = "x".repeat(257);
            compare(field("problem").text, "Imi\u0119 jest za d\u0142ugie (do 256 znak\u00F3w)");
            mouseClick(field("save"));
            form.save();
            compare(root.calls, []);
            verify(form.opened);
            field("person").text = "x".repeat(256);
            compare(field("problem").text, "");
            mouseClick(field("save"));
            compare(root.calls.length, 1);
        }

        function test_cards_are_equal_data() {
            return [{ tag: "wide", width: 1130 }, { tag: "narrow", width: 640 }];
        }
        function test_cards_are_equal(d) {
            root.width = d.width;
            var v = make();
            var first = part(v, "loan-1");
            verify(first.width > 200);
            for (var id = 2; id <= 4; id++) {
                fuzzyCompare(part(v, "loan-" + id).width, first.width, 1);
                compare(part(v, "loan-" + id).height, first.height);
            }
        }
        function test_cover_opens_the_book() {
            mouseClick(part(make(), "cover-10"));
            compare(root.calls, ["open 10"]);
        }
        function test_returning_a_book() {
            mouseClick(part(make(), "return-1"));
            compare(root.calls, ["end 1"]);
        }
        function test_deleting_history_asks_first() {
            var v = make();
            mouseClick(part(v, "delete-4"));
            compare(root.calls, []);
            part(v, "deleteConfirm").accept();
            compare(root.calls, ["delete 4"]);
        }

        function openDialog() {
            var d = createTemporaryObject(dialog, root);
            d.openFor(7, "Diuna", "borrowed");
            tryCompare(d, "opened", true);
            return d;
        }
        function test_recording_a_loan() {
            var d = openDialog();
            var today = Qt.formatDate(new Date(), "yyyy-MM-dd");
            mouseClick(findChild(d.contentItem, "save"));
            compare(root.calls, []);
            findChild(d.contentItem, "person").text = " Ola ";
            mouseClick(findChild(d.contentItem, "save"));
            compare(root.calls, ["7|borrowed|Ola|" + today + "|"]);
        }
        function test_loan_date_must_be_real_and_not_ahead() {
            var d = openDialog();
            findChild(d.contentItem, "person").text = "Ola";
            for (var bad of ["45-13-2026", "", "31-12-2099"]) {
                findChild(d.contentItem, "date").text = bad;
                mouseClick(findChild(d.contentItem, "save"));
                compare(root.calls, [], bad);
            }
            findChild(d.contentItem, "date").text = "01-12-2026";
            mouseClick(findChild(d.contentItem, "save"));
            compare(root.calls, ["7|borrowed|Ola|2026-12-01|"]);
        }
        function test_dialog_fields_are_equal() {
            var d = openDialog();
            waitForRendering(d.contentItem);
            fuzzyCompare(findChild(d.contentItem, "date").width, findChild(d.contentItem, "person").width, 1);
        }
    }
}
