#include "achievementmanager.h"

#include "../database/databasemanager.h"
#include "../database/library.h"
#include "../database/transaction.h"

#include <QDate>
#include <QDateTime>
#include <QDebug>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariantMap>

#include <algorithm>

using BookWorm::Achievements::Definition;
using BookWorm::Achievements::Metric;

namespace {

/**
 * The row that marks the catalogue as having been seeded.
 *
 * Stored in the same table as the achievements, under a key no achievement can
 * have — a separate table for one boolean would be a heavier thing to migrate
 * and to back up. The leading underscores keep it out of the browse view, which
 * only ever looks up keys the catalogue names.
 */
const QString SEED_MARKER = QStringLiteral("__seeded__");

const QString NOW = QString::fromLatin1(BookWorm::Library::NOW_SQL);

/** An instant as the page shows it: the local time, without a zone. */
QString localTime(const QVariant &instant)
{
    return instant.toDateTime().toLocalTime().toString(Qt::ISODate);
}

/** @returns the single integer a scalar aggregate produced, or 0. */
int scalar(QSqlQuery &q)
{
    if (!q.next())
        return 0;
    return q.value(0).toInt();
}

} // namespace

AchievementManager::AchievementManager(QObject *parent)
    : QObject(parent)
{
    loadUnlocked();
    if (!m_unlocked.contains(SEED_MARKER))
        seedSilently();
}

int AchievementManager::unlockedCount() const
{
    const auto &all = BookWorm::Achievements::catalog();
    return int(std::count_if(all.begin(), all.end(), [this](const Definition &def) {
        return m_unlocked.contains(def.key);
    }));
}

void AchievementManager::reload()
{
    loadUnlocked();
    seedSilently();
    emit changed();
}

void AchievementManager::loadUnlocked()
{
    m_unlocked.clear();

    QSqlQuery q(DatabaseManager::instance().database());
    if (!q.exec(QStringLiteral("SELECT key, unlocked_at, shown_at FROM achievements_unlocked"))) {
        qWarning() << "achievements: cannot read unlocks:" << q.lastError().text();
        return;
    }

    while (q.next()) {
        Record record;
        record.unlockedAt = localTime(q.value(1));
        // Null stays an empty string rather than becoming an epoch date, so
        // "never shown" is distinguishable from "shown in 1970".
        if (!q.value(2).isNull())
            record.shownAt = localTime(q.value(2));
        m_unlocked.insert(q.value(0).toString(), record);
    }
}

QHash<Metric, int> AchievementManager::measure() const
{
    QHash<Metric, int> values;
    QSqlQuery q(DatabaseManager::instance().database());

    q.exec(QStringLiteral("SELECT COUNT(*) FROM books"));
    values[Metric::LibrarySize] = scalar(q);

    q.exec(QStringLiteral("SELECT COUNT(*) FROM books WHERE status = 'read'"));
    values[Metric::BooksRead] = scalar(q);

    // The year of end_date, not of created_at: a book entered today and finished
    // two years ago belongs to the year it was read.
    q.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM books "
        " WHERE status = 'read' AND CAST(strftime('%Y', end_date) AS INTEGER) = :year"));
    q.bindValue(QStringLiteral(":year"), QDate::currentDate().year());
    q.exec();
    values[Metric::BooksReadThisYear] = scalar(q);

    q.exec(QStringLiteral(
        "SELECT COALESCE(SUM(page_count), 0) FROM books "
        " WHERE status = 'read' AND page_count IS NOT NULL"));
    values[Metric::PagesRead] = scalar(q);

    // A series counts only with more than one book in it. A one-book "series"
    // would otherwise make "finish every book in a series" fire on any book
    // that happened to have the field filled in, which is not the achievement.
    q.exec(QStringLiteral(
        "SELECT COUNT(*) FROM ("
        "  SELECT series FROM books"
        "   WHERE series IS NOT NULL AND series <> ''"
        "   GROUP BY series"
        "  HAVING COUNT(*) > 1 AND COUNT(*) FILTER (WHERE status = 'read') = COUNT(*)"
        ") s"));
    values[Metric::SeriesCompleted] = scalar(q);

    q.exec(QStringLiteral(
        "SELECT COUNT(DISTINCT genre) FROM books "
        " WHERE status = 'read' AND genre IS NOT NULL AND genre <> ''"));
    values[Metric::GenresRead] = scalar(q);

    // Gaps and islands. Consecutive dates advance in step with the row number,
    // so date minus row number is constant within a run and changes at every
    // gap; grouping on that difference gives one group per run. DISTINCT first,
    // because two sessions on one day are one reading day.
    q.exec(QStringLiteral(
        "SELECT COALESCE(MAX(len), 0) FROM ("
        "  SELECT COUNT(*) AS len FROM ("
        "    SELECT session_date,"
        "           julianday(session_date) - ROW_NUMBER() OVER (ORDER BY session_date) AS run"
        "      FROM (SELECT DISTINCT session_date FROM reading_sessions) d"
        "  ) g GROUP BY run"
        ") runs"));
    values[Metric::LongestStreak] = scalar(q);

    // read_count is 1 for a book read once, so a reread is every count past the
    // first. max() guards the rows backfilled before the column existed.
    q.exec(QStringLiteral(
        "SELECT COALESCE(SUM(max(read_count - 1, 0)), 0) FROM books"));
    values[Metric::Rereads] = scalar(q);

    q.exec(QStringLiteral(
        "SELECT COUNT(*) FROM books WHERE status = 'read' AND rating IS NOT NULL"));
    values[Metric::BooksRated] = scalar(q);

    q.exec(QStringLiteral(
        "SELECT (SELECT COUNT(*) FROM favorite_quotes)"
        "     + (SELECT COUNT(*) FROM highlights)"));
    values[Metric::NotesTaken] = scalar(q);

    return values;
}

bool AchievementManager::persist(const QString &key, int *fresh, bool alreadySeen)
{
    QSqlQuery q(DatabaseManager::instance().database());
    q.prepare(alreadySeen
        ? QStringLiteral(
              "INSERT INTO achievements_unlocked (key, shown_at) VALUES (:key, %1) "
              "ON CONFLICT (key) DO NOTHING").arg(NOW)
        : QStringLiteral(
              "INSERT INTO achievements_unlocked (key) VALUES (:key) "
              "ON CONFLICT (key) DO NOTHING"));
    q.bindValue(QStringLiteral(":key"), key);

    if (!q.exec()) {
        qWarning() << "achievements: cannot record" << key << q.lastError().text();
        return false;
    }

    // The conflict clause is what makes this the single source of truth for
    // "has this been announced". Two callers racing, or a recheck arriving
    // twice, cannot produce two notifications for one achievement.
    if (q.numRowsAffected() > 0)
        ++*fresh;
    return true;
}

void AchievementManager::seedSilently()
{
    const QHash<Metric, int> values = measure();

    // All or nothing: without the marker the next launch does it again.
    BookWorm::Transaction transaction(DatabaseManager::instance().database());
    if (!transaction)
        return;

    int seeded = 0;
    for (const Definition &def : BookWorm::Achievements::catalog()) {
        if (values.value(def.metric) < def.threshold)
            continue;
        // Stamped as shown: these are history, not events, and announcing them
        // is the thing this whole function exists to avoid.
        if (!persist(def.key, &seeded, /*alreadySeen=*/true))
            return;
    }

    int marker = 0;
    if (!persist(SEED_MARKER, &marker, /*alreadySeen=*/true) || !transaction.commit())
        return;
    loadUnlocked();

    if (seeded > 0)
        qInfo() << "achievements: recorded" << seeded << "already earned";
}

void AchievementManager::recheck()
{
    // Seeding failed earlier. Until it is done, old reading would pass for news.
    if (!m_unlocked.contains(SEED_MARKER)) {
        reload();
        return;
    }

    const QHash<Metric, int> values = measure();

    QStringList earned;
    for (const Definition &def : BookWorm::Achievements::catalog()) {
        if (!m_unlocked.contains(def.key) && values.value(def.metric) >= def.threshold)
            earned.append(def.key);
    }

    if (!earned.isEmpty()) {
        BookWorm::Transaction transaction(DatabaseManager::instance().database());
        int fresh = 0;
        bool ok = bool(transaction);
        for (const QString &key : std::as_const(earned)) {
            // persist() decides, not the in-memory set: it is the write that says
            // this is the first time, and it says so atomically.
            ok = ok && persist(key, &fresh);
        }
        if (ok && fresh > 0 && transaction.commit()) {
            loadUnlocked();
            emit changed();
        }
    }

    // Unconditionally, even when nothing new was found. What is waiting to be
    // shown is not the same question as what was just earned: a backlog from
    // the phone was recorded by an earlier pass, and a notification interrupted
    // by a crash was never consumed. Both are still owed to the user.
    announcePending();
}

void AchievementManager::announcePending()
{
    QSqlQuery q(DatabaseManager::instance().database());
    if (!q.exec(QStringLiteral(
            "SELECT key, unlocked_at FROM achievements_unlocked WHERE shown_at IS NULL"))) {
        qWarning() << "achievements: cannot read the backlog:" << q.lastError().text();
        return;
    }

    QHash<QString, QString> pending;
    while (q.next())
        pending.insert(q.value(0).toString(), q.value(1).toString());

    if (pending.isEmpty())
        return;

    // Catalogue order breaks a tie, and the ties are the common case: several
    // achievements detected in one pass share a timestamp. Within a family the
    // catalogue ascends, so ten books follows five instead of landing beside it
    // in whatever order the key sorted.
    //
    // A key with no definition is the seed marker, or an achievement retired
    // from a later build. Skipped, and still marked shown below, so it cannot
    // sit in the backlog for ever.
    QVector<const Definition *> ordered;
    for (const Definition &def : BookWorm::Achievements::catalog()) {
        if (pending.contains(def.key))
            ordered.append(&def);
    }
    std::stable_sort(ordered.begin(), ordered.end(),
                     [&pending](const Definition *a, const Definition *b) {
                         return pending.value(a->key) < pending.value(b->key);
                     });

    QSqlQuery mark(DatabaseManager::instance().database());
    mark.prepare(QStringLiteral(
        "UPDATE achievements_unlocked SET shown_at = %1 WHERE shown_at IS NULL").arg(NOW));
    if (!mark.exec()) {
        // Not shown at all rather than shown and forgotten. Emitting first and
        // failing to record it would replay the same notifications at every
        // launch, which is worse than showing them one launch late.
        qWarning() << "achievements: cannot mark as shown, holding them back:"
                   << mark.lastError().text();
        return;
    }

    loadUnlocked();
    emit changed();

    for (const Definition *def : ordered) {
        // Logged as well as shown. A notification is gone in four seconds, so
        // when somebody asks whether one actually fired, the panel is no longer
        // available to be asked.
        qInfo() << "achievements: showing" << def->key;
        emit unlocked(def->key, def->title, def->description, def->icon);
    }
}

/** What the page groups by; the names it shows are in AchievementsView.qml. */
static QString familyName(Metric metric)
{
    switch (metric) {
    case Metric::LibrarySize:       return QStringLiteral("library");
    case Metric::BooksRead:         return QStringLiteral("read");
    case Metric::BooksReadThisYear: return QStringLiteral("year");
    case Metric::PagesRead:         return QStringLiteral("pages");
    case Metric::SeriesCompleted:   return QStringLiteral("series");
    case Metric::GenresRead:        return QStringLiteral("genres");
    case Metric::LongestStreak:     return QStringLiteral("streak");
    case Metric::Rereads:           return QStringLiteral("rereads");
    case Metric::BooksRated:        return QStringLiteral("ratings");
    case Metric::NotesTaken:        return QStringLiteral("notes");
    }
    return {};
}

QVariantList AchievementManager::entries() const
{
    const QHash<Metric, int> values = measure();

    QVariantList out;
    out.reserve(BookWorm::Achievements::catalog().size());

    for (const Definition &def : BookWorm::Achievements::catalog()) {
        const int current = values.value(def.metric);
        const bool isUnlocked = m_unlocked.contains(def.key);
        const Record record = m_unlocked.value(def.key);

        QVariantMap row;
        row[QStringLiteral("key")] = def.key;
        row[QStringLiteral("family")] = familyName(def.metric);
        row[QStringLiteral("title")] = def.title;
        row[QStringLiteral("description")] = def.description;
        row[QStringLiteral("icon")] = def.icon;
        row[QStringLiteral("unlocked")] = isUnlocked;
        row[QStringLiteral("unlockedAt")] = record.unlockedAt;
        row[QStringLiteral("shownAt")] = record.shownAt;
        // Earned, but the notification for it has not run yet — the state a
        // backlog from another device sits in until this application opens.
        row[QStringLiteral("pending")] = isUnlocked && record.shownAt.isEmpty();
        // Clamped, and reported as earned once it is earned: a book deleted
        // after the fact must not show a completed achievement at 80%.
        row[QStringLiteral("current")] = isUnlocked ? qMax(current, def.threshold) : current;
        row[QStringLiteral("target")] = def.threshold;
        row[QStringLiteral("progress")] =
            isUnlocked ? 1.0
                       : qBound(0.0, double(current) / double(def.threshold), 1.0);
        out.append(row);
    }

    return out;
}
