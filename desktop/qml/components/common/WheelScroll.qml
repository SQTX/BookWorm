import QtQuick

// Mouse wheel for a scrolling page. Put it inside the Flickable:
//
//     Flickable { WheelScroll {} … }      also ListView and GridView
//
// Left to itself a Flickable turns every notch into a small flick, and notches in
// quick succession replace one another: eight of them moved the Library by less
// than one row. Here each notch is worth the same and they add up.
//
// Lies behind the page's content, so a scrolling box inside the page still gets
// the wheel first. Trackpads report exact pixels and are left to the Flickable.
MouseArea {
    id: wheelArea

    // Children of a Flickable are placed on its contentItem.
    readonly property Flickable flickable: parent.parent as Flickable
    property real step: 120
    readonly property bool moving: glide.running

    y: flickable ? flickable.contentY : 0
    width: flickable ? flickable.width : 0
    height: flickable ? flickable.height : 0
    z: -1
    acceptedButtons: Qt.NoButton

    onWheel: (wheel) => {
        if (wheel.pixelDelta.y !== 0 || wheel.angleDelta.y === 0) {
            glide.stop();
            wheel.accepted = false;
            return;
        }
        var top = flickable.originY;
        var bottom = Math.max(top, top + flickable.contentHeight - flickable.height);
        var from = glide.running ? glide.to : flickable.contentY;
        var to = Math.max(top, Math.min(bottom, from - wheel.angleDelta.y / 120 * step));
        glide.stop();
        flickable.cancelFlick();
        glide.from = flickable.contentY;
        glide.to = to;
        glide.start();
    }

    NumberAnimation {
        id: glide
        target: wheelArea.flickable
        property: "contentY"
        duration: 140
        easing.type: Easing.OutCubic
    }
}
