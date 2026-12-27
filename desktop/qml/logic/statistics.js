.pragma library

// Arithmetic behind the statistics page.

// Names people use for one genre. Statistics count them together; the books keep
// whatever was typed.
var _GENRE_NAMES = {
    "sci-fi": "Science Fiction",
    "sci fi": "Science Fiction",
    "scifi": "Science Fiction"
};

// `rows` is [{ genre, count }] with the genre field as stored, which may list
// several separated by commas. A book counts once towards each of its genres.
function genres(rows) {
    var totals = new Map();
    for (var i = 0; i < rows.length; i++) {
        var seen = new Set();
        var parts = rows[i].genre.split(",");
        for (var j = 0; j < parts.length; j++) {
            var name = parts[j].trim();
            if (_GENRE_NAMES.hasOwnProperty(name.toLowerCase()))
                name = _GENRE_NAMES[name.toLowerCase()];
            var key = name.toLowerCase();
            if (key === "" || seen.has(key))
                continue;
            seen.add(key);
            if (!totals.has(key))
                totals.set(key, { genre: name, count: 0 });
            totals.get(key).count += rows[i].count;
        }
    }
    var result = [];
    totals.forEach(function (entry) { result.push(entry); });
    result.sort(function (a, b) {
        return b.count - a.count || a.genre.localeCompare(b.genre);
    });
    return result;
}

// The most read genre, or two when they tie. "…" stands for the rest of a longer tie.
function leadingGenres(sorted) {
    var tied = sorted.filter(function (g) { return g.count === sorted[0].count; })
                     .map(function (g) { return g.genre; });
    return tied.slice(0, 2).join(", ") + (tied.length > 2 ? "\u2026" : "");
}

function yearComparison(booksPerYear, year) {
    function find(wanted) {
        for (var i = 0; i < booksPerYear.length; i++)
            if (booksPerYear[i].year === wanted)
                return booksPerYear[i];
        return { count: 0, totalPages: 0 };
    }
    var now = find(year), before = find(year - 1);
    return { books: now.count, pages: now.totalPages,
             previousBooks: before.count, previousPages: before.totalPages };
}

// An axis for counting whole things: the labels are integers, so the step must be
// one too, or neighbouring lines round to the same number.
function countAxis(most) {
    var step = 1;
    for (var power = 1; most / step > 6; power *= 10) {
        var choices = [power, 2 * power, 5 * power, 10 * power];
        for (var i = 0; i < choices.length && most / step > 6; i++)
            step = choices[i];
    }
    var steps = Math.max(1, Math.ceil(most / step));
    return { max: steps * step, ticks: steps + 1 };
}

// The books of each status as slices of a circle, empty ones left out:
// [{ status, count, percent, from, sweep }], angles in degrees. The percents are
// whole and add up to a hundred; what rounding down leaves goes to the slices
// that lost the most.
function shares(counts) {
    var order = ["read", "reading", "planned", "abandoned"];
    var total = 0;
    for (var i = 0; i < order.length; i++)
        total += counts[order[i]] || 0;
    var result = [], from = 0, left = 100;
    for (var j = 0; j < order.length; j++) {
        var count = counts[order[j]] || 0;
        if (count === 0)
            continue;
        var exact = 100 * count / total;
        var slice = { status: order[j], count: count, percent: Math.floor(exact),
                      from: from, sweep: 360 * count / total, lost: exact - Math.floor(exact) };
        from += slice.sweep;
        left -= slice.percent;
        result.push(slice);
    }
    result.slice().sort(function (a, b) { return b.lost - a.lost; })
          .slice(0, left).forEach(function (slice) { slice.percent++; });
    return result;
}
