import QtQuick
import QtTest
import BookWorm

// What the pages say when there is nothing to list, in the space the smallest
// window and a full screen leave them. Statistics are not here: their charts
// need more than the test runner has. Run through tests/run-qml-tests.sh.
Item {
    id: page
    width: 835
    height: 600

    ListModel { id: none }

    property QtObject bookController: QtObject {
        property var model: none
        property var priorityModel: none
        property var standardModel: none
        property var readingModel: none
        property var plannedModel: none
        property var readModel: none
        property var abandonedModel: none
        property string filterStatus: ""
        property string searchQuery: ""
        property int filterYear: 0
        property string filterYearMode: "finish"
        property string sortMode: "default"
        property bool priorityEnabled: true
        property int filterMinRating: 0
        property string filterTag: ""
        property var years: [2026, 2025]
        signal booksChanged()
        function getAvailableYears() { return years; }
        function getAllGenres() { return []; }
        function getAllTags() { return ["classic", "poetry"]; }
        function getTypeDistribution() { return {}; }
        function getChallenges() { return []; }
        function getSeriesList() { return []; }
        function getBooksWithSeries() { return []; }
    }
    property QtObject syncManager: QtObject {
        property bool enabled: false
        property bool busy: false
    }
    property QtObject achievements: QtObject {
        property int unlockedCount: 0
        property int totalCount: 0
        signal changed()
        function entries() { return []; }
    }
    property QtObject loans: QtObject {
        signal changed()
        property var past: []
        function openLoans() { return []; }
        function history() { return past; }
        function people() { return []; }
    }

    Component { id: library; BookListView { anchors.fill: parent } }
    Component { id: table; BookTableView { anchors.fill: parent } }
    Component { id: challenges; ChallengesView { anchors.fill: parent } }
    Component { id: series; SeriesView { anchors.fill: parent } }
    Component { id: achieved; AchievementsView { anchors.fill: parent } }
    Component { id: lending; LoansView { anchors.fill: parent } }
    Component { id: seriesDialog; SeriesDialog {} }

    TestCase {
        name: "EmptyStates"
        when: windowShown

        readonly property var views: ({ library: library, table: table, challenges: challenges, series: series,
                                        achievements: achieved, lending: lending })

        function init() {
            Theme.language = "en";
            page.width = 835;
            page.height = 600;
            for (var name of ["filterStatus", "searchQuery", "filterTag"])
                bookController[name] = "";
            bookController.filterYear = 0;
            bookController.filterMinRating = 0;
            bookController.sortMode = "default";
            bookController.years = [2026, 2025];
            loans.past = [];
        }

        function all(item, test, found) {
            found = found || [];
            if (!item.visible)
                return found;
            if (test(item))
                found.push(item);
            for (var child of item.children)
                all(child, test, found);
            return found;
        }
        function emptyOf(view) {
            var hits = all(view, i => i.actionText !== undefined && i.compact !== undefined);
            compare(hits.length, 1);
            return hits[0];
        }
        function boxOf(item) {
            var p = item.mapToItem(page, 0, 0);
            return { left: p.x, top: p.y, right: p.x + item.width, bottom: p.y + item.height };
        }
        // What is left of the page after everything around the item that clips.
        function windowOnto(item) {
            var box = boxOf(page);
            for (var i = item.parent; i && i !== page; i = i.parent) {
                if (!i.clip)
                    continue;
                var b = boxOf(i);
                box = { left: Math.max(box.left, b.left), top: Math.max(box.top, b.top),
                        right: Math.min(box.right, b.right), bottom: Math.min(box.bottom, b.bottom) };
            }
            return box;
        }
        function verifySeen(item, what) {
            var box = boxOf(item), seen = windowOnto(item);
            verify(item.width > 0 && item.height > 0, what);
            verify(box.left >= seen.left - 1 && box.right <= seen.right + 1
                   && box.top >= seen.top - 1 && box.bottom <= seen.bottom + 1,
                   what + ": " + JSON.stringify(box) + " in " + JSON.stringify(seen));
        }
        function partsOf(empty) {
            return all(empty, i => (i.text !== undefined && i.text !== "") || i.radius === 27);
        }
        // As far from the header or the filters as from the bottom of the page.
        function verifyInTheMiddle(view, empty) {
            var parts = partsOf(empty), inside = all(empty, i => true);
            var above = all(view, i => i.text !== undefined && i.text !== "" && !inside.includes(i))
                        .reduce((most, i) => Math.max(most, boxOf(i).bottom), 0);
            var top = boxOf(parts[0]).top, bottom = boxOf(parts[parts.length - 1]).bottom;
            verify(above > 0 && above < top, "above: " + above + ", message: " + top);
            fuzzyCompare((top + bottom) / 2, (above + page.height) / 2, 12);
        }
        function button(item, label) {
            var hits = all(item, i => i.variant !== undefined && i.text === label);
            verify(hits.length > 0, label);
            return hits[hits.length - 1];
        }

        function test_the_whole_message_is_visible_data() {
            var rows = [];
            for (var name in views)
                for (var language of ["pl", "en"])
                    for (var size of [[835, 600], [1855, 1080]])
                        for (var filtered of name === "library" || name === "table" ? [false, true] : [false])
                            rows.push({ tag: [name, language, size[0], filtered ? "filtered" : "empty"].join(" "),
                                        view: name, language: language, size: size, filtered: filtered });
            return rows;
        }
        function test_the_whole_message_is_visible(d) {
            Theme.language = d.language;
            page.width = d.size[0];
            page.height = d.size[1];
            var view = createTemporaryObject(views[d.view], page);
            if (d.filtered)
                bookController.filterStatus = "abandoned";
            wait(50);
            var empty = emptyOf(view), parts = partsOf(empty);
            verify(parts.length >= 3);
            for (var part of parts)
                verifySeen(part, d.view + " " + (part.text || "icon"));
            if (d.filtered)
                compare(empty.title, Theme.tr("No books match your search"));
            verifyInTheMiddle(view, empty);
            // The empty list itself is gone and takes none of the area.
            compare(empty.parent.children.filter(i => i.visible && i.contentY !== undefined).length, 0);
            // One line of filters where there is room for one.
            if (d.view === "library" || d.view === "table") {
                var chip = all(view, i => i.selected !== undefined && i.text === Theme.tr("Abandoned"))[0];
                var field = all(view, i => i.placeholderText !== undefined)[0];
                compare(boxOf(chip).top > boxOf(field).bottom, page.width < 1000);
            }
            // In the middle, and nothing of the page reaches past its edge.
            fuzzyCompare(empty.mapToItem(page, empty.width / 2, 0).x, page.width / 2, 1);
            for (var control of all(view, i => i.variant !== undefined || i.accent !== undefined
                                               && i.selected !== undefined || i.displayText !== undefined))
                verify(boxOf(control).right <= page.width, "cut off: " + control);
        }

        function test_filters_follow_the_width_data() { return [{ tag: "library" }, { tag: "table" }]; }
        function test_filters_follow_the_width(d) {
            Theme.language = "pl";
            page.width = 1400;
            var view = createTemporaryObject(views[d.tag], page);
            for (var width of [1400, 835, 1400, 835]) {
                page.width = width;
                wait(20);
                var chip = all(view, i => i.selected !== undefined && i.text === "Porzucone")[0];
                var field = all(view, i => i.placeholderText !== undefined)[0];
                compare(boxOf(chip).top > boxOf(field).bottom, width === 835);
                verify(boxOf(chip).right <= width - Theme.pageMargin + 1);
                compare(Math.round(all(view, i => i.variant === "primary")
                                   .reduce((most, i) => Math.max(most, boxOf(i).right), 0)), width - Theme.pageMargin);
            }
        }

        function test_a_low_window_scrolls_data() {
            return ["library", "table", "series", "achievements", "challenges", "lending"].map(n => ({ tag: n }));
        }
        function test_a_low_window_scrolls(d) {
            page.height = 220;
            var view = createTemporaryObject(views[d.tag], page);
            wait(50);
            var parts = partsOf(emptyOf(view));
            verify(boxOf(parts[0]).top >= windowOnto(parts[0]).top - 1, "starts above the visible area");
            var last = parts[parts.length - 1];
            if (d.tag === "library" || d.tag === "table")
                page.height = 300;   // Room for the button below the filters.
            for (var i = last.parent; i && i !== page; i = i.parent) {
                if (i.contentY !== undefined && i.contentHeight > i.height)
                    i.contentY = i.contentHeight - i.height;
            }
            verifySeen(last, "bottom");
        }

        function test_returned_loans_do_not_meet_the_message_data() {
            return [{ tag: "900", size: [835, 600] }, { tag: "1920", size: [1855, 1080] }, { tag: "low", size: [835, 220] }];
        }
        function test_returned_loans_do_not_meet_the_message(d) {
            page.width = d.size[0];
            page.height = d.size[1];
            loans.past = [{ id: 1, bookId: 7, title: "Solaris", author: "Lem", direction: "lent", counterparty: "Ann",
                            loanedOn: "2026-10-01", returnedOn: "2026-11-01", note: "", days: 31, coverImagePath: "" }];
            var view = createTemporaryObject(lending, page);
            wait(50);
            var empty = emptyOf(view);
            if (d.tag !== "low")
                verifyInTheMiddle(view, empty);
            view.showHistory = true;
            wait(50);
            var parts = partsOf(empty), returned = all(view, i => i.text !== undefined && i.text.startsWith("Returned"));
            compare(returned.length, 1);
            verify(boxOf(returned[0]).top >= boxOf(parts[parts.length - 1]).bottom, "overlap");
            view.showHistory = false;
            wait(50);
            if (d.tag !== "low")
                verifyInTheMiddle(view, empty);
        }

        function test_no_book_for_a_series() {
            var dialog = createTemporaryObject(seriesDialog, page);
            dialog.openFor("");
            tryCompare(dialog, "opened", true);
            for (var part of partsOf(emptyOf(dialog.contentItem)))
                verifySeen(part, part.text);
        }

        function select(view, name) {
            var hit = findChild(view, name);
            verify(hit, name);
            return hit;
        }

        function test_year_filter_survives_a_language_change() {
            Theme.language = "pl";
            var view = createTemporaryObject(library, page);
            var year = select(view, "yearFilter");
            compare(year.displayText, "Wszystkie");
            compare(bookController.filterYear, 0);

            year.forceActiveFocus();
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Down);
            compare(bookController.filterYear, 2025);
            compare(year.displayText, "2025");
            for (var language of ["en", "pl"]) {
                Theme.language = language;
                compare(bookController.filterYear, 2025);
                compare(year.displayText, "2025");
                compare(year.currentIndex, 2);
            }
            keyClick(Qt.Key_Up);
            compare(bookController.filterYear, 2026);
            keyClick(Qt.Key_Up);
            compare(bookController.filterYear, 0);
            Theme.language = "en";
            compare(year.displayText, "All");
        }

        function test_year_filter_survives_a_change_of_the_books() {
            var view = createTemporaryObject(library, page);
            var year = select(view, "yearFilter");
            bookController.filterYear = 2025;
            bookController.years = [2027, 2026, 2025];
            bookController.booksChanged();
            compare(bookController.filterYear, 2025);
            compare(year.currentIndex, 3);
            // The last book of the year is gone: the filter stays, and says so.
            bookController.years = [2026];
            bookController.booksChanged();
            compare(bookController.filterYear, 2025);
            compare(year.displayText, "2025");
            mouseClick(button(emptyOf(view), "Clear filters"));
            compare(bookController.filterYear, 0);
            compare(year.displayText, "All");
            compare(year.currentIndex, 0);
        }

        function test_table_filters_survive_a_language_change() {
            var view = createTemporaryObject(table, page);
            var tag = select(view, "tagFilter"), rating = select(view, "ratingFilter");
            bookController.filterTag = "poetry";
            bookController.filterMinRating = 4;
            Theme.language = "pl";
            compare(bookController.filterTag, "poetry");
            compare(tag.displayText, "poetry");
            compare(tag.currentIndex, 2);
            compare(bookController.filterMinRating, 4);
            compare(rating.currentIndex, 4);
            mouseClick(button(emptyOf(view), "Wyczyść filtry"));
            compare(tag.displayText, "Wszystkie tagi");
            compare(rating.displayText, "\u2605 dowolna");
            compare(tag.currentIndex, 0);
            compare(rating.currentIndex, 0);
        }

        function test_choices_go_by_value() {
            var view = createTemporaryObject(library, page);
            var sort = select(view, "sortOrder");
            bookController.sortMode = "pages_desc";
            for (var language of ["pl", "en"]) {
                Theme.language = language;
                compare(sort.options[sort.currentIndex].value, "pages_desc");
                compare(sort.displayText, Theme.tr("Pages \u2193"));
            }
            Theme.language = "pl";
            for (var option of sort.options)
                verify(!/Title|Author|Rating|Pages|Default|est$/.test(option.label), option.label);
        }

        // What was typed on one page still filters the next, so it is shown there.
        function test_a_search_from_another_page_is_shown() {
            bookController.searchQuery = "zzz";
            for (var name of ["library", "table"]) {
                var view = createTemporaryObject(views[name], page);
                var empty = emptyOf(view);
                compare(empty.title, "No books match your search");
                compare(all(view, i => i.placeholderText !== undefined)[0].text, "zzz");
                wait(50);
                view.destroy();
                wait(10);
            }
        }

        function test_the_year_filter_ends_with_the_page() {
            var view = library.createObject(page);
            bookController.filterYear = 2025;
            view.destroy();
            wait(10);
            compare(bookController.filterYear, 0);
        }
    }
}
