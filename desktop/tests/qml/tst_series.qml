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
        function getBooksWithSeries() {
            return [Object.assign(page.book(20, "read", 5), { series: "Fundacja" }),
                    Object.assign(page.book(40, "planned", 0), { series: "" }),
                    Object.assign(page.book(1, "read", 0), { series: "Diuna" })];
        }
        function setSeriesBooks(oldName, name, ids) {
            page.calls.push([oldName, name, ids.join(",")].join("|"));
            return true;
        }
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
        function test_picker_order() {
            function b(id, title, author, series) { return { id: id, title: title, author: author, series: series }; }
            var books = [b(1, "Zorza", "Inny", ""), b(2, "Wydma", "Herbert", ""), b(3, "Diuna", "Herbert", "Diuna"),
                         b(4, "Autostrada", "Inny", "Trasy")];
            compare(Series.pickable(books, "Diuna", "").map(x => x.id), [3, 2, 4, 1]);
            compare(Series.pickable(books, "", "").map(x => x.id), [4, 3, 2, 1]);
            compare(Series.pickable(books, "Diuna", " herb ").map(x => x.id), [3, 2]);
            compare(Series.pickable(books, "", "tras").map(x => x.id), [4]);
        }

        function openDialog(v, button) {
            mouseClick(findChild(v, button));
            var d = findChild(v, "seriesForm");
            tryCompare(d, "opened", true);
            waitForRendering(d.contentItem);
            return d;
        }
        function pick(d, id) {
            var tile = findChild(d.contentItem, "pick-" + id);
            verify(tile, "pick-" + id);
            mouseClick(tile);
        }
        function test_add_and_remove_books() {
            var d = openDialog(make(), "edit-series-1");
            compare(findChild(d.contentItem, "name").text, "Fundacja");
            pick(d, 40);
            pick(d, 20);
            mouseClick(findChild(d.contentItem, "save"));
            compare(page.calls, ["Fundacja|Fundacja|40"]);
        }
        function test_search_keeps_what_was_picked() {
            var d = openDialog(make(), "edit-series-1");
            pick(d, 40);
            findChild(d.contentItem, "search").text = "T1";
            mouseClick(findChild(d.contentItem, "save"));
            compare(page.calls, ["Fundacja|Fundacja|20,40"]);
        }
        function test_new_series_needs_a_free_name_and_a_book() {
            var d = openDialog(make(), "newSeries");
            var name = findChild(d.contentItem, "name"), save = findChild(d.contentItem, "save");
            name.text = " Nowa ";
            mouseClick(save);
            compare(page.calls, []);
            pick(d, 40);
            name.text = "diuna";
            mouseClick(save);
            compare(page.calls, []);
            name.text = " Nowa ";
            mouseClick(save);
            compare(page.calls, ["|Nowa|40"]);
        }
        function test_picker_tiles_are_equal() {
            var d = openDialog(make(), "newSeries");
            fuzzyCompare(findChild(d.contentItem, "pick-40").width, findChild(d.contentItem, "pick-1").width, 1);
            fuzzyCompare(findChild(d.contentItem, "name").width, findChild(d.contentItem, "search").width, 1);
        }
        function test_cover_opens_the_book() {
            mouseClick(findChild(make(), "cover-20"));
            compare(page.calls, [20]);
        }
    }
}
