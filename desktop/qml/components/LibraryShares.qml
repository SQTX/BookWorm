import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import BookWorm
import "../logic/statistics.js" as Stats

// What the library is made of: a ring with the total inside, and every status
// named beside it with its count and share.
Panel {
    id: root

    // { read: 59, reading: 17, … }
    property var counts: ({})

    readonly property var shares: Stats.shares(counts)
    readonly property int total: shares.reduce(function (sum, s) { return sum + s.count; }, 0)
    // The status under the pointer, on the ring's list; "" for none.
    property string pointed: ""

    implicitHeight: 260

    Text {
        id: title
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: Theme.spacingLarge
        text: Theme.tr("Library Composition")
        color: Theme.textSecondary
        font.pixelSize: Theme.fontSizeMedium
        font.bold: true
    }

    Text {
        anchors.centerIn: parent
        visible: root.total === 0
        text: Theme.tr("No books in library yet")
        color: Theme.textSecondary
        font.italic: true
    }

    RowLayout {
        visible: root.total > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: title.bottom
        anchors.bottom: parent.bottom
        anchors.margins: Theme.spacingLarge
        spacing: Theme.spacingLarge

        Item {
            id: ring
            readonly property real thickness: 24
            // Smaller in a narrow window, so the names beside it fit.
            Layout.preferredWidth: Math.max(130, Math.min(170, root.width * 0.33))
            Layout.preferredHeight: Layout.preferredWidth

            Repeater {
                model: root.shares

                Shape {
                    id: slice
                    required property var modelData
                    // A gap between slices, unless one of them is the whole ring.
                    readonly property real gap: root.shares.length > 1 ? 2 : 0

                    anchors.fill: parent
                    preferredRendererType: Shape.CurveRenderer
                    opacity: root.pointed === "" || root.pointed === modelData.status ? 1 : 0.35
                    Behavior on opacity { NumberAnimation { duration: Theme.durationFast } }

                    ShapePath {
                        strokeColor: Theme.statusColor(slice.modelData.status)
                        strokeWidth: ring.thickness
                        fillColor: "transparent"
                        capStyle: ShapePath.FlatCap
                        PathAngleArc {
                            centerX: ring.width / 2
                            centerY: ring.height / 2
                            radiusX: (ring.width - ring.thickness) / 2
                            radiusY: radiusX
                            startAngle: -90 + slice.modelData.from + slice.gap / 2
                            sweepAngle: Math.max(0.5, slice.modelData.sweep - slice.gap)
                        }
                    }
                }
            }

            Column {
                anchors.centerIn: parent
                Text {
                    objectName: "libraryTotal"
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Theme.number(root.total)
                    color: Theme.textOnSurface
                    font.pixelSize: 30
                    font.bold: true
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    objectName: "libraryNoun"
                    // The noun alone, in the form this number takes.
                    text: Theme.books(root.total).replace(/^\S+ /, "")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSizeSmall
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            Repeater {
                model: root.shares

                Rectangle {
                    id: entry
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: 32
                    radius: Theme.radiusControl
                    color: hover.hovered ? Theme.hover : "transparent"

                    HoverHandler {
                        id: hover
                        onHoveredChanged: {
                            if (hovered)
                                root.pointed = entry.modelData.status;
                            else if (root.pointed === entry.modelData.status)
                                root.pointed = "";
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingMedium
                        anchors.rightMargin: Theme.spacingMedium
                        spacing: Theme.spacingMedium

                        Rectangle {
                            implicitWidth: 10
                            implicitHeight: 10
                            radius: 3
                            color: Theme.statusColor(entry.modelData.status)
                        }
                        Text {
                            objectName: "status-" + entry.modelData.status
                            Layout.fillWidth: true
                            text: Theme.statusLabel(entry.modelData.status)
                            color: Theme.textOnSurface
                            font.pixelSize: Theme.fontSizeMedium
                            elide: Text.ElideRight
                        }
                        Text {
                            objectName: "share-" + entry.modelData.status
                            text: Theme.number(entry.modelData.count)
                            color: Theme.textOnSurface
                            font.pixelSize: Theme.fontSizeMedium
                            font.bold: true
                        }
                        Text {
                            objectName: "percent-" + entry.modelData.status
                            Layout.preferredWidth: 38
                            text: entry.modelData.percent + "%"
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeMedium
                            horizontalAlignment: Text.AlignRight
                        }
                    }
                }
            }
        }
    }
}
