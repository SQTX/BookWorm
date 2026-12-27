import QtQuick
import QtTest
import BookWorm
import "../../qml/logic/series.js" as Series

Item {
    id: page
    width: 1130
    height: 900

    property var calls: []

    function book(id, status, rating, endDate) {
        return { id: id, title: "T" + id, author: "Herbert", status: status, rating: rating,
                 endDate: endDate || "", coverImagePath: "" };
    }

    property QtObject bookController: QtObject {
        signal booksChanged()
        function getSeriesList() {
            return [
                { name: "Diuna", total: 9, read: 2, books: [1, 2, 3, 4, 5, 6, 7, 8, 9].map(
                    n => page.book(n, n < 3 ? "read" : "planned", 0)) },
                { name: "Fundacja", total: 1, read: 1, books: [page.book(20, "read", 5)] },
                { name: "Roboty", total: 1, read: 0, books: [page.book(30, "reading", 0)] }
            ];
        }
    }

    Component {
        id: view
        SeriesView { width: page.width; height: page.height; onBookSelected: id => page.calls.push(id) }
    }

    TestCase {
        name: "Series"
        when: windowShown

        function init() { Theme.language = "pl"; page.calls = []; }
        function make() { var v = createTemporaryObject(view, page); waitForRendering(v); return v; }

        function test_order_follows_the_reading() {
            var sorted = Series.ordered([
                page.book(1, "planned", 0), page.book(2, "read", 4, "2026-03-01"),
                page.book(3, "reading", 0), page.book(4, "read", 5, "2025-03-01"), page.book(5, "abandoned", 0)
            ]);
            compare(sorted.map(b => b.id), [4, 2, 3, 1, 5]);
        }
        function test_average_skips_unrated() {
            compare(Series.averageRating([page.book(1, "read", 4), page.book(2, "read", 5), page.book(3, "read", 0)]), 4.5);
            compare(Series.averageRating([page.book(1, "planned", 0)]), 0);
        }

        function test_cards_are_equal() {
            var v = make();
            var first = findChild(v, "series-0"), second = findChild(v, "series-1"), third = findChild(v, "series-2");
            fuzzyCompare(first.width, second.width, 1);
            fuzzyCompare(first.width, third.width, 1);
            compare(first.height, second.height);
            compare(first.y, second.y);
        }
        function test_cover_opens_the_book() {
            mouseClick(findChild(make(), "cover-20"));
            compare(page.calls, [20]);
        }
    }
}
