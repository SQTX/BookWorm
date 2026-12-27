import QtQuick
import QtQuick.Templates as T
import BookWorm

// Scroll bar for a page. The standard one lies on top of the content and covered
// section counts and the edge of the last column.
//
//     ScrollBar.vertical: PageScrollBar { page: root; flickable: list }
//
// It stands in the margin to the right of the Flickable. The Flickable clips its
// children, so the bar belongs to the page instead: the page's root item, and not
// a layout, which would give it a cell. Leave `page` out where the content keeps
// its own margin, and the bar stays along the Flickable's inner edge.
T.ScrollBar {
    id: bar

    required property Flickable flickable
    property Item page: null

    // Reading x and y all the way up is what makes these follow the layout.
    function _offset(axis) {
        var sum = 0;
        for (var item = flickable; item && item !== page; item = item.parent)
            sum += item[axis];
        return sum;
    }

    parent: page ? page : flickable
    x: page ? _offset("x") + flickable.width + 4 : flickable.width - width
    y: page ? _offset("y") : 0
    height: flickable.height
    visible: flickable.visible && size < 1

    implicitWidth: 12
    padding: 3
    minimumSize: 0.06

    contentItem: Rectangle {
        implicitWidth: 6
        radius: 3
        color: Theme.textSecondary
        opacity: bar.pressed ? 0.9 : bar.hovered ? 0.7 : bar.active ? 0.55 : 0.3
        Behavior on opacity { NumberAnimation { duration: Theme.durationFast } }
    }
}
