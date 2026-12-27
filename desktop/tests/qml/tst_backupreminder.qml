import QtTest
import "../../qml/logic/backupreminder.js" as R

TestCase {
    name: "BackupReminder"

    readonly property double now: Date.parse("2026-12-27T12:00:00Z")

    function test_days_since() {
        compare(R.daysSince("", now), -1);
        compare(R.daysSince("nonsense", now), -1);
        compare(R.daysSince("2027-01-05T12:00:00Z", now), -1);
        compare(R.daysSince("2026-12-04T12:00:00Z", now), 23);
    }

    function test_overdue_data() {
        return [
            { tag: "never",                 last: "",                     auto: false, n: 7, unit: "D", due: true },
            { tag: "13 days",               last: "2026-12-14T12:00:00Z", auto: false, n: 7, unit: "D", due: false },
            { tag: "14 days",               last: "2026-12-13T12:00:00Z", auto: false, n: 7, unit: "D", due: true },
            { tag: "just now",              last: "2026-12-27T12:00:00Z", auto: false, n: 7, unit: "D", due: false },
            { tag: "monthly, day 20",       last: "2026-12-07T12:00:00Z", auto: true,  n: 1, unit: "M", due: false },
            { tag: "monthly but off",       last: "2026-12-07T12:00:00Z", auto: false, n: 1, unit: "M", due: true },
            { tag: "weekly is failing",     last: "2026-12-07T12:00:00Z", auto: true,  n: 7, unit: "D", due: true },
            { tag: "clock was in future",   last: "2027-01-05T12:00:00Z", auto: true,  n: 1, unit: "Y", due: true }
        ];
    }
    function test_overdue(d) {
        compare(R.isOverdue(d.last, now, d.auto, d.n, d.unit), d.due);
    }
}
