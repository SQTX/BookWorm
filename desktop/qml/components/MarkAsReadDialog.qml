import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BookWorm

// Finishing a book: an optional rating and a few words about it.
Dialog {
    id: markAsReadDialog
    readonly property int rating: markStarRating.selectedRating
    readonly property string review: markReviewField.text

    onAboutToShow: {
        markStarRating.selectedRating = 0;
        markReviewField.text = "";
    }

    title: Theme.tr("Mark as Read")
    modal: true
    anchors.centerIn: parent
    width: 380
    standardButtons: Dialog.Cancel | Dialog.Ok

    Material.accent: Theme.primary

    background: Rectangle {
        radius: Theme.radiusMedium
        color: Theme.surface
        border.width: 1
        border.color: Theme.divider
    }

    ColumnLayout {
        width: parent.width
        spacing: Theme.spacingMedium

        // Star rating
        Text {
            text: Theme.tr("Rating")
            color: Theme.textSecondary
            font.pixelSize: Theme.fontSizeSmall
        }

        Row {
            id: markStarRating
            property int selectedRating: 0
            readonly property var labels: ["", Theme.tr("Bad"), Theme.tr("Weak"), Theme.tr("Average"), Theme.tr("Good"), Theme.tr("Very good"), Theme.tr("Excellent")]
            Layout.alignment: Qt.AlignHCenter
            spacing: 4

            Repeater {
                model: 6
                Text {
                    required property int index
                    text: index < markStarRating.selectedRating ? "\u2605" : "\u2606"
                    color: index < markStarRating.selectedRating
                           ? Theme.primary : Theme.textSecondary
                    font.pixelSize: 32

                    MouseArea {
                        id: markStarMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (markStarRating.selectedRating === index + 1)
                                markStarRating.selectedRating = 0;
                            else
                                markStarRating.selectedRating = index + 1;
                        }
                    }

                    ToolTip.visible: markStarMouse.containsMouse
                    ToolTip.delay: 300
                    ToolTip.text: (index + 1) + " \u2014 " + markStarRating.labels[index + 1]
                }
            }
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: markStarRating.selectedRating > 0
                  ? markStarRating.selectedRating + " / 6 \u2014 " + markStarRating.labels[markStarRating.selectedRating]
                  : Theme.tr("Not rated")
            color: Theme.textSecondary
            font.pixelSize: Theme.fontSizeSmall
        }

        // Review
        Text {
            text: Theme.tr("Review")
            color: Theme.textSecondary
            font.pixelSize: Theme.fontSizeSmall
            Layout.topMargin: Theme.spacingSmall
        }

        Rectangle {
            Layout.fillWidth: true
            height: 100
            radius: Theme.radiusSmall
            color: Theme.surfaceVariant
            border.width: 1
            border.color: Theme.divider

            Flickable {
                anchors.fill: parent
                anchors.margins: Theme.spacingSmall
                contentHeight: markReviewField.implicitHeight
                clip: true

                TextArea {
                    id: markReviewField
                    width: parent.width
                    placeholderText: Theme.tr("Write your review...")
                    color: Theme.textOnSurface
                    font.pixelSize: Theme.fontSizeMedium
                    wrapMode: TextArea.Wrap
                    background: null
                }
            }
        }
    }
}
