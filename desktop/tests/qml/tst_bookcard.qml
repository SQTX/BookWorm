import QtQuick
import QtTest
import BookWorm

// A card says at a glance that its book is not on the shelf.
Item {
    id: root
    width: 200
    height: 320

    property string holder: ""
    property bool lent: false

    property QtObject loans: QtObject {
        signal changed()
        function holderOf(id) { return root.holder; }
        function isLentOut(id) { return root.lent; }
    }

    BookCard {
        id: card
        bookId: 1; title: "Solaris"; author: "Lem"; rating: 5; status: "read"
        coverImagePath: ""; genre: ""; pageCount: 340; currentPage: 340
        isNonFiction: false; isPriority: false; audioMode: "none"; tags: ""; readCount: 1
    }

    SignalSpy { id: clicks; target: card; signalName: "clicked" }

    TestCase {
        name: "BookCard"
        when: windowShown

        function ribbon() { return findChild(card, "loanRibbon"); }
        function set(holder, lent) {
            root.holder = holder;
            root.lent = lent;
            root.loans.changed();
        }

        function init() { Theme.language = "pl"; set("", false); clicks.clear(); }

        function test_on_the_shelf() {
            verify(!ribbon().visible);
            compare(findChild(card, "cover").opacity, 1);
        }

        function test_lent_out() {
            set("Ania", true);
            verify(ribbon().visible);
            compare(findChild(card, "ribbonLabel").text, "Wypożyczona");
            verify(findChild(card, "cover").opacity < 0.6);
        }

        function test_returned() {
            set("Ania", true);
            set("", false);
            verify(!ribbon().visible);
            compare(findChild(card, "cover").opacity, 1);
        }

        // Somebody else's book is here, in hand: nothing to grey out.
        function test_borrowed_stays_clear() {
            set("Ania", false);
            verify(!ribbon().visible);
            compare(findChild(card, "cover").opacity, 1);
        }

        function test_long_name_does_not_cover_the_status() {
            card.isNonFiction = true;
            card.audioMode = "audiobook";
            set("Aleksandra Kowalska-Nowak", true);
            var status = findChild(card, "statusRow");
            var marks = findChild(card, "marksRow");
            wait(50);
            verify(status.x >= 0);
            verify(marks.x + marks.width <= card.width);
            verify(status.x + status.width <= marks.x, status.x + status.width + " / " + marks.x);
            card.isNonFiction = false;
            card.audioMode = "none";
        }

        function test_ribbon_lets_clicks_through() {
            set("Ania", true);
            mouseClick(card, card.width / 2, 110);
            compare(clicks.count, 1);
        }
    }
}
