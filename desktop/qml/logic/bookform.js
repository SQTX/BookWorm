.pragma library

// Conversions between what the book form shows and what is stored.

// A comma-separated list as separate names, without blanks or repeats.
function split(text) {
    var result = [];
    (text || "").split(",").forEach(function (part) {
        var name = part.trim();
        if (name !== "" && indexOf(result, name) < 0)
            result.push(name);
    });
    return result;
}

// Position of `name` in `list`, ignoring case; -1 when absent.
function indexOf(list, name) {
    var wanted = name.toLowerCase();
    return list.findIndex(function (item) { return item.toLowerCase() === wanted; });
}

// 2026-09-01 → 01-09-2026. Anything else is shown as it is.
function toDisplay(iso) {
    var parts = (iso || "").split("-");
    return parts.length === 3 ? parts[2] + "-" + parts[1] + "-" + parts[0] : (iso || "");
}

// 01-09-2026 → 2026-09-01. Empty stays empty; null when it is not a date.
function toIso(text) {
    if (text.trim() === "")
        return "";
    var m = /^(\d{1,2})[-.\/](\d{1,2})[-.\/](\d{4})$/.exec(text.trim());
    if (!m)
        return null;
    var day = Number(m[1]), month = Number(m[2]), year = Number(m[3]);
    var date = new Date(year, month - 1, day);
    if (date.getMonth() !== month - 1 || date.getDate() !== day)
        return null;
    return m[3] + "-" + m[2].padStart(2, "0") + "-" + m[1].padStart(2, "0");
}

// An empty number field means the number is not known, which is stored as 0.
function toNumber(text) {
    return parseInt(text, 10) || 0;
}

// Counted as the database counts: an emoji is one character, though its length is two.
// Array.from() gets this wrong in Qt's engine.
function isLonger(text, limit) {
    return [...text].length > limit;
}
