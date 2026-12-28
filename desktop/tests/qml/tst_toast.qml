import QtQuick
import QtQuick.Controls
import QtTest
import BookWorm

Item {
    id: page
    width: 900
    height: 600

    Toast { id: toast }

    Dialog {
        id: dialog
        modal: true
        width: 300
        height: 200
        anchors.centerIn: parent
        contentItem: Item {
            MouseArea { id: button; property int clicks: 0; anchors.fill: parent; onClicked: ++clicks }
        }
    }

    TestCase {
        name: "Toast"
        when: windowShown

        function cleanup() {
            toast.close();
            dialog.close();
            tryCompare(toast, "visible", false);
            tryCompare(dialog, "visible", false);
        }

        function test_shows_and_goes_away() {
            toast.show("Zapisano");
            tryCompare(toast, "opened", true);
            compare(toast.text, "Zapisano");
            fuzzyCompare(toast.x + toast.width / 2, page.width / 2, 1);
            tryCompare(toast, "visible", false, 5000);
        }

        function test_a_second_message_replaces_the_first() {
            toast.show("one");
            tryCompare(toast, "opened", true);
            toast.show("two");
            compare(toast.text, "two");
            verify(toast.visible);
        }

        // A dialog that stays open after a failure must not hide the reason.
        function test_shows_above_a_dialog() {
            dialog.open();
            tryCompare(dialog, "opened", true);
            toast.show("Nie uda\u0142o si\u0119");
            tryCompare(toast, "opened", true);
            verify(toast.z > dialog.z);
            mouseClick(button);
            compare(button.clicks, 1);
            verify(dialog.opened);
        }

        function test_a_long_message_stays_in_the_window() {
            toast.show("bardzo d\u0142ugi komunikat ".repeat(20));
            tryCompare(toast, "opened", true);
            verify(toast.x >= 0 && toast.x + toast.width <= page.width);
            verify(toast.y >= 0 && toast.y + toast.height <= page.height);
            verify(!toast.contentItem.truncated);
        }
    }
}
