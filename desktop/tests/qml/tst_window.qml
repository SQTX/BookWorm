import QtQuick
import QtQuick.Controls
import QtTest
import BookWorm

// The window of a library in use, wired to stand-ins: restoring, the question of
// the first exchange, and the reminder. Run through tests/run-qml-tests.sh, which
// takes the user's settings out of it.
Item {
    id: page
    width: 100
    height: 100

    property var calls: []
    property int stored: 5   // Books in the library; the model holds those on show.
    property var archive: ({})
    property string restoreMessage: ""

    ListModel { id: none }

    property QtObject catalog: QtObject {
        function cancel(id) {}
        function discardCover(path) {}
    }
    property QtObject firstStart: QtObject {
        property bool chosen: true
        function choose() { chosen = true; return true; }
        function holdsBooks() { return page.stored !== 0; }
    }
    property QtObject backupManager: QtObject {
        signal backupFinished(bool ok, string message)
        signal restoreFinished(bool ok, string message)
        function safetyBackupDir() { return "/Users/sam/Library/Application Support/sqtx/BookWorm/safety-backups"; }
        function backupTo(path) { page.calls.push("backup " + path); }
        function inspectArchive(path) { return page.archive; }
        function restoreFrom(path, safety) {
            page.calls.push("restore");
            var ok = page.restoreMessage.startsWith("Restored");
            if (ok) {
                page.stored = 5;
                bookController.model.countChanged();   // As a new list does.
            }
            restoreFinished(ok, page.restoreMessage);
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
        function resolveFirstSync(choice) { page.calls.push(choice); }
    }
    property QtObject achievements: QtObject {
        signal unlocked(string key, string title, string description, string icon)
    }
    property QtObject loans: QtObject {
        property int lentOutCount: 0
        property int borrowedCount: 0
        function forBook(id) { return []; }
        function openLoanFor(id) { return ({}); }
        function openLoans() { return []; }
        function history() { return []; }
        function people() { return []; }
        signal changed()
    }
    property QtObject bookController: QtObject {
        property var model: ListModel {}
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
        function getBookDetails(id) { return { id: id, title: "Solaris", author: "Lem", status: "read", tags: "" }; }
        function getQuotesForBook(id) { return []; }
        function getHighlightsForBook(id) { return []; }
        function getSessionsForBook(id) { return []; }
        function getChallenges() { return []; }
        function getSeriesList() { return []; }
        function getBooksWithSeries() { return []; }
        function getAllAuthors() { return []; }
        function getAllPublishers() { return []; }
        function getAllSeries() { return []; }
        function getSeriesForAuthor(author) { return []; }
        function getDefaultGenres() { return []; }
        function getAllTags() { return []; }
        function getAllTagsWithColors() { return [{ id: 1, name: "sf", color: "#808080" }]; }
        function saveBook(data, isNew) { page.calls.push("save"); return ""; }
    }

    Component { id: windowComponent; Main {} }

    TestCase {
        name: "Window"
        when: windowShown

        property var win: null

        function init() {
            page.calls = [];
            page.stored = 5;
            page.archive = { valid: true, error: "", bookCount: 5, hasCovers: true };
            page.restoreMessage = "Restored 5 books";
            firstStart.chosen = true;
            syncManager.enabled = syncManager.undecided = false;
            bookController.searchQuery = "";
        }
        function make(props) {
            win = createTemporaryObject(windowComponent, page, Object.assign({ appLanguage: "en" }, props || {}));
            verify(win);
            waitForRendering(win.contentItem);
        }
        function held(test, holder) {
            var all = holder ? holder.data : win.contentData;
            for (var i = 0; i < all.length; ++i) {
                if (all[i] && test(all[i]))
                    return all[i];
            }
            return null;
        }
        function find(item, test) {
            if (test(item))
                return item;
            for (var i = 0; i < item.children.length; ++i) {
                var hit = find(item.children[i], test);
                if (hit)
                    return hit;
            }
            return null;
        }
        function currentPage() { return find(win.contentItem, i => i.currentItem !== undefined && i.replace).currentItem; }
        function form() { return held(o => o.editData !== undefined && o.mode !== undefined, currentPage()); }
        function settings() { return held(o => o.openCategory !== undefined); }
        function confirm() { return held(o => o.confirmText !== undefined); }
        function failure() { return held(o => o.message !== undefined && o.modal); }
        function tags() { return held(o => o.tagsList !== undefined); }
        function toast() { return held(o => o.lift !== undefined); }
        function openSettings() {
            var bar = held(o => o.menus !== undefined);
            for (var i = 0; i < bar.menus[0].items.length; ++i) {
                if (bar.menus[0].items[i].text === Theme.tr("Settings") + "…")
                    bar.menus[0].items[i].triggered();
            }
        }
        function pick() {
            var files = held(o => o.title === Theme.tr("Restore from Backup"));
            files.selectedFile = Qt.resolvedUrl("../db/archives/library-1.9.zip");   // Only its name counts.
            files.accepted();
        }
        function button(dialog, text) {
            var hit = find(dialog.contentItem, i => i.text === text && i.clicked && i.visible);
            verify(hit, text);
            return hit;
        }

        // The menu bar works past a dialog, and this one would write by number into
        // the library that a restore has put in place.
        function test_a_form_keeps_the_settings_closed() {
            make();
            form().open();
            tryCompare(form(), "opened", true);
            var title = findChild(form().contentItem, "title");
            title.text = "Half typed";
            openSettings();
            wait(300);
            compare(settings().visible, false);
            compare(toast().text, "Close the open window first.");
            compare(form().opened, true);
            compare(title.text, "Half typed");

            form().close();
            tryCompare(form(), "visible", false);
            openSettings();
            tryCompare(settings(), "opened", true);
        }

        function test_tags_keep_the_settings_closed() {
            make();
            tags().open();
            tryCompare(tags(), "opened", true);
            openSettings();
            wait(300);
            compare(settings().visible, false);
            tags().close();
            tryCompare(tags(), "visible", false);
            openSettings();
            tryCompare(settings(), "opened", true);
            openSettings();   // Nothing to say about its own window.
            compare(settings().opened, true);
        }

        // Wherever a page keeps them: each one that is there, opened by itself.
        function popupsIn(item, found) {
            for (var i = 0; i < item.data.length; ++i) {
                var one = item.data[i];
                if (one && one.modal !== undefined && one.opened !== undefined) {
                    if (one.modal)
                        found.push(one);
                } else if (one && one.data) {
                    popupsIn(one, found);
                }
            }
            return found;
        }
        function test_every_window_is_seen_data() {
            return [{ tag: "library", type: "BookListView", least: 7 },
                    { tag: "book", type: "BookDetails", least: 6 },
                    { tag: "challenges", type: "ChallengesView", least: 2 },
                    { tag: "series", type: "SeriesView", least: 1 },
                    { tag: "lending", type: "LoansView", least: 1 }];
        }
        function test_every_window_is_seen(d) {
            make();
            var holder = find(win.contentItem, i => i.currentItem !== undefined && i.replace);
            var component = Qt.createComponent("BookWorm", d.type);
            holder.replace(null, component, d.tag === "book" ? { bookId: 7 } : {}, StackView.Immediate);
            var all = popupsIn(currentPage(), []);
            verify(all.length >= d.least, all.length);
            compare(win.openWindow(), null);
            all.forEach(one => {
                one.open();
                verify(win.openWindow() === one, one);
                one.close();
                tryCompare(one, "visible", false);
            });
        }

        function test_the_sync_line_data() {
            return [{ tag: "en", on: true }, { tag: "pl", on: true }, { tag: "en, off", on: false }];
        }
        function test_the_sync_line(d) {
            make({ appLanguage: d.tag.substring(0, 2), width: 900, height: 600 });
            syncManager.enabled = d.on;
            pick();
            tryCompare(confirm(), "opened", true);
            var line = findChild(confirm().contentItem, "syncWarning");
            verify(line);
            compare(line.visible, d.on);
            if (d.on) {
                // The names it gives are those on the buttons.
                verify(line.text.indexOf([Theme.tr("Settings"), Theme.tr("Sync"), Theme.tr("Disconnect")].join(" → ")) > 0);
                verify(confirm().y >= 0 && confirm().y + confirm().height <= win.height);
            }
        }

        function test_a_reason_can_be_read_in_peace() {
            make();
            page.archive = { valid: false, bookCount: 0,
                error: "Could not read the backup from version 1.9 or earlier. Reason: books, line 12: the data ends early" };
            pick();
            tryCompare(failure(), "opened", true);
            compare(failure().message, page.archive.error);
        }

        // Settings may be closed: the button in the Library asks as well.
        function test_the_question_shows_without_settings() {
            make();
            syncManager.enabled = syncManager.undecided = true;
            syncManager.firstSyncDecisionRequired(5, 7);
            tryCompare(settings(), "opened", true);
            var question = find(win.Overlay.overlay, i => i.text === Theme.tr("Upload from here") && i.visible);
            verify(question);
            wait(300);
            mouseClick(question);
            compare(page.calls, ["upload"]);
        }

        // Settings come up with the question by themselves, over a form as well.
        function test_no_restore_over_a_form() {
            make();
            form().open();
            tryCompare(form(), "opened", true);
            syncManager.firstSyncDecisionRequired(5, 7);
            tryCompare(settings(), "opened", true);
            settings().restoreRequested();
            compare(toast().text, "Close the open window first.");
            compare(held(o => o.title === Theme.tr("Restore from Backup")).visible, false);
            compare(form().opened, true);
        }

        function reminder() { return find(win.contentItem, i => i.libraryHasBooks !== undefined && i.lastRun !== undefined); }

        function test_the_reminder_after_the_first_book() {
            page.stored = 0;
            make();
            compare(reminder().visible, false);
            page.stored = 1;
            bookController.booksChanged();
            compare(reminder().visible, true);
            // Nothing found is not an empty library.
            bookController.searchQuery = "nothing";
            bookController.model.countChanged();
            compare(reminder().visible, true);
            page.stored = 0;
            bookController.booksChanged();
            compare(reminder().visible, false);
        }

        function test_the_reminder_after_the_first_load() {
            page.stored = 0;
            firstStart.chosen = false;
            make();
            var welcome = held(o => o.newLibrary !== undefined);
            tryCompare(welcome, "opened", true);
            pick();
            tryCompare(welcome, "busy", false);
            welcome.backupAccepted();
            tryCompare(firstStart, "chosen", true);
            compare(reminder().visible, true);
        }

        function test_an_automatic_backup_has_the_day_of_today() {
            make({ backupAutomatic: true, backupFolder: "/backups" });
            compare(page.calls, ["backup /backups/bookworm-" + Qt.formatDate(new Date(), "yyyy-MM-dd") + ".zip"]);
        }
    }
}
