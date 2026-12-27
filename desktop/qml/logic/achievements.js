.pragma library

// Entries by family, in catalogue order. A filter ("unlocked", "locked") drops
// entries and empty families, but the counts still describe the whole family.
function groups(entries, filter) {
    var out = [], byFamily = {};
    entries.forEach(function (entry) {
        var group = byFamily[entry.family];
        if (!group) {
            group = byFamily[entry.family] = { family: entry.family, unlocked: 0, total: 0, entries: [] };
            out.push(group);
        }
        group.total++;
        if (entry.unlocked)
            group.unlocked++;
        if (filter === "unlocked" ? entry.unlocked : filter === "locked" ? !entry.unlocked : true)
            group.entries.push(entry);
    });
    return out.filter(function (group) { return group.entries.length > 0; });
}

// The started ones closest to being earned.
function nearest(entries, count) {
    return entries
        .filter(function (entry) { return !entry.unlocked && entry.progress > 0; })
        .sort(function (a, b) { return b.progress - a.progress; })
        .slice(0, count);
}
