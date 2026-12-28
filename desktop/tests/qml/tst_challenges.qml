import QtQuick
import QtTest
import BookWorm
import "../../qml/logic/challenges.js" as Challenges

Item {
    id: page
    width: 1130
    height: 900

    property var calls: []
    property var list: []
    property string refusal: ""

    property QtObject bookController: QtObject {
        signal booksChanged()
        function getChallenges() { return page.list; }
        function getBooksForChallenge(id) {
            return [{ id: 4, title: "Diuna", author: "Herbert", endDate: "2026-03-01", coverImagePath: "" }];
        }
        function deleteChallenge(id) { page.calls.push("delete " + id); page.list = []; }
        function updateChallenge(id, name, metric, target, start, date) {
            page.calls.push(["update", id, name, metric, target, start, date].join("|"));
            return page.refusal;
        }
        function addChallenge(name, metric, target, date, unit, count) {
            page.calls.push([name, metric, target, date, unit, count].join("|"));
            return page.refusal;
        }
    }

    function iso(days) {
        var d = new Date();
        d.setDate(d.getDate() + days);
        return Qt.formatDate(d, "yyyy-MM-dd");
    }
    function challenge(changes) {
        return Object.assign({ id: 5, name: "2026", metric: "books", targetValue: 11, currentValue: 9,
                               progress: 9 / 11, createdAt: iso(-100), deadline: iso(100) }, changes || {});
    }

    Component {
        id: view
        ChallengesView { width: page.width; height: page.height; onBookSelected: id => page.calls.push("open " + id) }
    }

    TestCase {
        name: "Challenges"
        when: windowShown

        function init() { Theme.language = "pl"; page.calls = []; page.refusal = ""; page.list = [page.challenge()]; }
        function make() { var v = createTemporaryObject(view, page); waitForRendering(v); return v; }
        function part(v, name) { var p = findChild(v, name); verify(p, name); return p; }

        // From 1 to 10 October: ten days, five of them gone on the 5th.
        function info(changes, today) {
            return Challenges.info(Object.assign({ metric: "books", targetValue: 10, currentValue: 5, progress: 0.5,
                createdAt: "2026-10-01", deadline: "2026-10-10" }, changes), today || "2026-10-05");
        }

        function test_on_plan() {
            var i = info({});
            compare(i.state, "active");
            compare(i.daysLeft, 5);
            compare(i.expected, 0.5);
            compare(i.ahead, 0);
            compare(i.left, 5);
        }
        function test_ahead_and_behind() {
            compare(info({ currentValue: 7 }).ahead, 2);
            compare(info({ currentValue: 2 }).ahead, -3);
        }
        function test_needed_pace_counts_today() {
            // Six days including today for six books, then for three.
            compare(info({ currentValue: 4 }).perDay, 1);
            compare(info({ currentValue: 7 }).perDay, 0.5);
        }
        function test_last_day_is_not_expired() {
            compare(info({}, "2026-10-10").state, "active");
            compare(info({}, "2026-10-10").daysLeft, 0);
            compare(info({}, "2026-10-11").state, "missed");
        }
        function test_reached_target_is_done_even_after_the_end() {
            compare(info({ currentValue: 10, progress: 1 }, "2026-10-20").state, "done");
            compare(info({ currentValue: 12, progress: 1 }).left, 0);
        }
        function test_daily_average_is_turned_into_pages() {
            // 20 a day for ten days is 200; 12 a day over five days is 60.
            var i = info({ metric: "pages_per_day", targetValue: 20, currentValue: 12, progress: 0.3 });
            compare(i.left, 140);
            compare(i.ahead, -40);
        }

        function test_four_equal_figures() {
            var v = make();
            var width = part(v, "figure-0").width;
            for (var n = 1; n < 4; n++)
                fuzzyCompare(part(v, "figure-" + n).width, width, 1);
        }
        function test_cover_opens_the_book() {
            mouseClick(part(make(), "cover-4"));
            compare(page.calls, ["open 4"]);
        }
        function test_delete_asks_first() {
            var v = make();
            mouseClick(part(v, "delete-5"));
            compare(page.calls, []);
            part(v, "deleteConfirm").accept();
            compare(page.calls, ["delete 5"]);
        }

        function openForm(v) {
            var form = part(v, "challengeForm");
            form.openNew();
            tryCompare(form, "opened", true);
            return form;
        }
        function test_new_challenge_by_period() {
            var form = openForm(make());
            findChild(form.contentItem, "name").text = " Zima ";
            findChild(form.contentItem, "target").text = "7";
            findChild(form.contentItem, "count").text = "2";
            mouseClick(findChild(form.contentItem, "create"));
            compare(page.calls, ["Zima|books|7||month|2"]);
        }
        function test_new_challenge_by_date() {
            var form = openForm(make());
            findChild(form.contentItem, "name").text = "X";
            mouseClick(findChild(form.contentItem, "metric-pages"));
            mouseClick(findChild(form.contentItem, "mode-date"));
            var date = findChild(form.contentItem, "date");
            date.text = "01-01-2020";
            mouseClick(findChild(form.contentItem, "create"));
            compare(page.calls, []);
            date.text = "31-12-2099";
            mouseClick(findChild(form.contentItem, "create"));
            compare(page.calls, ["X|pages|5|2099-12-31|custom|0"]);
        }
        function edit(v) {
            mouseClick(part(v, "edit-5"));
            var form = part(v, "challengeForm");
            tryCompare(form, "opened", true);
            return form;
        }
        function test_edit_starts_from_the_challenge() {
            page.list = [page.challenge({ metric: "pages", targetValue: 900 })];
            var form = edit(make());
            compare(findChild(form.contentItem, "name").text, "2026");
            compare(findChild(form.contentItem, "target").text, "900");
            verify(findChild(form.contentItem, "metric-pages").selected);
            verify(!findChild(form.contentItem, "count").visible);
            mouseClick(findChild(form.contentItem, "create"));
            compare(page.calls, ["update|5|2026|pages|900|" + page.iso(-100) + "|" + page.iso(100)]);
        }
        function test_edit_changes_target_and_dates() {
            var form = edit(make());
            findChild(form.contentItem, "start").text = "01-01-2026";
            findChild(form.contentItem, "target").text = "12";
            findChild(form.contentItem, "date").text = "31-12-2099";
            mouseClick(findChild(form.contentItem, "create"));
            compare(page.calls, ["update|5|2026|books|12|2026-01-01|2099-12-31"]);
        }
        function test_edit_needs_the_start_before_the_end() {
            var form = edit(make());
            var start = findChild(form.contentItem, "start"), end = findChild(form.contentItem, "date");
            for (var pair of [["02-01-2020", "01-01-2020"], ["", "01-01-2020"], ["31-02-2020", "01-05-2020"]]) {
                start.text = pair[0];
                end.text = pair[1];
                mouseClick(findChild(form.contentItem, "create"));
                compare(page.calls, [], pair.join(" "));
            }
            // A window that is already over is fine: the books in it still count.
            start.text = "01-01-2020";
            mouseClick(findChild(form.contentItem, "create"));
            compare(page.calls, ["update|5|2026|books|11|2020-01-01|2020-05-01"]);
        }
        function test_edit_fields_are_equal() {
            var form = edit(make());
            waitForRendering(form.contentItem);
            var width = findChild(form.contentItem, "target").width;
            fuzzyCompare(findChild(form.contentItem, "start").width, width, 1);
            fuzzyCompare(findChild(form.contentItem, "date").width, width, 1);
        }
        function test_future_start_is_not_behind() {
            var i = info({ currentValue: 0, progress: 0 }, "2026-09-28");
            compare(i.state, "upcoming");
            compare(i.daysToStart, 3);
            compare(i.expected, 0);
            compare(i.ahead, 0);
            compare(i.perDay, 1);   // ten books over the ten days of the challenge
            page.list = [page.challenge({ createdAt: page.iso(3), currentValue: 0, progress: 0 })];
            compare(make().running.length, 1);
        }
        function test_a_failed_save_keeps_the_form_data() {
            return [{ tag: "new", key: "The challenge name is too long (up to 256 characters)",
                      pl: "Nazwa wyzwania jest za d\u0142uga (do 256 znak\u00F3w)" },
                    { tag: "edit", key: "Failed to update challenge",
                      pl: "Nie uda\u0142o si\u0119 zapisa\u0107 wyzwania" }];
        }
        function test_a_failed_save_keeps_the_form(d) {
            var v = make();
            var form = d.tag === "new" ? openForm(v) : edit(v);
            var field = name => findChild(form.contentItem, name);
            field("name").text = "Zima";
            field("target").text = "7";
            page.refusal = d.key;
            mouseClick(field("create"));
            compare(page.calls.length, 1);
            wait(300);
            verify(form.opened);
            compare(field("name").text, "Zima");
            compare(field("target").text, "7");
            ["en", "pl"].forEach(language => {
                Theme.language = language;
                waitForRendering(form.contentItem);
                compare(field("status").text, language === "pl" ? d.pl : d.key);
                verify(!field("status").truncated, language);
            });

            page.refusal = "";
            mouseClick(field("create"));
            compare(page.calls.length, 2);
            tryCompare(form, "visible", false);
            openForm(v);
            verify(field("status").text.indexOf("Termin") === 0, field("status").text);
        }
        function test_a_name_too_long_cannot_be_saved() {
            var form = openForm(make());
            var field = name => findChild(form.contentItem, name);
            field("name").text = "x".repeat(257);
            compare(field("status").text, "Nazwa wyzwania jest za d\u0142uga (do 256 znak\u00F3w)");
            mouseClick(field("create"));
            compare(page.calls, []);
            field("name").text = "x".repeat(256);
            verify(field("status").text.indexOf("Termin") === 0);
            mouseClick(field("create"));
            compare(page.calls.length, 1);
        }
        function test_new_after_edit_starts_empty() {
            var v = make();
            var form = edit(v);
            form.reject();
            tryCompare(form, "visible", false);
            openForm(v);
            compare(findChild(form.contentItem, "name").text, "");
            verify(findChild(form.contentItem, "count").visible);
        }

        function test_form_fields_are_equal() {
            var form = openForm(make());
            waitForRendering(form.contentItem);
            var width = findChild(form.contentItem, "target").width;
            fuzzyCompare(findChild(form.contentItem, "count").width, width, 1);
            fuzzyCompare(findChild(form.contentItem, "unit").width, width, 1);
        }
    }
}
