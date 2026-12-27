import QtQuick
import QtQuick.Layouts
import BookWorm
import "../logic/backupreminder.js" as Reminder

// "No backup for 23 days" — a strip above the page, shown at launch when the
// library has gone too long without one.
//
// Dismissing it lasts until the next launch: a reminder that can be silenced for
// good is the state this library was already in.
Panel {
    id: strip

    property bool libraryHasBooks: false
    property bool canBackUp: true
    property string lastRun: ""
    property bool automatic: false
    property int intervalValue: 7
    property string intervalUnit: "D"

    signal backUpRequested()
    signal settingsRequested()

    property bool _dismissed: false
    // The clock is read here, each time lastRun changes, and not once at launch:
    // a backup made since then would otherwise look like one from the future.
    readonly property int _days: Reminder.daysSince(lastRun, Date.now())
    readonly property bool _due: Reminder.isOverdue(lastRun, Date.now(), automatic,
                                                    intervalValue, intervalUnit)

    visible: libraryHasBooks && _due && !_dismissed
    implicitHeight: row.implicitHeight + 2 * Theme.spacingMedium
    border.color: Theme.priority

    RowLayout {
        id: row
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: Theme.spacingLarge
        anchors.rightMargin: Theme.spacingMedium
        spacing: Theme.spacingMedium

        Text {
            objectName: "message"
            Layout.fillWidth: true
            text: strip._days < 0 ? Theme.tr("No backup yet")
                                  : Theme.tr("No backup for %1 days").arg(strip._days)
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeMedium
            elide: Text.ElideRight
        }
        AppButton {
            objectName: "backUp"
            text: Theme.tr("Back Up Now")
            enabledState: strip.canBackUp
            onClicked: strip.backUpRequested()
        }
        AppButton {
            objectName: "settings"
            variant: "outline"
            text: Theme.tr("Settings")
            onClicked: strip.settingsRequested()
        }
        AppButton {
            objectName: "dismiss"
            variant: "ghost"
            text: "\u2715"
            Accessible.role: Accessible.Button
            Accessible.name: Theme.tr("Close")
            onClicked: strip._dismissed = true
        }
    }
}
