import QtQuick
import QtTest
import BookWorm

// The overview without its charts, which need a full QApplication: the panels of
// a row have to be the same size.
Item {
    id: page
    width: 1130; height: 900

    QtObject {
        id: statsProvider
        signal dataChanged()
        function refresh() { dataChanged(); }
        property int selectedYear: 0
        property int totalBooks: 105
        property int totalBooksRead: 59
        property int totalPagesRead: 19809
        property real averagePagesPerBook: 375.2
        property real averageRating: 4.66
        property var statusDistribution: ({ read: 59, reading: 17, planned: 29 })
        property var genreDistribution: [{ genre: "Adventurous, Fantasy", count: 15 }, { genre: "Horror", count: 4 }]
        property var booksPerYear: [
            { year: 2026, count: 9, totalPages: 3180, avgPages: 353, avgRating: 4.4 },
            { year: 2025, count: 10, totalPages: 4276, avgPages: 428, avgRating: 4.8 }]
        property var booksPerMonthCurrentYear: []
        property var booksPerMonthPreviousYear: []
        property var topAuthors: [{ author: "Stephen King", count: 5, avgRating: 4.4 }]
        property var ratingDistribution: [6, 5, 4, 3, 2, 1].map(r => ({ rating: r, count: r * 2 }))
    }

    Column {
        id: overview
        x: Theme.pageMargin
        width: page.width - 2 * Theme.pageMargin
        spacing: Theme.spacingLarge
        StatisticsSummary { width: parent.width; year: 2026 }
        StatisticsLists { width: parent.width }
    }

    TestCase {
        name: "StatisticsOverview"
        when: windowShown

        function init() {
            Theme.language = "pl";
            page.width = 1130;
            wait(20);
        }

        function find(name) {
            var item = findChild(overview, name);
            verify(item !== null, name);
            return item;
        }

        function test_panels_of_a_row_are_equal_data() {
            var rows = { cards: ["totalBooks", "booksRead", "pagesRead", "averagePages"],
                         year: ["yearBooks", "yearPages"], shares: ["library", "ratings"],
                         lists: ["authors", "yearly"] };
            var out = [];
            for (var width of [1130, 836])
                for (var key in rows)
                    out.push({ tag: key + " at " + width, width: width, names: rows[key] });
            return out;
        }
        function test_panels_of_a_row_are_equal(d) {
            page.width = d.width;
            wait(50);
            var first = find(d.names[0]);
            verify(first.width > 100 && first.height > 50);
            for (var i = 1; i < d.names.length; i++) {
                var next = find(d.names[i]);
                fuzzyCompare(next.width, first.width, 1);
                fuzzyCompare(next.height, first.height, 1);
                compare(next.mapToItem(page, 0, 0).y, first.mapToItem(page, 0, 0).y);
            }
            var last = find(d.names[d.names.length - 1]);
            fuzzyCompare(first.mapToItem(page, 0, 0).x, Theme.pageMargin, 1);
            fuzzyCompare(last.mapToItem(page, last.width, 0).x, page.width - Theme.pageMargin, 1);
        }

        function test_status_names_fit_a_narrow_window() {
            page.width = 836;
            wait(50);
            for (var status of ["read", "reading", "planned"])
                verify(!find("status-" + status).truncated, status);
        }

        function test_the_library_adds_up() {
            compare(find("libraryNoun").text, "książek");
            compare(find("libraryTotal").text, "105");
            compare(find("share-read").text, "59");
            compare(find("percent-read").text, "56%");
            compare(find("percent-reading").text, "16%");
            compare(find("percent-planned").text, "28%");
        }

        function test_numbers_follow_the_language() {
            compare(find("averageRating").text, "4,7");
            compare(Theme.number(4.66, 1), "4,7");
            compare(Theme.number(19809).replace(/\s/g, "_"), "19_809");
            Theme.language = "en";
            compare(find("averageRating").text, "4.7");
            compare(Theme.number(19809), "19,809");
        }
    }
}
