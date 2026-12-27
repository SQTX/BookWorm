import QtQuick
import QtTest
import "../../qml/logic/readingprogress.js" as Progress

TestCase {
    name: "ReadingProgress"

    function test_preview_data() {
        return [
            { tag: "forward",      from: 120, text: "145", total: 340, kind: "forward", page: 145, delta: 25,  percent: 43 },
            { tag: "correction",   from: 120, text: "100", total: 340, kind: "back",    page: 100, delta: -20, percent: 29 },
            { tag: "unchanged",    from: 120, text: "120", total: 340, kind: "same",    page: 120, delta: 0,   percent: 35 },
            { tag: "last page",    from: 120, text: "340", total: 340, kind: "finish",  page: 340, delta: 220, percent: 100 },
            { tag: "past the end", from: 120, text: "341", total: 340, kind: "over",    page: 341, delta: 221, percent: 100 },
            { tag: "empty",        from: 120, text: "",    total: 340, kind: "empty",   page: -1,  delta: 0,   percent: 0 },
            { tag: "not a number", from: 120, text: "abc", total: 340, kind: "empty",   page: -1,  delta: 0,   percent: 0 },
            { tag: "no length",    from: 0,   text: "80",  total: 0,   kind: "forward", page: 80,  delta: 80,  percent: -1 },
            { tag: "back to zero", from: 5,   text: "0",   total: 340, kind: "back",    page: 0,   delta: -5,  percent: 0 }
        ];
    }

    function test_preview(d) {
        var p = Progress.preview(d.from, d.text, d.total);
        compare(p.kind, d.kind);
        compare(p.page, d.page);
        compare(p.delta, d.delta);
        compare(p.percent, d.percent);
    }

    function test_step() {
        compare(Progress.step(120, "120", 25, 340), 145);
        compare(Progress.step(120, "145", 10, 340), 155);  // builds on what is typed
        compare(Progress.step(120, "330", 25, 340), 340);  // stops at the last page
        compare(Progress.step(120, "", 10, 340), 130);     // empty field: from the saved page
        compare(Progress.step(0, "80", 50, 0), 130);       // unknown length: no ceiling
    }
}
