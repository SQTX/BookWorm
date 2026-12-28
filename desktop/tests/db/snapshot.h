#pragma once

// Everything the library answers, as one JSON document. expected-1.9.json is
// what version 1.9 said about fixture-1.9.sql; a later version must say the same.
//
// Only public methods of the managers are used, so this compiles whatever
// database is behind them. The caller connects first and runs with
// TZ=Europe/Warsaw, the zone the expected file was recorded in: a challenge
// starts on the local day of an instant.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimeZone>

#include <algorithm>
#include <cmath>

#include "achievements/achievementmanager.h"
#include "database/databasemanager.h"
#include "loans/loanmanager.h"
#include "sync/syncrepository.h"

namespace snapshot {

inline QJsonValue json(const QVariant &v)
{
    switch (v.userType()) {
    case QMetaType::QVariantMap: {
        QJsonObject out;
        const QVariantMap map = v.toMap();
        for (auto it = map.begin(); it != map.end(); ++it)
            out.insert(it.key(), json(it.value()));
        return out;
    }
    case QMetaType::QVariantList: {
        QJsonArray out;
        for (const QVariant &item : v.toList())
            out.append(json(item));
        return out;
    }
    case QMetaType::QDate:
        return v.toDate().toString(Qt::ISODate);
    case QMetaType::QDateTime:
        return v.toDateTime().toUTC().toString(Qt::ISODateWithMs);
    case QMetaType::Double:
        // Two databases may average to values one bit apart.
        return std::round(v.toDouble() * 1e9) / 1e9;
    default:
        return QJsonValue::fromVariant(v);
    }
}

// Sorts by the given keys, in turn. Used where the database leaves the order of
// equal rows open, or orders text by its own collation.
inline QVariantList sorted(QVariantList rows, const QStringList &keys)
{
    std::stable_sort(rows.begin(), rows.end(), [&keys](const QVariant &a, const QVariant &b) {
        for (const QString &key : keys) {
            const bool descending = key.startsWith(QLatin1Char('-'));
            const QString name = descending ? key.mid(1) : key;
            const QVariant x = (descending ? b : a).toMap().value(name);
            const QVariant y = (descending ? a : b).toMap().value(name);
            const auto order = QVariant::compare(x, y);
            if (order != QPartialOrdering::Equivalent)
                return order == QPartialOrdering::Less;
        }
        return false;
    });
    return rows;
}

// Sorts by name only inside runs of rows equal in `keys`: the database's own
// ordering by those keys stays visible.
inline QVariantList tiesByName(QVariantList rows, const QStringList &keys, const QString &name)
{
    const auto tied = [&keys](const QVariant &a, const QVariant &b) {
        for (const QString &key : keys)
            if (a.toMap().value(key) != b.toMap().value(key))
                return false;
        return true;
    };
    for (int first = 0, end = 0; first < rows.size(); first = end) {
        for (end = first + 1; end < rows.size() && tied(rows[first], rows[end]); ++end) {}
        std::sort(rows.begin() + first, rows.begin() + end,
                  [&name](const QVariant &a, const QVariant &b) {
                      return a.toMap().value(name).toString() < b.toMap().value(name).toString();
                  });
    }
    return rows;
}

inline QVariantList column(const QVariantList &rows, const QString &key)
{
    QVariantList out;
    for (const QVariant &row : rows)
        out.append(row.toMap().value(key));
    return out;
}

inline QVariantList without(const QVariantList &rows, const QString &key)
{
    QVariantList out;
    for (const QVariant &row : rows) {
        QVariantMap map = row.toMap();
        map.remove(key);
        out.append(map);
    }
    return out;
}

inline QJsonArray byUuid(const QJsonArray &rows)
{
    QList<QJsonObject> list;
    for (const QJsonValue &v : rows) {
        QJsonObject row = v.toObject();
        if (row.contains(QStringLiteral("tags"))) {
            QStringList tags;
            for (const QJsonValue &tag : row.value(QStringLiteral("tags")).toArray())
                tags.append(tag.toString());
            tags.sort();
            row.insert(QStringLiteral("tags"), QJsonArray::fromStringList(tags));
        }
        list.append(row);
    }
    std::sort(list.begin(), list.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return a.value(QStringLiteral("uuid")).toString() < b.value(QStringLiteral("uuid")).toString();
    });
    QJsonArray out;
    for (const QJsonObject &row : list)
        out.append(row);
    return out;
}

inline QJsonObject sessions(int year, const QString &audio)
{
    DatabaseManager &db = DatabaseManager::instance();
    QJsonObject out;
    out["sessionDates"] = json(db.sessionDates(year, audio));
    // For all time it is the last 30 days before today.
    if (year > 0)
        out["pagesPerDay"] = json(db.pagesPerDay(year, audio));
    out["pagesByWeekday"] = json(db.pagesByWeekday(year, audio));
    out["recentSessions"] = json(db.recentSessions(year, audio));
    out["totalSessionPages"] = db.totalSessionPages(year, audio);
    out["readingDayCount"] = db.readingDayCount(year, audio);
    return out;
}

inline QJsonObject statistics(int year)
{
    DatabaseManager &db = DatabaseManager::instance();
    QJsonObject out;
    out["totalBooksRead"] = db.totalBooksRead(year);
    out["totalPagesRead"] = db.totalPagesRead(year);
    out["averageRating"] = json(db.averageRating(year));
    out["genreDistribution"] = json(tiesByName(db.genreDistribution(year), {"count"}, "genre"));
    out["totalBooks"] = db.totalBooks(year);
    out["averagePagesPerBook"] = json(db.averagePagesPerBook(year));
    out["topAuthors"] = json(tiesByName(db.topAuthors(year), {"count", "avgRating"}, "author"));
    out["ratingDistribution"] = json(db.ratingDistribution(year));
    out["booksPerMonthForYear"] = json(db.booksPerMonthForYear(year));
    out["statusDistribution"] = json(db.statusDistribution(year));
    out["sessionsAnyAudio"] = sessions(year, QString());
    out["sessionsNone"] = sessions(year, QStringLiteral("none"));
    out["sessionsAudiobook"] = sessions(year, QStringLiteral("audiobook"));
    return out;
}

} // namespace snapshot

inline QJsonObject takeSnapshot()
{
    using namespace snapshot;
    DatabaseManager &db = DatabaseManager::instance();
    QJsonObject out;

    // Lists as the application shows them, in the database's own order.
    QJsonObject order;
    QJsonObject tagsForBook;

    QVector<Book> all = db.fetchAllBooks();
    QJsonArray newestFirst;
    for (const Book &book : all)
        newestFirst.append(book.id);
    order["books"] = newestFirst;
    std::sort(all.begin(), all.end(), [](const Book &a, const Book &b) { return a.id < b.id; });

    QJsonArray books;
    QJsonObject quotes, highlights, rawSessions;
    for (Book book : all) {
        const QStringList tags = db.fetchTagsForBook(book.id);
        if (tags.size() > 1)
            tagsForBook[QString::number(book.id)] = QJsonArray::fromStringList(tags);
        book.tags.sort();
        books.append(json(book.toVariantMap()));
        const QString id = QString::number(book.id);
        quotes[id] = json(db.fetchQuotesForBook(book.id));
        highlights[id] = json(db.fetchHighlightsForBook(book.id));
        rawSessions[id] = json(db.fetchSessionsForBookRaw(book.id));
    }
    out["books"] = books;
    out["quotes"] = quotes;
    out["highlights"] = highlights;
    out["sessionsForBook"] = rawSessions;

    QJsonObject years;
    for (int year : {0, 2023, 2024, 2025})
        years[QString::number(year)] = statistics(year);
    out["statistics"] = years;

    out["booksPerYear"] = json(db.booksPerYear());
    out["booksPerMonth"] = json(db.booksPerMonth());
    out["availableYears"] = json(db.getAvailableYears());
    // The finish date counts from today.
    const QVariantList projections =
        without(db.readingProjections(), QStringLiteral("finishDate"));
    out["readingProjections"] = json(projections);

    QVariantList challenges;
    for (const QVariant &row : db.fetchAllChallenges()) {
        QVariantMap challenge = row.toMap();
        challenge["books"] = sorted(db.fetchBooksForChallenge(challenge.value("id").toInt()),
                                    {"endDate", "id"});
        challenges.append(challenge);
    }
    out["challenges"] = json(challenges);
    out["tags"] = json(sorted(db.fetchAllTagsWithColors(), {"id"}));

    LoanManager loans;
    out["loans"] = json(loans.history());
    // An open loan's length counts up to today.
    out["openLoans"] = json(without(loans.openLoans(), QStringLiteral("days")));
    QJsonObject loansForBook;
    for (const Book &book : all) {
        QVariantList rows;
        for (const QVariant &row : loans.forBook(book.id)) {
            QVariantMap loan = row.toMap();
            if (loan.value("open").toBool())
                loan.remove("days");
            rows.append(loan);
        }
        if (!rows.isEmpty())
            loansForBook[QString::number(book.id)] = json(rows);
    }
    out["loansForBook"] = loansForBook;

    order["tags"] = QJsonArray::fromStringList(db.fetchAllTags());
    order["tagsWithColors"] = json(column(db.fetchAllTagsWithColors(), QStringLiteral("name")));
    order["tagsForBook"] = tagsForBook;
    order["people"] = QJsonArray::fromStringList(loans.people());
    order["readingProjections"] = json(column(projections, QStringLiteral("title")));
    out["order"] = order;

    AchievementManager achievements;
    QVariantList entries;
    for (const QVariant &row : achievements.entries()) {
        QVariantMap entry = row.toMap();
        // "This year" is a different year every year.
        if (entry.value("family").toString() == QLatin1String("year"))
            continue;
        entry.remove("shownAt");
        // The same instant may be written with an offset or as UTC.
        const QString at = entry.value("unlockedAt").toString();
        if (!at.isEmpty())
            entry["unlockedAt"] =
                QDateTime::fromString(at, Qt::ISODate).toUTC().toString(Qt::ISODate);
        entries.append(entry);
    }
    out["achievements"] = json(entries);

    const SyncRepository repository(db.database());
    QJsonObject sync = repository.collectAll();
    for (const QString &key : sync.keys())
        sync[key] = byUuid(sync.value(key).toArray());
    sync["tombstones"] = byUuid(repository.pendingTombstones());
    out["sync"] = sync;

    // One row of every kind carries exactly this instant: it must stay out.
    // coversToDownload() is not here: it depends on the files on this machine.
    // 1.9 took what came after .500; now the time itself belongs to it.
    QJsonObject changed = repository.collectChangedSince(
        QDateTime::fromString(QStringLiteral("2025-01-03T12:00:00.501Z"), Qt::ISODateWithMs));
    for (const QString &key : changed.keys())
        changed[key] = byUuid(changed.value(key).toArray());
    out["syncChangedSince"] = changed;

    return out;
}
