import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtTest
import BookWorm

// The scroll bar stands beside the page, never on it.
Item {
    id: root
    width: 400
    height: 400

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 10

        Rectangle { id: header; Layout.fillWidth: true; Layout.preferredHeight: 40 }

        Flickable {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: 3000
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: PageScrollBar { id: bar; page: root; flickable: list }
        }
    }

    TestCase {
        name: "PageScrollBar"
        when: windowShown

        function init() {
            list.contentHeight = 3000;
            list.contentY = 0;
            header.Layout.preferredHeight = 40;
            wait(20);
        }

        function edge(item) { return item.mapToItem(root, 0, 0); }

        function test_stands_in_the_margin() {
            verify(bar.visible);
            verify(edge(bar).x >= edge(list).x + list.width);
            verify(edge(bar).x + bar.width <= root.width);
            compare(edge(bar).y, edge(list).y);
            compare(bar.height, list.height);
            compare(list.width, 360);
        }

        function test_follows_the_list() {
            header.Layout.preferredHeight = 90;
            tryCompare(list, "height", 260);
            compare(edge(bar).y, edge(list).y);
            compare(bar.height, 260);
        }

        function test_dragging_scrolls() {
            var p = edge(bar);
            mousePress(root, p.x + bar.width / 2, p.y + 10);
            mouseMove(root, p.x + bar.width / 2, p.y + 100);
            mouseRelease(root, p.x + bar.width / 2, p.y + 100);
            verify(list.contentY > 500);
        }

        function test_gone_when_everything_fits() {
            list.contentHeight = 100;
            tryCompare(bar, "visible", false);
        }
    }
}
