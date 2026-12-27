.pragma library

// What a typed page number means, kept apart from the dialog that shows it so it
// can be tested without a window. A `total` of 0 means the length is unknown:
// there is then no ceiling and no percentage (reported as -1).

function _parse(text) {
    return /^\d+$/.test(text) ? parseInt(text, 10) : -1;
}

function percent(page, total) {
    if (total <= 0)
        return -1;
    return Math.round(Math.min(page / total, 1) * 100);
}

// kind: "empty" | "over" | "finish" | "same" | "forward" | "back"
function preview(from, text, total) {
    var page = _parse(text);
    if (page < 0)
        return { kind: "empty", page: -1, delta: 0, percent: 0 };

    var kind;
    if (total > 0 && page > total)
        kind = "over";
    else if (total > 0 && page === total)
        kind = "finish";
    else if (page === from)
        kind = "same";
    else
        kind = page > from ? "forward" : "back";

    return { kind: kind, page: page, delta: page - from, percent: percent(page, total) };
}

// The page after a "+N" press, counted from what is typed, or from the saved
// page when the field is empty.
function step(from, text, add, total) {
    var page = _parse(text);
    var next = (page < 0 ? from : page) + add;
    return total > 0 ? Math.min(next, total) : next;
}
