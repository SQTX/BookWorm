.pragma library

// Whether the library has gone too long without a backup.
//
// `lastRunIso` is the time of the last successful backup, manual or automatic;
// empty when there has never been one.

var THRESHOLD_DAYS = 14;

var _MS_PER_DAY = 24 * 60 * 60 * 1000;
var _DAYS_PER_UNIT = { D: 1, M: 31, Y: 366 };

// Whole days, or -1 when there is no usable date: none recorded, unreadable, or
// in the future because the clock was wrong when it was written.
function daysSince(lastRunIso, nowMs) {
    var last = new Date(lastRunIso).getTime();
    if (lastRunIso === "" || isNaN(last) || last > nowMs)
        return -1;
    return Math.floor((nowMs - last) / _MS_PER_DAY);
}

// Someone who chose monthly backups is not late on day 14, so a longer automatic
// interval replaces the threshold. A shorter one does not: by day 14 it has
// already failed more than once.
function isOverdue(lastRunIso, nowMs, automatic, intervalValue, intervalUnit) {
    var days = daysSince(lastRunIso, nowMs);
    if (days < 0)
        return true;
    var interval = automatic ? intervalValue * (_DAYS_PER_UNIT[intervalUnit] || 1) : 0;
    return days >= Math.max(THRESHOLD_DAYS, interval);
}
