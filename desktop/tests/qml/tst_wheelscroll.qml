import QtQuick
import QtTest
import BookWorm

// A mouse wheel moves a page by a fixed step per notch, however fast it turns.
Item {
    id: root
    width: 400
    height: 400

    Flickable {
        id: page
        anchors.fill: parent
        contentHeight: 3000
        boundsBehavior: Flickable.StopAtBounds

        WheelScroll { id: wheel }

        // Stands in for a card: takes clicks, leaves the wheel alone.
        MouseArea { id: card; width: 400; height: 3000; hoverEnabled: true }

        // A scrolling box inside the page keeps its own wheel.
        Flickable {
            id: inner
            y: 100; width: 200; height: 100
            contentHeight: 1000
            Rectangle { width: 200; height: 1000 }
        }
    }

    SignalSpy { id: clicks; target: card; signalName: "clicked" }

    TestCase {
        name: "WheelScroll"
        when: windowShown

        function init() {
            tryCompare(wheel, "moving", false);
            page.contentY = 0;
            inner.contentY = 0;
            clicks.clear();
        }

        function test_one_notch() {
            mouseWheel(root, 300, 300, 0, -120);
            tryCompare(page, "contentY", wheel.step);
        }

        function test_fast_notches_all_count() {
            for (var i = 0; i < 8; ++i) {
                mouseWheel(root, 300, 300, 0, -120);
                wait(15);
            }
            tryCompare(page, "contentY", 8 * wheel.step);
        }

        function test_stops_at_both_ends() {
            mouseWheel(root, 300, 300, 0, 120);
            wait(250);
            compare(page.contentY, 0);
            page.contentY = 2590;
            mouseWheel(root, 300, 300, 0, -120);
            tryCompare(page, "contentY", 2600);
        }

        function test_turning_back_is_immediate() {
            for (var i = 0; i < 3; ++i)
                mouseWheel(root, 300, 300, 0, -120);
            mouseWheel(root, 300, 300, 0, 120);
            tryCompare(page, "contentY", 2 * wheel.step);
        }

        function test_inner_box_keeps_its_wheel() {
            mouseWheel(root, 100, 150, 0, -120);
            tryVerify(() => inner.contentY > 0);
            compare(page.contentY, 0);
        }

        function test_clicks_pass_through() {
            mouseClick(root, 300, 300);
            compare(clicks.count, 1);
        }
    }
}
