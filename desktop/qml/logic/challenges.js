.pragma library

// Where a reading challenge stands against its deadline.

var DAY = 24 * 60 * 60 * 1000;

function _day(iso) {
    var p = iso.split("-");
    return Math.round(Date.UTC(Number(p[0]), Number(p[1]) - 1, Number(p[2])) / DAY);
}

// state:    "done" | "active" | "missed" | "upcoming"; the day of the deadline still counts
// daysToStart: days until it begins, 0 once it has
// daysLeft: days after today, 0 on the last one
// expected: how much of the time has passed, 0..1
// left:     books or pages still missing
// perDay:   how many a day would do it, today (or the first day) included
// ahead:    books or pages above (+) or below (−) an even pace
function info(challenge, today) {
    var start = _day(challenge.createdAt), end = _day(challenge.deadline), now = _day(today);
    var total = Math.max(1, end - start + 1);
    var upcoming = now < start && challenge.progress < 1;
    var elapsed = upcoming ? 0 : Math.min(total, Math.max(1, now - start + 1));
    var goal = challenge.targetValue, current = challenge.currentValue;
    // The daily target reports an average; the work behind it is pages.
    if (challenge.metric === "pages_per_day") {
        goal *= total;
        current = Math.round(current * elapsed);
    }
    var daysLeft = Math.max(0, end - now);
    var left = Math.max(0, goal - current);
    return {
        state: challenge.progress >= 1 ? "done" : now > end ? "missed" : upcoming ? "upcoming" : "active",
        daysToStart: Math.max(0, start - now),
        daysLeft: daysLeft,
        expected: elapsed / total,
        left: left,
        perDay: left / (upcoming ? total : daysLeft + 1),
        // Only whole books are due; the epsilon keeps 3 from becoming 2.999….
        ahead: Math.round(current - Math.floor(goal * elapsed / total + 1e-9))
    };
}
