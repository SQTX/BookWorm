import QtQuick
import QtTest
import BookWorm
import "../../qml/logic/achievements.js" as Achievements

Item {
    id: page
    width: 1130
    height: 900

    function entry(key, family, progress, changes) {
        return Object.assign({ key: key, family: family, title: key, description: "opis", icon: "",
            unlocked: progress >= 1, current: Math.round(progress * 100), target: 100, progress: progress,
            unlockedAt: progress >= 1 ? "2026-08-31T10:00:00" : "", shownAt: "", pending: false }, changes || {});
    }
    property var list: [entry("a1", "library", 1), entry("a2", "library", 0.4), entry("a3", "library", 0.1),
                        entry("b1", "read", 0.9), entry("b2", "read", 0.5), entry("c1", "notes", 0)]
    property QtObject achievements: QtObject {
        signal changed()
        property int unlockedCount: 1
        property int totalCount: 6
        function entries() { return page.list; }
    }

    Component { id: view; AchievementsView { width: page.width; height: page.height } }

    TestCase {
        name: "Achievements"
        when: windowShown

        function init() { Theme.language = "pl"; }
        function make() { var v = createTemporaryObject(view, page); waitForRendering(v); return v; }
        function part(v, name) { var p = findChild(v, name); verify(p, name); return p; }

        function test_groups_keep_the_order_and_count() {
            var groups = Achievements.groups(page.list);
            compare(groups.map(g => g.family), ["library", "read", "notes"]);
            compare(groups.map(g => g.unlocked + "/" + g.total), ["1/3", "0/2", "0/1"]);
        }
        function test_filter_keeps_counts_and_drops_empty_groups() {
            var groups = Achievements.groups(page.list, "unlocked");
            compare(groups.map(g => g.family), ["library"]);
            compare(groups[0].entries.length, 1);
            compare(groups[0].total, 3);
        }
        function test_nearest_are_started_and_not_earned() {
            compare(Achievements.nearest(page.list, 3).map(e => e.key), ["b1", "b2", "a2"]);
            compare(Achievements.nearest([page.entry("x", "read", 0)], 3).length, 0);
        }
        function test_cards_are_equal_in_every_group() {
            var v = make();
            var first = part(v, "achievement-a1");
            for (var key of ["a2", "a3", "b1", "c1"]) {
                fuzzyCompare(part(v, "achievement-" + key).width, first.width, 1);
                compare(part(v, "achievement-" + key).height, first.height);
            }
            fuzzyCompare(part(v, "nearest-0").width, first.width, 1);
        }
        function test_nothing_unlocked_shows_a_hint() {
            var v = make();
            v.filter = "unlocked";
            verify(!part(v, "empty").visible);
            v.allEntries = [page.entry("x", "read", 0)];
            verify(part(v, "empty").visible);
        }
    }
}
