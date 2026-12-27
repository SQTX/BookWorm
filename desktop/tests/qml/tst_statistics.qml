import QtQuick
import QtTest
import "../../qml/logic/statistics.js" as Stats

TestCase {
    name: "Statistics"

    function names(genres) { return genres.map(function (g) { return g.genre + ":" + g.count; }).join("|"); }

    function test_genres_data() {
        return [
            { tag: "each genre of a book counts", rows: [["Adventurous, Fantasy", 10], ["Fantasy", 5], ["Adventurous", 1]],
              out: "Fantasy:15|Adventurous:11" },
            { tag: "two names of one genre", rows: [["Science Fiction", 9], ["Adventurous, Sci-fi", 4], ["sci-fi", 1]],
              out: "Science Fiction:14|Adventurous:4" },
            { tag: "one book is counted once", rows: [["Sci-fi, Science Fiction", 2]], out: "Science Fiction:2" },
            { tag: "case and spaces", rows: [["Horror", 3], [" horror ", 2]], out: "Horror:5" },
            { tag: "stray commas", rows: [["Horror,, ", 1]], out: "Horror:1" },
            { tag: "ties are alphabetical", rows: [["B", 2], ["A", 2]], out: "A:2|B:2" },
            { tag: "names that objects already have", rows: [["constructor", 1]], out: "constructor:1" },
            { tag: "nothing", rows: [], out: "" }
        ];
    }
    function test_genres(d) {
        compare(names(Stats.genres(d.rows.map(function (r) { return { genre: r[0], count: r[1] }; }))), d.out);
    }

    function test_leading_genres() {
        compare(Stats.leadingGenres([{ genre: "A", count: 3 }, { genre: "B", count: 3 }, { genre: "C", count: 1 }]), "A, B");
        compare(Stats.leadingGenres([{ genre: "A", count: 3 }, { genre: "B", count: 1 }]), "A");
        // A long tie says nothing about taste, so it is cut.
        compare(Stats.leadingGenres([{ genre: "A", count: 1 }, { genre: "B", count: 1 }, { genre: "C", count: 1 }]), "A, B\u2026");
        compare(Stats.leadingGenres([]), "");
    }

    function test_shares_data() {
        return [
            { tag: "in reading order, empty ones left out", counts: { planned: 1, read: 3, reading: 0 },
              out: "read:3:75|planned:1:25" },
            { tag: "percents add up to a hundred", counts: { read: 1, reading: 1, planned: 1 },
              out: "read:1:34|reading:1:33|planned:1:33" },
            { tag: "abandoned books count too", counts: { read: 1, abandoned: 1 }, out: "read:1:50|abandoned:1:50" },
            { tag: "nothing", counts: { read: 0 }, out: "" }
        ];
    }
    function test_shares(d) {
        compare(Stats.shares(d.counts).map(s => [s.status, s.count, s.percent].join(":")).join("|"), d.out);
    }
    function test_shares_make_a_full_circle() {
        var s = Stats.shares({ read: 59, reading: 17, planned: 29 });
        compare(s[0].from, 0);
        fuzzyCompare(s[1].from, s[0].sweep, 0.001);
        fuzzyCompare(s[2].from + s[2].sweep, 360, 0.001);
    }

    function test_year_against_the_one_before() {
        var rows = [{ year: 2026, count: 9, totalPages: 3180 }, { year: 2025, count: 10, totalPages: 4276 }];
        var y = Stats.yearComparison(rows, 2026);
        compare([y.books, y.pages, y.previousBooks, y.previousPages], [9, 3180, 10, 4276]);
        y = Stats.yearComparison(rows, 2025);
        compare([y.books, y.pages, y.previousBooks, y.previousPages], [10, 4276, 0, 0]);
        y = Stats.yearComparison([], 2026);
        compare([y.books, y.pages, y.previousBooks, y.previousPages], [0, 0, 0, 0]);
    }

    // Every label on the axis has to be a whole number, or two lines read the same.
    function test_axis_has_whole_steps() {
        for (var most = 0; most <= 130; most++) {
            var axis = Stats.countAxis(most);
            var step = axis.max / (axis.ticks - 1);
            compare(step, Math.floor(step), "step for " + most);
            verify(axis.max >= Math.max(1, most), "room for " + most);
            verify(axis.ticks >= 2 && axis.ticks <= 7, "ticks for " + most);
        }
    }
}
