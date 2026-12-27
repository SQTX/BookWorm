import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BookWorm
import "../logic/challenges.js" as Challenges

Item {
    id: challengesPage

    signal bookSelected(int bookId)

    property var challenges: []

    readonly property var running: challenges.filter(c => _ongoing(c))
    // The one that ended last comes first.
    readonly property var past: challenges.filter(c => !_ongoing(c)).reverse()

    // Under way, or yet to begin.
    function _ongoing(challenge) {
        var state = Challenges.info(challenge, Qt.formatDate(new Date(), "yyyy-MM-dd")).state;
        return state === "active" || state === "upcoming";
    }

    function loadChallenges() {
        challenges = bookController.getChallenges();
    }

    Component.onCompleted: loadChallenges()

    Connections {
        target: bookController
        function onBooksChanged() { challengesPage.loadChallenges(); }
    }

    // The figures depend on the date; a window left open must not keep yesterday's.
    Timer {
        interval: 600000
        running: true
        repeat: true
        onTriggered: challengesPage.loadChallenges()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        spacing: Theme.sectionGap

        PageHeader {
            Layout.fillWidth: true
            title: Theme.tr("Challenges")
            subtitle: {
                if (challengesPage.challenges.length === 0)
                    return "";
                var done = challengesPage.challenges.filter(c => c.progress >= 1).length;
                return Theme.tr("Active") + ": " + challengesPage.running.length
                       + "  \u00B7  " + Theme.tr("Completed") + ": " + done;
            }

            AppButton {
                variant: "primary"
                text: Theme.tr("New challenge")
                onClicked: challengeDialog.openNew()
            }
        }

        Flickable {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: column.implicitHeight
            clip: true
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: PageScrollBar { page: challengesPage; flickable: scroller }
            WheelScroll {}

            ColumnLayout {
                id: column
                width: parent.width
                spacing: Theme.spacingLarge

                Cards { model: challengesPage.running }

                SectionLabel {
                    Layout.topMargin: challengesPage.running.length > 0 ? Theme.spacingMedium : 0
                    visible: challengesPage.past.length > 0
                    text: Theme.tr("Past challenges")
                    accent: Theme.primary
                }
                Cards { model: challengesPage.past }

                EmptyState {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spacingXXL
                    visible: challengesPage.challenges.length === 0
                    icon: "qrc:/qt/qml/BookWorm/src/img/icons/challenges.svg"
                    title: Theme.tr("No challenges yet")
                    hint: Theme.tr("Set a target — books, pages, or pages per day — and a deadline, and track how you are doing against it.")
                    actionText: Theme.tr("New challenge")
                    onActionClicked: challengeDialog.openNew()
                }
            }
        }
    }

    component Cards: Repeater {
        ChallengeCard {
            required property var modelData
            Layout.fillWidth: true
            challenge: modelData
            books: bookController.getBooksForChallenge(modelData.id)
            onBookSelected: id => challengesPage.bookSelected(id)
            onEditRequested: challengeDialog.openFor(modelData)
            onDeleteRequested: {
                deleteConfirm.challenge = modelData;
                deleteConfirm.open();
            }
        }
    }

    ChallengeDialog {
        id: challengeDialog
        onSaved: challengesPage.loadChallenges()
    }

    Dialog {
        id: deleteConfirm
        objectName: "deleteConfirm"
        property var challenge: ({})

        title: Theme.tr("Delete challenge")
        modal: true
        width: 360
        anchors.centerIn: parent
        standardButtons: Dialog.Cancel | Dialog.Yes
        Material.theme: Theme.isDark ? Material.Dark : Material.Light
        Material.accent: Theme.primary
        background: Panel { elevated: true }

        Text {
            width: parent.width
            text: Theme.tr("Are you sure you want to delete") + " \"" + (deleteConfirm.challenge.name || "") + "\"?"
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeMedium
            wrapMode: Text.Wrap
        }

        onAccepted: {
            bookController.deleteChallenge(challenge.id);
            challengesPage.loadChallenges();
        }
    }
}
