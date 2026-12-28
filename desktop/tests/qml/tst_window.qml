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
        function deleteLoan(id) { page.calls.push("delete"); }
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
        function markAsRead(id, rating, review) { page.calls.push("read"); return ""; }
        function deleteBook(id) { page.calls.push("delete"); }
        function deleteChallenge(id) { page.calls.push("delete"); }
        function resetAllData() { page.calls.push("reset"); }
        function loadBooks() { page.calls.push("load"); }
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

        // The header and the button box of the style have a background, corners and
        // a language of their own: each window is one surface, with its own buttons.
        function test_windows_are_of_one_piece_data() {
            var rows = [];
            for (var type of ["", "BookListView", "BookDetails", "ChallengesView", "SeriesView", "LoansView"])
                for (var style of ["classic", "minimalist_dark", "minimalist_light"])
                    rows.push({ tag: (type || "window") + ", " + style, type: type, style: style });
            return rows;
        }
        function shown(item, test, found) {
            if (item.visible === false)
                return found;
            if (test(item))
                found.push(item);
            for (var i = 0; i < item.children.length; ++i)
                shown(item.children[i], test, found);
            return found;
        }
        function test_windows_are_of_one_piece(d) {
            make({ appStyle: d.style, width: 900, height: 600 });
            if (d.type) {
                var holder = find(win.contentItem, i => i.currentItem !== undefined && i.replace);
                holder.replace(null, Qt.createComponent("BookWorm", d.type), d.type === "BookDetails" ? { bookId: 7 } : {},
                               StackView.Immediate);
            }
            var all = popupsIn(d.type ? currentPage() : { data: win.contentData }, []).filter(o => o.standardButtons !== undefined);
            verify(all.length > 0);
            all.forEach(one => {
                win.appLanguage = "en";
                one.open();
                tryCompare(one, "opened", true);
                var name = one.title || String(one);
                compare(one.standardButtons, 0, name);
                verify(!one.header || !one.header.visible || one.header.height === 0, name + ": header of the style");
                verify(!one.footer || !one.footer.visible || one.footer.height === 0, name + ": footer of the style");
                verify(Qt.colorEqual(one.background.color, Theme.surface), name);
                // Nothing sticks out, nor is there a button that the style draws.
                compare(shown(one.contentItem, i => i.flat !== undefined && i.highlighted !== undefined
                                                    && i.display !== undefined && i.background && i.text && i.text !== "\u2715", []).length, 0, name);
                verify(one.height <= win.height, name);

                if (one.closesOnConfirm !== undefined) {
                    var buttons = ["dialogCancel", "dialogOther", "dialogAccept"].map(n => findChild(one.contentItem, n)).filter(b => b.visible);
                    var english = buttons.map(b => b.text), title = one.title;
                    win.appLanguage = "pl";
                    waitForRendering(one.contentItem);
                    verify(one.title !== title, name);
                    buttons.forEach((b, i) => {
                        verify(english[i] && b.text !== english[i], name + ": " + b.text);
                        compare(b.width, buttons[0].width, name);
                        compare(b.height, buttons[0].height, name);
                        var x = b.mapToItem(one.contentItem, 0, 0).x;
                        verify(x >= 0 && x + b.width <= one.contentItem.width + 0.5, name);
                    });
                    // Starts where the text does.
                    verify(!findChild(one.contentItem, "dialogText").truncated, name);
                    var heading = findChild(one.contentItem, "dialogTitle"), text = findChild(one.contentItem, "dialogText");
                    compare(heading.mapToItem(one.contentItem, 0, 0).x, text.mapToItem(one.contentItem, 0, 0).x);
                    compare(one.x + one.width / 2, win.width / 2, name);
                }
                one.close();
                tryCompare(one, "visible", false);
            });
        }

        // By the title, so that it is told apart from the other windows of the page.
        function test_deleting_needs_a_click_data() {
            return [{ tag: "library", type: "BookListView", title: "Delete Book" },
                    { tag: "book", type: "BookDetails", title: "Delete Book" },
                    { tag: "challenges", type: "ChallengesView", title: "Delete challenge" },
                    { tag: "lending", type: "LoansView", title: "Delete from history" }];
        }
        function test_deleting_needs_a_click(d) {
            make();
            var holder = find(win.contentItem, i => i.currentItem !== undefined && i.replace);
            holder.replace(null, Qt.createComponent("BookWorm", d.type), d.tag === "book" ? { bookId: 7 } : {}, StackView.Immediate);
            var one = popupsIn(currentPage(), []).find(o => o.title === d.title);
            verify(one);
            function reopen() { one.open(); tryCompare(one, "opened", true); }
            reopen();
            keyClick(Qt.Key_Return);
            keyClick(Qt.Key_Enter);
            keyClick(Qt.Key_Space);
            wait(300);
            compare(one.opened, true);
            compare(page.calls, []);
            keyClick(Qt.Key_Escape);
            tryCompare(one, "visible", false);
            compare(page.calls, []);
            reopen();
            mouseClick(findChild(one.contentItem, "dialogCancel"));
            tryCompare(one, "visible", false);
            compare(page.calls, []);
            reopen();
            var accept = findChild(one.contentItem, "dialogAccept");
            compare(accept.text, "Delete");
            compare(accept.variant, "danger");
            mouseClick(accept);
            mouseClick(accept);   // A double click: Undo knows the last book only.
            tryCompare(one, "visible", false);
            compare(page.calls, ["delete"]);
            reopen();
            mouseClick(accept);
            compare(page.calls, ["delete", "delete"]);
        }

        function test_a_book_is_read_once_data() {
            return [{ tag: "library", type: "BookListView" }, { tag: "book", type: "BookDetails" }];
        }
        function test_a_book_is_read_once(d) {
            make();
            var holder = find(win.contentItem, i => i.currentItem !== undefined && i.replace);
            holder.replace(null, Qt.createComponent("BookWorm", d.type), d.tag === "book" ? { bookId: 7 } : {}, StackView.Immediate);
            var one = popupsIn(currentPage(), []).find(o => o.title === "Mark as Read");
            for (var times = 1; times <= 2; ++times) {
                one.open();
                tryCompare(one, "opened", true);
                mouseClick(findChild(one.contentItem, "dialogAccept"));
                mouseClick(findChild(one.contentItem, "dialogAccept"));
                tryCompare(one, "visible", false);
                compare(page.calls.length, times);
            }
        }

        // The padding of the style leaves a small button no room for its icon.
        function test_icons_have_their_size_data() {
            return ["", "BookListView", "BookTableView", "BookDetails", "ChallengesView", "SeriesView", "LoansView", "settings"]
                .map(t => ({ tag: t || "window", type: t }));
        }
        function test_icons_have_their_size(d) {
            make();
            var where = win.contentItem, least = 11;
            if (d.type === "settings") {
                settings().open();
                tryCompare(settings(), "opened", true);
                where = settings().contentItem;
                least = 5;
            } else if (d.type) {
                var holder = find(win.contentItem, i => i.currentItem !== undefined && i.replace);
                holder.replace(null, Qt.createComponent("BookWorm", d.type), d.type === "BookDetails" ? { bookId: 7 } : {},
                               StackView.Immediate);
                waitForRendering(win.contentItem);
            }
            var all = shown(where, i => i.icon && i.icon.source && String(i.icon.source) !== "" && i.contentItem, []);
            verify(all.length >= least, all.length);
            all.forEach(b => {
                var picture = find(b.contentItem, i => i.paintedWidth !== undefined && i.source !== undefined);
                verify(picture, b.icon.source);
                tryVerify(() => Math.abs(Math.max(picture.paintedWidth, picture.paintedHeight) - b.icon.width) < 0.5, 1000,
                          b.icon.source + ": " + picture.paintedWidth + " x " + picture.paintedHeight + " of " + b.icon.width);
            });
        }
        function test_settings_icons_stand_with_their_labels() {
            make();
            settings().open();
            tryCompare(settings(), "opened", true);
            var icons = shown(settings().contentItem, i => i.icon && i.contentItem && String(i.icon.source || "") !== "", []);
            compare(icons.length, 5);
            icons.forEach(b => {
                var label = b.parent.children[1];
                fuzzyCompare(b.mapToItem(win.contentItem, 0, b.height / 2).y,
                             label.mapToItem(win.contentItem, 0, label.height / 2).y, 1);
                compare(b.mapToItem(win.contentItem, 0, 0).x, icons[0].mapToItem(win.contentItem, 0, 0).x);
            });
        }

        // While Settings fade out they are still visible, and take the question along.
        function test_a_question_while_settings_close() {
            make();
            settings().open();
            tryCompare(settings(), "opened", true);
            settings().close();
            compare(settings().visible, true);
            syncManager.firstSyncDecisionRequired(5, 7);
            wait(500);
            compare(settings().opened, true);
            var question = find(win.Overlay.overlay, i => i.text === "Upload from here" && i.visible);
            verify(question);
            // There is no way past it.
            keyClick(Qt.Key_Escape);
            wait(300);
            compare(settings().opened, true);
            verify(question.visible);
            mouseClick(question);
            compare(page.calls, ["upload"]);
        }
        function test_every_answer_to_the_question_data() {
            return [{ tag: "cancel", button: "Cancel" }, { tag: "download", button: "Download from server" },
                    { tag: "upload", button: "Upload from here" }];
        }
        function test_every_answer_to_the_question(d) {
            make();
            syncManager.firstSyncDecisionRequired(5, 7);
            tryCompare(settings(), "opened", true);
            var button = find(win.Overlay.overlay, i => i.text === d.button && i.visible);
            wait(300);
            mouseClick(button);
            compare(page.calls, [d.tag]);
            tryCompare(button, "visible", false);
        }

        function test_no_reset_over_a_form() {
            make();
            form().open();
            tryCompare(form(), "opened", true);
            settings().resetRequested();
            wait(300);
            verify(win.openWindow() === form());
            compare(toast().text, "Close the open window first.");
            form().close();
            tryCompare(form(), "visible", false);
            settings().resetRequested();
            var reset = win.openWindow();
            verify(reset);
            tryCompare(reset, "opened", true);
            compare(page.calls, []);
            mouseClick(findChild(reset.contentItem, "dialogAccept"));
            compare(page.calls, ["reset", "load"]);
            tryCompare(reset, "visible", false);
        }

        function test_restoring_needs_the_word() {
            make();
            pick();
            tryCompare(confirm(), "opened", true);
            var accept = findChild(confirm().contentItem, "dialogAccept");
            mouseClick(accept);
            compare(confirm().opened, true);
            confirm().confirmText = "RESTORE";
            mouseClick(accept);
            tryCompare(confirm(), "visible", false);
            tryCompare(page, "calls", ["restore"]);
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
