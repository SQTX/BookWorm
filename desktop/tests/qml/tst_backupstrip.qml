import QtQuick
import QtTest
import BookWorm

// Run through tests/run-qml-tests.sh.
Item {
    id: page
    width: 900
    height: 200

    function daysAgo(n) { return new Date(Date.now() - n * 86400000).toISOString(); }

    Component {
        id: stripComponent
        BackupReminder { width: 800; libraryHasBooks: true; canBackUp: true }
    }

    TestCase {
        name: "BackupStrip"
        when: windowShown

        property var strip: null

        function make(props) {
            Theme.language = "en";
            strip = createTemporaryObject(stripComponent, page, props);
            verify(strip);
        }
        function part(name) { return findChild(strip, name); }

        function test_shown_when_due_data() {
            return [
                { tag: "never",        props: { lastRun: "" },          shown: true,  text: "No backup yet" },
                { tag: "23 days",      props: { lastRun: daysAgo(23) }, shown: true,  text: "No backup for 23 days" },
                { tag: "today",        props: { lastRun: daysAgo(0) },  shown: false, text: "" },
                { tag: "empty library", props: { lastRun: "", libraryHasBooks: false }, shown: false, text: "" },
                { tag: "monthly, day 20", props: { lastRun: daysAgo(20), automatic: true, intervalValue: 1, intervalUnit: "M" },
                  shown: false, text: "" }
            ];
        }
        function test_shown_when_due(d) {
            make(d.props);
            compare(strip.visible, d.shown);
            if (d.shown)
                compare(part("message").text, d.text);
        }

        // The timestamp of a backup made now is later than the launch.
        function test_goes_away_after_a_backup() {
            make({ lastRun: "" });
            wait(20);
            strip.lastRun = new Date().toISOString();
            compare(strip.visible, false);
        }

        function test_dismissed_until_next_launch() {
            make({ lastRun: "" });
            mouseClick(part("dismiss"));
            compare(strip.visible, false);
            make({ lastRun: "" });
            compare(strip.visible, true);
        }

        function test_actions() {
            make({ lastRun: "" });
            var backUp = createTemporaryQmlObject("import QtTest; SignalSpy { signalName: 'backUpRequested' }", page);
            var settings = createTemporaryQmlObject("import QtTest; SignalSpy { signalName: 'settingsRequested' }", page);
            backUp.target = settings.target = strip;
            mouseClick(part("backUp"));
            mouseClick(part("settings"));
            compare(backUp.count, 1);
            compare(settings.count, 1);
            compare(strip.visible, true);  // only a finished backup hides it
        }

        function test_cannot_back_up_without_pg_dump() {
            make({ lastRun: "", canBackUp: false });
            compare(part("backUp").enabledState, false);
        }

        function test_polish() {
            make({ lastRun: daysAgo(23) });
            Theme.language = "pl";
            compare(part("message").text, "Brak kopii zapasowej od 23 dni");
        }
    }
}
