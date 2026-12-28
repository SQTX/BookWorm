import QtQuick
import QtTest
import BookWorm

Item {
    id: page
    width: 570
    height: 500

    property var asked: []
    property var callbacks: []
    property var cancelled: []
    property var picked: []
    property int enters: 0

    property QtObject catalog: QtObject {
        function get(url, callback) {
            page.asked.push(url);
            page.callbacks.push(callback);
            return page.asked.length;
        }
        function cancel(id) { page.cancelled.push(id); }
    }

    // Stands for the dialog around the bar.
    Keys.onReturnPressed: ++enters
    Keys.onEnterPressed: ++enters

    Component {
        id: component
        BookLookupBar { width: page.width; language: "Polish"; onChosen: edition => page.picked.push(edition) }
    }

    TestCase {
        name: "BookLookupBar"
        when: windowShown

        readonly property string isbn: "9780306406157"

        function init() {
            Theme.language = "pl";
            page.asked = [];
            page.callbacks = [];
            page.cancelled = [];
            page.picked = [];
            page.enters = 0;
        }

        function make() {
            var bar = createTemporaryObject(component, page);
            waitForRendering(bar);
            return bar;
        }
        function child(bar, name) {
            var found = findChild(bar, name);
            verify(found, name);
            return found;
        }
        function search(text) {
            var bar = make();
            child(bar, "lookupText").text = text;
            mouseClick(child(bar, "lookupSearch"));
            return bar;
        }
        // Answers the request still waiting.
        function reply(body, ok) { page.callbacks[page.callbacks.length - 1](ok !== false, body); }
        function fail() { reply("", false); }

        function bn(titles) {
            return JSON.stringify({ bibs: titles.map(title => ({
                publicationYear: "1994", isbnIssn: "",
                marc: { fields: [{ "245": { subfields: [{ a: title }] } }] }
            })) });
        }
        readonly property string noBn: "{\"bibs\":[]}"
        readonly property string noDocs: "{\"docs\":[]}"

        function test_nothing_is_sent_before_search() {
            var bar = make();
            bar.reset("Solaris, Lem");
            child(bar, "lookupText").text = "Solaris";
            compare(page.asked, []);
            verify(!bar.busy);
        }

        function test_stops_at_the_first_catalogue_with_results() {
            var bar = search("Solaris");
            compare(page.asked.length, 1);
            verify(bar.busy);
            reply(bn(["Solaris"]));
            compare(page.asked.length, 1);
            verify(!bar.busy);
            compare(bar.message, "");
        }

        function test_asks_the_next_when_empty() {
            var bar = search(isbn);
            reply(noBn);
            compare(page.asked.length, 2);
            reply(noBn);
            compare(page.asked.length, 3);
            verify(page.asked[2].indexOf("openlibrary.org") >= 0, page.asked[2]);
            verify(bar.busy);
        }

        function test_one_isbn_result_is_chosen_at_once() {
            var bar = search("978-0-306-40615-7");
            reply(bn(["Solaris"]));
            compare(page.picked.length, 1);
            compare(page.picked[0].title, "Solaris");
            compare(page.picked[0].isbn, isbn);
            verify(!child(bar, "lookupResults").visible);
        }

        function test_several_results_are_listed() {
            var bar = search(isbn);
            reply(bn(["Solaris", "Eden"]));
            compare(page.picked, []);
            var list = child(bar, "lookupResults");
            tryCompare(list, "visible", true);
            compare(list.count, 2);
            verify(list.height <= 220);
            waitForRendering(bar);
            compare(list.itemAtIndex(0).height, list.itemAtIndex(1).height);
            compare(list.itemAtIndex(0).width, bar.width);
        }

        function test_long_list_is_capped_and_keeps_clear_of_the_scroll_bar() {
            var bar = search("Solaris");
            reply(bn(["A", "B", "C", "D", "E", "F", "G"]));
            var list = child(bar, "lookupResults");
            waitForRendering(bar);
            compare(list.parent.height, 220);
            verify(list.itemAtIndex(0).width <= bar.width - 12);
        }

        function test_one_title_result_is_still_listed() {
            var bar = search("Solaris");
            reply(bn(["Solaris"]));
            compare(page.picked, []);
            compare(child(bar, "lookupResults").count, 1);
        }

        function test_choosing_clears_the_list() {
            var bar = search("Solaris");
            reply(bn(["Solaris", "Eden"]));
            var list = child(bar, "lookupResults");
            child(bar, "lookupText").text = "Ede";
            compare(list.count, 2);
            waitForRendering(bar);
            var row = list.itemAtIndex(1);
            mouseClick(row, row.width - 5, row.height / 2);
            compare(page.picked.length, 1);
            compare(page.picked[0].title, "Eden");
            compare(list.count, 0);
            verify(!list.visible);
        }

        function test_catalogue_text_is_not_read_as_markup() {
            var bar = search("Solaris");
            reply(bn(["<b>Solaris</b>"]));
            var list = child(bar, "lookupResults");
            waitForRendering(bar);
            compare(findChild(list.itemAtIndex(0), "editionTitle").textFormat, Text.PlainText);
            compare(findChild(list.itemAtIndex(0), "editionDetails").textFormat, Text.PlainText);
            compare(findChild(list.itemAtIndex(0), "editionDetails").text, "1994");
        }

        function test_mistyped_isbn_sends_nothing() {
            var bar = search("9780306406158");
            compare(page.asked, []);
            verify(!bar.busy);
            compare(child(bar, "lookupMessage").text, "W tym numerze ISBN jest b\u0142\u0105d");
        }

        function test_nothing_found() {
            var bar = search("Solaris");
            reply(noBn);
            reply(noDocs);
            verify(!bar.busy);
            compare(bar.message, "Nic nie znaleziono. Sprawd\u017a pisowni\u0119, tak\u017ce polskie znaki.");
            verify(child(bar, "lookupMessage").visible);
        }

        function test_no_connection() {
            var bar = search("Solaris");
            fail();
            fail();
            verify(!bar.busy);
            compare(bar.message, "Brak po\u0142\u0105czenia z katalogami");
        }

        function test_some_did_not_answer_data() {
            return [{ tag: "failed", body: "", ok: false }, { tag: "unreadable", body: "<html>", ok: true },
                    { tag: "malformed", body: "{\"bibs\":[null]}", ok: true }];
        }
        function test_some_did_not_answer(d) {
            var bar = search("Solaris");
            reply(d.body, d.ok);
            compare(page.asked.length, 2);
            reply(noDocs);
            compare(bar.message, "Nie wszystkie katalogi odpowiedzia\u0142y. Spr\u00f3buj p\u00f3\u017aniej.");
        }

        function test_no_message_when_a_later_catalogue_has_it() {
            var bar = search("Solaris");
            fail();
            reply(JSON.stringify({ docs: [{ editions: { docs: [{ title: "Solaris" }] } }] }));
            compare(bar.message, "");
            compare(child(bar, "lookupResults").count, 1);
        }

        function test_cancel() {
            var bar = search("Solaris");
            verify(!child(bar, "lookupSearch").visible);
            waitForRendering(bar);
            mouseClick(child(bar, "lookupCancel"));
            compare(page.cancelled, [1]);
            verify(!bar.busy);
            verify(child(bar, "lookupSearch").visible);
            reply(noBn);
            compare(page.asked.length, 1);
            compare(bar.message, "");
        }

        function test_late_reply_after_reset_is_ignored() {
            var bar = search(isbn);
            bar.reset("Eden");
            compare(page.cancelled, [1]);
            compare(bar.text, "Eden");
            reply(bn(["Solaris"]));
            compare(page.picked, []);
            compare(page.asked.length, 1);
            verify(!bar.busy);
        }

        function test_a_new_search_drops_the_one_before() {
            var bar = search("Solaris");
            var late = page.callbacks[0];
            bar.text = "Eden";
            bar.search();
            compare(page.cancelled, [1]);
            late(true, bn(["Solaris"]));
            compare(child(bar, "lookupResults").count, 0);
            verify(bar.busy);
        }

        function test_closing_cancels_what_is_pending() {
            var bar = search("Solaris");
            bar.destroy();
            tryCompare(page, "cancelled", [1]);
        }

        function test_enter_searches_data() {
            return [{ tag: "return", key: Qt.Key_Return }, { tag: "enter", key: Qt.Key_Enter }];
        }
        function test_enter_searches(d) {
            var bar = make();
            var field = child(bar, "lookupText");
            field.text = "Solaris";
            field.forceActiveFocus();
            keyClick(d.key);
            compare(page.asked.length, 1);
            compare(page.enters, 0);
        }

        function test_field_and_button_are_level() {
            var bar = make();
            var field = child(bar, "lookupText"), button = child(bar, "lookupSearch");
            compare(field.height, Theme.controlHeight);
            compare(button.height, Theme.controlHeight);
            compare(field.y, button.y);
            compare(button.x + button.width, bar.width);
            var width = button.width;
            field.text = "Solaris";
            mouseClick(button);
            waitForRendering(bar);
            compare(child(bar, "lookupCancel").width, width);
        }
    }
}
