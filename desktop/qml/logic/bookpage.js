.pragma library

// What the book page works out from dates and reading sessions.

var DAY = 24 * 60 * 60 * 1000;

function _utc(iso) {
    var p = iso.split("-");
    return Date.UTC(Number(p[0]), Number(p[1]) - 1, Number(p[2]));
}

// Days from the first to the last, both counted; 0 when either is unknown.
function daysBetween(from, to) {
    if (!from || !to)
        return 0;
    return Math.max(0, Math.round((_utc(to) - _utc(from)) / DAY) + 1);
}

// Pace is counted as on the Statistics page: pages over the days read on, from
// progress updates alone, because finishing a book records all that was left.
function reading(sessions, pagesLeft, today) {
    var perDay = [], days = {}, pages = 0;
    sessions.forEach(function (s) {
        var read = s.pageEnd - s.pageStart;
        var last = perDay[perDay.length - 1];
        if (last && last.date === s.date)
            last.pages += read;
        else
            perDay.push({ date: s.date, pages: read });
        if (s.source === "manual") {
            days[s.date] = true;
            pages += read;
        }
    });
    var count = Object.keys(days).length;
    var pace = count > 0 ? pages / count : 0;
    var finish = pace > 0 && pagesLeft > 0
        ? new Date(_utc(today) + Math.ceil(pagesLeft / pace) * DAY).toISOString().substring(0, 10) : "";
    return { days: count, pace: pace, finish: finish, perDay: perDay };
}
