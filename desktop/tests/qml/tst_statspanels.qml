import QtQuick
import QtTest
import BookWorm

TestCase {
    name: "StatisticsPanels"
    when: windowShown
    width: 800; height: 600
    visible: true

    Component { id: summary; YearSummary { width: 700 } }
    Component { id: ranked; RankedBars { width: 400; title: "T"; emptyText: "nothing" } }

    function init() { Theme.language = "pl"; }

    function test_summary_shows_both_years() {
        var s = createTemporaryObject(summary, this, { year: 2026,
            booksPerYear: [{ year: 2026, count: 9, totalPages: 3180 }, { year: 2025, count: 10, totalPages: 4276 }] });
        compare(findChild(s, "booksTitle").text, "Książki w 2026");
        compare(findChild(s, "books").text, "9");
        compare(findChild(s, "previousBooks").text, "10");
        compare(findChild(s, "pagesTitle").text, "Strony w 2026");
        compare(findChild(s, "pages").text.replace(/\s/g, ""), "3180");
        compare(findChild(s, "previousPages").text.replace(/\s/g, ""), "4276");
        // Bars share one scale: the larger year fills its track.
        waitForRendering(s);
        var now = findChild(s, "booksBar"), before = findChild(s, "previousBooksBar");
        fuzzyCompare(before.width, before.parent.width, 1);
        fuzzyCompare(now.width, now.parent.width * 0.9, 1);
        verify(s.implicitHeight > 0);
    }

    function test_bars_are_in_proportion() {
        var r = createTemporaryObject(ranked, this, { rows: [
            { label: "King", count: 4, note: "4.4 \u2605" }, { label: "Asimov", count: 1, note: "" }, { label: "None", count: 0, note: "" }] });
        waitForRendering(r);
        var full = findChild(r, "fill0"), quarter = findChild(r, "fill1");
        tryVerify(function () { return full.width > 0 && full.width === full.parent.width; });
        tryVerify(function () { return Math.abs(quarter.width - full.width / 4) < 1; });
        compare(findChild(r, "fill2").width, 0);
        verify(!findChild(r, "empty").visible);
    }

    function test_no_rows_says_so() {
        var r = createTemporaryObject(ranked, this, { rows: [] });
        verify(findChild(r, "empty").visible);
        compare(findChild(r, "empty").text, "nothing");
    }
}
