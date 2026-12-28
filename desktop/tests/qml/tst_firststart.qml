import QtQuick
import QtQuick.Controls
import QtTest
import BookWorm

// The window itself at the first start, wired to stand-ins. Run through
// tests/run-qml-tests.sh, which takes the user's settings out of it.
Item {
    id: page
    width: 100
    height: 100

    property var calls: []
    property bool storable: true
    property bool filled: false
    property var archive: ({})
    property string restoreMessage: ""

    ListModel { id: none }

    property QtObject firstStart: QtObject {
        property bool chosen: false
        function choose() {
            page.calls.push("choose");
            if (page.storable)
                chosen = true;
            return page.storable;
        }
        function holdsBooks() { return page.filled; }
    }
    property QtObject backupManager: QtObject {
        signal backupFinished(bool ok, string message)
        signal restoreFinished(bool ok, string message)
        function safetyBackupDir() { return ""; }
        function backupTo(path) { page.calls.push("backup"); }
        function inspectArchive(path) { page.calls.push("inspect " + path); return page.archive; }
        function restoreFrom(path, safety) {
            page.calls.push("restore " + path + " " + safety);
            page.filled = page.filled || page.restoreMessage.startsWith("Restored");
            restoreFinished(page.restoreMessage.startsWith("Restored"), page.restoreMessage);
        }
    }
    property QtObject syncManager: QtObject {
        property bool enabled: false
        property bool undecided: false
        property bool busy: false
        property string status: ""
        property string email: ""
        property string serverUrl: ""
        property int pendingDeletions: 0
        signal firstSyncDecisionRequired(int localBooks, int serverBooks)
        function syncIfStale() {}
    }
    property QtObject achievements: QtObject {
        signal unlocked(string key, string title, string description, string icon)
    }
    property QtObject loans: QtObject {
        property int lentOutCount: 0
        property int borrowedCount: 0
        signal changed()
    }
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
        property string filterYearMode: "end"
        property string sortMode: "default"
        property bool priorityEnabled: true
        signal booksChanged()
        signal errorOccurred(string message)
        signal bookDeletedUndoable(string title)
        function getAvailableYears() { return []; }
        function getAllGenres() { return []; }
        function getTypeDistribution() { return []; }
    }

    Component { id: windowComponent; Main { appLanguage: "en" } }

    TestCase {
        name: "FirstStart"
        when: windowShown

        property var win: null
        readonly property url path: Qt.resolvedUrl("../db/archives/library-1.9.zip")   // Only its name counts.

        function init() {
            page.calls = [];
            page.storable = true;
            page.filled = false;
            page.archive = { valid: true, error: "", bookCount: 5, hasCovers: true };
            page.restoreMessage = "Restored 5 books, 2 covers (1 covers could not be restored)";
            firstStart.chosen = false;
        }
        function make(props) {
            win = createTemporaryObject(windowComponent, page, props || {});
            verify(win);
            if (!firstStart.chosen)
                tryCompare(dialog(), "opened", true);
            wait(50);
        }
        // Popups and file dialogs are not items; they are among what the window holds.
        function held(test) {
            for (var i = 0; i < win.contentData.length; ++i) {
                if (win.contentData[i] && test(win.contentData[i]))
                    return win.contentData[i];
            }
            return null;
        }
        function dialog() { return held(o => o.archiveBooks !== undefined && o.newLibrary); }
        function part(name) { return findChild(dialog().contentItem, name); }
        function pick() {
            var files = held(o => o.title === Theme.tr("Restore from Backup"));
            verify(files);
            files.selectedFile = path;
            files.accepted();
        }
        function toastText() {
            var toast = held(o => o.lift !== undefined);
            return toast.opened || toast.visible ? toast.text : "";
        }

        function test_a_new_library() {
            make({ backupAutomatic: true, backupFolder: "/backups" });
            compare(page.calls, []);   // No automatic backup.
            mouseClick(part("newLibrary"));
            compare(page.calls, ["choose"]);
            tryCompare(dialog(), "visible", false);
        }

        function test_a_choice_that_cannot_be_stored() {
            page.storable = false;
            make();
            mouseClick(part("newLibrary"));
            wait(300);
            compare(dialog().opened, true);
            compare(dialog().problem, "Your choice could not be saved. Try again.");
            page.storable = true;
            mouseClick(part("newLibrary"));
            tryCompare(dialog(), "visible", false);
        }

        function test_a_backup() {
            make();
            pick();
            compare(dialog().busy, true);
            tryCompare(dialog(), "busy", false);
            compare(page.calls, ["inspect " + path]);
            compare(part("archiveName").text, "library-1.9.zip");
            compare(part("archiveBooks").text, "Contents: 5 books");
            wait(50);
            mouseClick(part("accept"));
            compare(dialog().busy, true);
            tryCompare(dialog(), "visible", false);
            compare(page.calls, ["inspect " + path, "restore " + path + " false", "choose"]);
            compare(toastText(), "Restored 5 books, 2 covers (1 cover could not be restored)");
        }

        function test_an_archive_that_cannot_be_read() {
            make();
            page.archive = { valid: false, error: "The archive is not a BookWorm backup", bookCount: 0 };
            pick();
            tryCompare(dialog(), "busy", false);
            compare(part("problem").text, "The archive is not a BookWorm backup");
            compare(part("newLibrary").visible, true);
            compare(firstStart.chosen, false);
        }

        function test_a_load_that_fails() {
            make();
            page.restoreMessage = "Could not replace the library";
            pick();
            tryCompare(dialog(), "busy", false);
            wait(50);
            mouseClick(part("accept"));
            tryCompare(page.calls, "length", 2);
            tryCompare(dialog(), "busy", false);
            compare(dialog().opened, true);
            compare(part("problem").text, "Could not replace the library");
            compare(part("newLibrary").visible, true);
            compare(firstStart.chosen, false);
        }

        // Loaded, but the row could not be written: nothing may look finished.
        function test_a_load_whose_choice_cannot_be_stored() {
            page.storable = false;
            make();
            pick();
            tryCompare(dialog(), "busy", false);
            wait(50);
            mouseClick(part("accept"));
            tryCompare(page.calls, "length", 3);
            compare(dialog().opened, true);
            var said = "The backup was loaded, and only your choice could not be saved. "
                       + "Press “Start a new library” to try again: the loaded books stay.";
            compare(part("problem").text, said);
            compare(toastText(), "");

            // The button only stores the choice, however often it takes.
            wait(50);
            mouseClick(part("newLibrary"));
            compare(part("problem").text, said);
            page.storable = true;
            mouseClick(part("newLibrary"));
            tryCompare(dialog(), "visible", false);
            compare(page.calls.slice(3), ["choose", "choose"]);
        }

        // The next start after that: the books are there, the choice is not.
        function test_a_loaded_library_at_the_next_start() {
            page.filled = true;
            make();
            verify(part("problem").text.startsWith("The backup was loaded, and only your choice could not be saved."));
            page.storable = false;
            mouseClick(part("newLibrary"));
            verify(part("problem").text.startsWith("The backup was loaded, and only your choice could not be saved."));

            // Another backup may replace them, but not without a way back.
            page.storable = true;
            pick();
            tryCompare(dialog(), "busy", false);
            wait(50);
            mouseClick(part("accept"));
            tryCompare(dialog(), "visible", false);
            compare(page.calls.slice(1), ["inspect " + path, "restore " + path + " true", "choose"]);
        }

        // What the menu bar offers, by its text.
        function entries(menu, into) {
            for (var i = 0; i < menu.items.length; ++i) {
                var item = menu.items[i];
                if (item.items)
                    entries(item, into);
                else if (item.text)
                    into[item.text] = item.enabled;
            }
            return into;
        }
        function test_the_menu_waits_for_the_choice() {
            make();
            var bar = held(o => o.menus !== undefined);
            verify(bar);
            var needing = ["Settings…", "Import CSV", "Export CSV", "Export notes (Markdown)"];
            [false, true].forEach(chosen => {
                firstStart.chosen = chosen;
                var found = {};
                for (var i = 0; i < bar.menus.length; ++i)
                    entries(bar.menus[i], found);
                needing.forEach(text => compare(found[text], chosen, text));
                compare(found["About BookWorm"], true);
                compare(found["Polski"], true);
            });
        }

        function test_a_chosen_library_is_not_asked_about() {
            firstStart.chosen = true;
            make({ backupAutomatic: true, backupFolder: "/backups" });
            compare(dialog().visible, false);
            compare(page.calls, ["backup"]);
        }

        // Settings: with a safety backup, and as before.
        function test_a_restore_from_settings() {
            firstStart.chosen = true;
            make();
            pick();
            var confirm = held(o => o.confirmText !== undefined);
            tryCompare(confirm, "opened", true);
            compare(dialog().visible, false);
            var timer = held(o => o.pendingPath !== undefined);
            timer.pendingPath = path;
            timer.start();
            tryCompare(page.calls, "length", 2);
            compare(page.calls[1], "restore " + path + " true");
        }
    }
}
