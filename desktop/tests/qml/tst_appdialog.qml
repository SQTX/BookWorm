import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtTest
import BookWorm

// Run through tests/run-qml-tests.sh. The smallest window there is.
Item {
    id: page
    width: 900
    height: 600

    property var calls: []

    Component {
        id: question
        AppDialog {
            title: "Title"
            text: "Text"
            otherText: "Other"
            acceptText: "Accept"
            onConfirmed: page.calls.push("confirmed")
            onAccepted: page.calls.push("accepted")
            onRejected: page.calls.push("rejected")
            onOtherChosen: { page.calls.push("other"); close(); }
        }
    }
    // Like the editor of a session: it closes itself, and only when it is not refused.
    Component {
        id: editor
        AppDialog {
            property bool refused: true
            closePolicy: Dialog.NoAutoClose
            title: "Title"
            acceptText: "Accept"
            closesOnConfirm: false
            onConfirmed: { page.calls.push("save"); if (!refused) close(); }
            Item { objectName: "fields"; Layout.fillWidth: true; Layout.preferredHeight: 260 }
        }
    }

    TestCase {
        name: "AppDialog"
        when: windowShown

        function init() { page.calls = []; Theme.language = "en"; }
        function make(component, props) {
            var dialog = createTemporaryObject(component, page, props || {});
            show(dialog);
            return dialog;
        }
        function show(dialog) { dialog.open(); tryCompare(dialog, "opened", true); }
        function button(dialog, name) { return findChild(dialog.contentItem, name); }

        function test_a_double_click_answers_once_data() {
            return [{ tag: "dialogCancel", calls: ["rejected"] }, { tag: "dialogOther", calls: ["other"] },
                    { tag: "dialogAccept", calls: ["confirmed", "accepted"] }];
        }
        function test_a_double_click_answers_once(d) {
            var dialog = make(question);
            for (var round = 0; round < 2; ++round) {   // As good as new when opened again.
                page.calls = [];
                mouseClick(button(dialog, d.tag));
                compare(dialog.visible, true);   // Still fading out.
                mouseClick(button(dialog, d.tag));
                mouseClick(button(dialog, "dialogAccept"));
                mouseClick(button(dialog, "dialogCancel"));
                compare(page.calls, d.calls);
                tryCompare(dialog, "visible", false);
                compare(page.calls, d.calls);
                show(dialog);
            }
        }
        function test_opened_again_while_it_closes() {
            var dialog = make(question);
            mouseClick(button(dialog, "dialogCancel"));
            show(dialog);
            mouseClick(button(dialog, "dialogAccept"));
            compare(page.calls, ["rejected", "confirmed", "accepted"]);
        }
        function test_a_refused_answer_can_be_given_again() {
            var dialog = make(editor);
            mouseClick(button(dialog, "dialogAccept"));
            compare(dialog.opened, true);
            dialog.refused = false;
            mouseClick(button(dialog, "dialogAccept"));
            mouseClick(button(dialog, "dialogAccept"));
            compare(page.calls, ["save", "save"]);
        }

        function test_long_text_leaves_room_for_the_buttons_data() {
            return [{ tag: "question", component: question }, { tag: "editor", component: editor }];
        }
        function test_long_text_leaves_room_for_the_buttons(d) {
            var dialog = make(d.component, { text: "W".repeat(500) });
            verify(dialog.y >= 0 && dialog.y + dialog.height <= page.height, dialog.height);
            var accept = button(dialog, "dialogAccept");
            verify(accept.mapToItem(page, 0, accept.height).y <= page.height);
            verify(button(dialog, "dialogText").truncated);
            compare(button(dialog, "dialogText").width, dialog.availableWidth);
        }
    }
}
