import QtQuick
import QtTest
import BookWorm

// The lending page reads as a table: who has a book is always in the same place.
Item {
    id: root
    width: 1000
    height: 700

    function loan(id, title, direction, who, days) {
        return { id: id, title: title, author: "Autor", coverImagePath: "", note: "",
                 direction: direction, counterparty: who, loanedOn: "2026-12-01",
                 returnedOn: "2026-12-20", days: days };
    }

    property QtObject bookController: QtObject { signal booksChanged() }
    property QtObject loans: QtObject {
        signal changed()
        property int lentOutCount: 2
        property int borrowedCount: 1
        function openLoans() {
            return [root.loan(1, "Dune", "lent", "Ania", 1),
                    root.loan(2, "A very long title that goes on and on, and then on for a good while longer than any column could hold it", "lent", "Kasia", 5),
                    root.loan(3, "Solaris", "borrowed", "Aleksandra Kowalska-Nowakowska", 5)];
        }
        function history() { return [root.loan(4, "It", "lent", "Ola", 19)]; }
    }

    LoansView { id: view; anchors.fill: parent }

    TestCase {
        name: "LoansView"
        when: windowShown

        function all(item, name, out) {
            if (item.objectName === name && item.visible)
                out.push(item);
            for (var i = 0; i < item.children.length; ++i)
                all(item.children[i], name, out);
            return out;
        }

        function test_people_line_up_data() {
            return [{ tag: "wide", width: 1000 }, { tag: "narrow", width: 640 }];
        }
        function test_people_line_up(d) {
            Theme.language = "pl";
            view.showHistory = true;
            root.width = d.width;
            wait(100);
            var people = all(view, "person", []);
            compare(people.length, 4);
            var xs = people.map(p => Math.round(p.mapToItem(view, 0, 0).x));
            compare(xs, [xs[0], xs[0], xs[0], xs[0]]);
        }
    }
}
