import QtQuick
import QtTest
import QtQuick.Controls
import BookWorm

// The library page wired to stand-ins: right-click a card, act, and see which
// controller call comes out. Run through tests/run-qml-tests.sh.
Item {
    id: page
    width: 1000
    height: 700

    property var calls: []
    property bool lent: false
    property string refusal: ""
    property var updated: null

    ListModel { id: none }
    ListModel {
        id: readingBooks
        ListElement {
            bookId: 7; title: "Solaris"; author: "Lem"; rating: 0; status: "reading"
            coverImagePath: ""; genre: ""; pageCount: 340; currentPage: 120
            isNonFiction: false; isPriority: false; audioMode: "none"; tags: ""; readCount: 0
        }
    }

    // Found by the page through the enclosing context, as the real ones are.
    property QtObject bookController: QtObject {
        property var model: readingBooks
        property var priorityModel: none
        property var standardModel: none
        property var readingModel: readingBooks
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
        function getAvailableYears() { return []; }
        function getAllGenres() { return []; }
        function getTypeDistribution() { return []; }
        function getBookDetails(id) { return { id: id, title: "Solaris", isPriority: false }; }
        function updateReadingProgress(id, p) { page.calls.push("progress " + id + " " + p); }
        function markAsRead(id, rating, review) { page.calls.push("read " + id + " " + rating + " " + review); return page.refusal; }
        function updateBook(data) { page.updated = data; page.calls.push("update " + data.id + " priority " + data.isPriority); }
        function deleteBook(id) { page.calls.push("delete " + id); }
    }
    property QtObject syncManager: QtObject {
        property bool enabled: false
        property bool busy: false
        property bool authenticated: false
        property string status: ""
    }
    property QtObject loans: QtObject {
        signal changed()
        function isOnLoan(id) { return page.lent; }
        function openLoanFor(id) { return { id: 31 }; }
        function endLoan(id, date) { page.calls.push("return " + id); }
        function holderOf(id) { return ""; }
        function isLentOut(id) { return page.lent; }
        function people() { return []; }
    }

    BookListView { id: list; anchors.fill: parent }

    TestCase {
        name: "LibraryMenu"
        when: windowShown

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

        function named(name) {
            var hit = null;
            tryVerify(() => {
                hit = find(page.Window.window.contentItem, i => i.objectName === name && i.visible);
                return hit !== null;
            }, 2000, name);
            return hit;
        }

        function rightClickCard() {
            var card = null;
            tryVerify(() => (card = find(list, i => i.coverImagePath !== undefined
                                               && i.rightClicked !== undefined)) !== null);
            mouseClick(card, 40, 120, Qt.RightButton);
            wait(300);
        }

        function init() { page.calls = []; page.lent = false; page.refusal = ""; Theme.language = "en"; }

        function test_1_update_page() {
            rightClickCard();
            mouseClick(named("updatePage"));
            named("pageField");
            wait(300);
            keyClick("1"); keyClick("5"); keyClick("0");
            keyClick(Qt.Key_Return);
            compare(page.calls, ["progress 7 150"]);
            wait(300);
        }

        function test_2_priority() {
            rightClickCard();
            mouseClick(named("priority"));
            compare(page.calls, ["update 7 priority true"]);
            wait(300);
        }

        // Same card twice: the entry must follow the loan, not the first answer.
        function test_3_loan_state_is_fresh() {
            rightClickCard();
            compare(named("loan").text, "Lend or borrow…");
            keyClick(Qt.Key_Escape);
            wait(300);
            page.lent = true;
            rightClickCard();
            compare(named("loan").text, "Mark as returned");
            mouseClick(named("loan"));
            compare(page.calls, ["return 31"]);
            wait(300);
        }

        function test_4_delete_asks_first() {
            rightClickCard();
            mouseClick(named("delete"));
            wait(300);
            compare(page.calls, []);
            keyClick(Qt.Key_Escape);
            wait(300);
        }

        // The script picks a time zone where the day is not the one of UTC.
        function test_6_reading_starts_today() {
            var today = Qt.formatDate(new Date(), "yyyy-MM-dd");
            verify(new Date().toISOString().substring(0, 10) !== today);
            var menu = null;
            for (var i = 0; i < list.data.length; ++i) {
                if (list.data[i] && list.data[i].startReadingRequested)
                    menu = list.data[i];
            }
            verify(menu);
            menu.startReadingRequested();
            compare(page.updated.status, "reading");
            compare(page.updated.startDate, today);
        }

        function test_5_a_failed_finish_keeps_the_review() {
            rightClickCard();
            mouseClick(named("markAsRead"));
            wait(300);
            named("finishReview").text = "good";
            page.refusal = "Failed to update book";
            var ok = named("finishButtons").standardButton(DialogButtonBox.Ok);
            mouseClick(ok);
            wait(300);
            compare(named("finishReview").text, "good");
            compare(named("problem").text, "Failed to update book");
            page.refusal = "";
            mouseClick(ok);
            compare(page.calls, ["read 7 0 good", "read 7 0 good"]);
            wait(300);
            verify(!ok.visible);
        }
    }
}
