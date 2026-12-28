import QtQuick
import QtQuick.Controls
import QtTest
import BookWorm

// Run through tests/run-qml-tests.sh.
Item {
    id: page
    width: 900
    height: 600

    Component { id: dialogComponent; WelcomeDialog {} }
    Component { id: spyComponent; SignalSpy {} }

    TestCase {
        name: "Welcome"
        when: windowShown

        property var dialog: null

        function init() { Theme.language = "en"; }
        function make(props) {
            dialog = createTemporaryObject(dialogComponent, page, props || {});
            verify(dialog);
            dialog.open();
            tryCompare(dialog, "opened", true);
        }
        function cleanup() { dialog.close(); }
        function part(name) { return findChild(dialog.contentItem, name); }
        function spy(signalName) {
            return createTemporaryObject(spyComponent, page, { target: dialog, signalName: signalName });
        }

        function test_choices_are_equal_and_said_once_data() {
            return [{ tag: "en" }, { tag: "pl" }];
        }
        function test_choices_are_equal_and_said_once(d) {
            Theme.language = d.tag;
            make();
            var one = part("newLibrary"), two = part("loadBackup");
            compare(one.width, two.width);
            compare(one.height, two.height);
            compare(one.mapToItem(page, 0, 0).y, two.mapToItem(page, 0, 0).y);
            var fresh = spy("newLibrary"), load = spy("loadBackup");
            mouseClick(one);
            compare([fresh.count, load.count], [1, 0]);
            mouseClick(two);
            compare([fresh.count, load.count], [1, 1]);
        }

        function test_cannot_be_dismissed() {
            make();
            keyClick(Qt.Key_Escape);
            mouseClick(page, 5, 5);
            wait(300);
            compare(dialog.opened, true);
        }

        function test_busy() {
            make({ busy: true });
            var fresh = spy("newLibrary"), load = spy("loadBackup"), accepted = spy("backupAccepted");
            mouseClick(part("newLibrary"));
            mouseClick(part("loadBackup"));
            dialog.ask("a.zip", 2);
            wait(50);
            mouseClick(part("accept"));
            mouseClick(part("cancel"));
            compare([fresh.count, load.count, accepted.count], [0, 0, 0]);
            compare(dialog.archiveName, "a.zip");
            compare(part("problem").text, "One moment…");
        }

        function test_problem_is_plain_text() {
            make({ problem: "<b>bold</b>" });
            compare(part("problem").visible, true);
            compare(part("problem").text, "<b>bold</b>");
            compare(part("problem").textFormat, Text.PlainText);
            dialog.problem = "";
            compare(part("problem").visible, false);
        }

        function test_asks_before_loading_data() {
            return [
                { tag: "en", books: 1, text: "Contents: 1 book" },
                { tag: "pl", books: 22, text: "Zawartość: 22 książki" }
            ];
        }
        function test_asks_before_loading(d) {
            Theme.language = d.tag;
            make({ problem: "before" });
            dialog.ask("bookworm-2026-12-28.zip", d.books);
            compare(part("archiveBooks").text, d.text);
            compare(part("archiveName").text, "bookworm-2026-12-28.zip");
            compare(part("problem").visible, false);
            compare(part("newLibrary").visible, false);
            compare(part("cancel").width, part("accept").width);
            var accepted = spy("backupAccepted");
            wait(50);   // For the layout.
            mouseClick(part("accept"));
            compare(accepted.count, 1);
            mouseClick(part("cancel"));
            compare(accepted.count, 1);
            compare(part("newLibrary").visible, true);
        }

        // Every text inside its place, every place inside the dialog, and that in the window.
        function checkFits(item) {
            for (var i = 0; i < item.children.length; ++i) {
                var child = item.children[i];
                if (!child.visible)
                    continue;
                if (child.text !== undefined && child.truncated !== undefined) {
                    compare(child.truncated, false, child.text);
                    verify(child.contentWidth <= child.width + 1, child.text);
                    verify(child.contentHeight <= child.height + 1, child.text);
                    var at = child.mapToItem(dialog.contentItem, 0, 0);
                    verify(at.x >= -1 && at.x + child.width <= dialog.contentItem.width + 1, child.text);
                    verify(at.y >= -1 && at.y + child.height <= dialog.contentItem.height + 1, child.text);
                }
                checkFits(child);
            }
        }
        function test_nothing_is_cut_off_data() {
            var rows = [];
            ["en", "pl"].forEach(language => {
                ["", "The library in the archive was saved by a newer version of BookWorm",
                 "x".repeat(600)].forEach((problem, i) => {
                    [false, true].forEach(asking => {
                        rows.push({ tag: language + " " + i + (asking ? " asking" : ""), language: language,
                                    problem: problem, asking: asking });
                    });
                });
            });
            return rows;
        }
        function test_nothing_is_cut_off(d) {
            Theme.language = d.language;
            make();
            if (d.asking)
                dialog.ask("a very long name without a point ".repeat(6) + "y".repeat(90) + ".zip", 12345);
            dialog.problem = Theme.tr(d.problem);
            wait(50);
            checkFits(dialog.contentItem);
            verify(dialog.contentItem.implicitHeight <= dialog.contentItem.height);
            verify(dialog.y >= 0 && dialog.y + dialog.height <= page.height, dialog.height);
            // The labels of the buttons keep clear of the edges.
            (d.asking ? ["cancel", "accept"] : ["newLibrary", "loadBackup"]).forEach(name => {
                verify(part(name).width >= part(name).implicitWidth, name);
            });
        }
    }
}
