#include "syncrepository.h"

#include "../database/databasemanager.h"
#include "../database/library.h"
#include "../database/transaction.h"

#include <QDateTime>
#include <QDebug>
#include <QUuid>
#include <QCryptographicHash>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QSqlError>
#include <QSet>
#include <QSqlQuery>
#include <QSqlRecord>

namespace {

const QString NOW = QString::fromLatin1(BookWorm::Library::NOW_SQL);

/**
 * A UUID from the server in the form the library keeps: bare, lower case.
 *
 * SQLite compares it as text, so another spelling would be another row. Null
 * for something that is no UUID, which the column refuses.
 */
QString uuidFrom(const QJsonValue &v)
{
    const QUuid uuid = QUuid::fromString(v.toString());
    return uuid.isNull() ? QString() : uuid.toString(QUuid::WithoutBraces);
}

/**
 * An instant from the server in the form the library compares: UTC text. Null
 * for something that is none, which the column refuses.
 */
QVariant instantFrom(const QJsonValue &v)
{
    const QDateTime when = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
    return when.isValid() ? QVariant(BookWorm::Library::instant(when)) : QVariant();
}

/** A date from the server; `ok` turns false for text that is none. */
QVariant dateFrom(const QJsonValue &v, bool *ok)
{
    if (v.isNull() || v.isUndefined())
        return QVariant();
    const QDate date = QDate::fromString(v.toString(), Qt::ISODate);
    if (!date.isValid())
        *ok = false;
    return date;
}

/** SHA-256 in hex, as the server names covers. Anything else has no business in
 *  a path or an address. */
bool isCoverHash(const QString &hash)
{
    static const QRegularExpression form(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    return form.match(hash).hasMatch();
}

/** ISO-8601 with a zone, which is what the API's schemas require. */
QString isoOrNull(const QVariant &v)
{
    if (v.isNull()) return QString();
    const QDateTime dt = v.toDateTime();
    return dt.isValid() ? dt.toUTC().toString(Qt::ISODateWithMs) : QString();
}

/** A DATE column travels as YYYY-MM-DD, never as an instant: giving a date a
 *  time and a zone is how a book finished on the 8th arrives as the 7th. */
QJsonValue dateOrNull(const QVariant &v)
{
    if (v.isNull()) return QJsonValue::Null;
    const QDate d = v.toDate();
    return d.isValid() ? QJsonValue(d.toString(Qt::ISODate)) : QJsonValue::Null;
}

QJsonValue textOrNull(const QVariant &v)
{
    if (v.isNull()) return QJsonValue::Null;
    const QString s = v.toString();
    return s.isEmpty() ? QJsonValue::Null : QJsonValue(s);
}

QJsonValue intOrNull(const QVariant &v)
{
    return v.isNull() ? QJsonValue::Null : QJsonValue(v.toInt());
}

} // namespace

SyncRepository::SyncRepository(QSqlDatabase db)
    : m_db(std::move(db))
{
}

int SyncRepository::bookCount() const
{
    QSqlQuery q(m_db);
    if (q.exec("SELECT count(*) FROM books") && q.next())
        return q.value(0).toInt();
    qWarning() << "bookCount:" << q.lastError().text();
    return -1;
}

// ─── Collect ─────────────────────────────────────────────────────────────────

/** Called after the last row: reading can also break off half way. */
static void checkRead(const QSqlQuery &q, const char *what, bool *failed)
{
    if (!q.lastError().isValid())
        return;
    qWarning() << what << q.lastError().text();
    *failed = true;
}

QJsonObject SyncRepository::collectAll(bool *failed) const
{
    return collectChangedSince(QDateTime::fromSecsSinceEpoch(0), failed);
}

QJsonObject SyncRepository::collectChangedSince(const QDateTime &since, bool *failed) const
{
    QJsonObject batch;
    bool broken = false;

    // Books first. Quotes, highlights and sessions all reference a book UUID,
    // and the server skips a child whose parent has not arrived — within one
    // batch the parent has to land first.
    batch["books"] = collectBooks(since, &broken);
    batch["tags"] = collectTags(since, &broken);
    batch["challenges"] = collectChallenges(since, &broken);
    batch["favoriteQuotes"] = collectQuotes(since, &broken);
    batch["highlights"] = collectHighlights(since, &broken);
    batch["readingSessions"] = collectSessions(since, &broken);

    if (failed)
        *failed = broken;
    return broken ? QJsonObject() : batch;
}

QJsonArray SyncRepository::collectBooks(const QDateTime &since, bool *failed) const
{
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT uuid, title, author, genre, page_count, start_date, end_date, rating, "
        "       status, notes, isbn, publisher, publication_year, publication_date, "
        "       language, item_type, is_non_fiction, is_priority, audio_mode, "
        "       current_page, series, summary, review, read_count, cover_hash, "
        "       client_updated_at, id "
        "  FROM books WHERE client_updated_at > :since ORDER BY client_updated_at");
    q.bindValue(":since", BookWorm::Library::instant(since));

    QJsonArray rows;
    q.exec();
    // Without the tags no book goes at all: it would arrive as having none.
    QHash<int, QStringList> tags;
    if (!DatabaseManager::fetchTagsByBook(m_db, &tags)) {
        *failed = true;
        return rows;
    }

    while (q.next()) {
        QJsonObject b;
        b["uuid"] = q.value("uuid").toString();
        b["updatedAt"] = isoOrNull(q.value("client_updated_at"));
        b["title"] = q.value("title").toString();
        b["author"] = q.value("author").toString();
        b["genre"] = textOrNull(q.value("genre"));
        b["pageCount"] = intOrNull(q.value("page_count"));
        b["startDate"] = dateOrNull(q.value("start_date"));
        b["endDate"] = dateOrNull(q.value("end_date"));
        b["rating"] = intOrNull(q.value("rating"));
        b["status"] = q.value("status").toString();
        b["notes"] = textOrNull(q.value("notes"));
        b["isbn"] = textOrNull(q.value("isbn"));
        b["publisher"] = textOrNull(q.value("publisher"));
        b["publicationYear"] = intOrNull(q.value("publication_year"));
        b["publicationDate"] = dateOrNull(q.value("publication_date"));
        b["language"] = textOrNull(q.value("language"));
        b["itemType"] = textOrNull(q.value("item_type"));
        b["isNonFiction"] = q.value("is_non_fiction").toBool();
        b["isPriority"] = q.value("is_priority").toBool();
        b["audioMode"] = textOrNull(q.value("audio_mode"));
        b["currentPage"] = intOrNull(q.value("current_page"));
        b["series"] = textOrNull(q.value("series"));
        b["summary"] = textOrNull(q.value("summary"));
        b["review"] = textOrNull(q.value("review"));
        b["readCount"] = q.value("read_count").toInt();
        b["coverHash"] = textOrNull(q.value("cover_hash"));

        // page_count and current_page are nullable and 38 of this library's
        // books have NULL in the latter. The application reads NULL and 0
        // identically, so sending 0 would look harmless — and would still be a
        // silent rewrite of the user's data on the way back down.

        // cover_image_path is deliberately absent, and cover_hash is present
        // in its place. The path names a file on this machine and means nothing
        // on another; the hash names the bytes, which mean the same everywhere.

        b["tags"] = QJsonArray::fromStringList(tags.value(q.value("id").toInt()));

        rows.append(b);
    }
    checkRead(q, "collectBooks:", failed);
    return rows;
}

QJsonArray SyncRepository::collectSessions(const QDateTime &since, bool *failed) const
{
    QSqlQuery q(m_db);
    q.prepare("SELECT s.uuid, b.uuid AS book_uuid, s.session_date, s.page_start, "
              "       s.page_end, s.source, s.client_updated_at "
              "  FROM reading_sessions s JOIN books b ON b.id = s.book_id "
              " WHERE s.client_updated_at > :since ORDER BY s.client_updated_at");
    q.bindValue(":since", BookWorm::Library::instant(since));

    QJsonArray rows;
    q.exec();

    while (q.next()) {
        QJsonObject s;
        s["uuid"] = q.value("uuid").toString();
        s["bookUuid"] = q.value("book_uuid").toString();
        s["updatedAt"] = isoOrNull(q.value("client_updated_at"));
        s["sessionDate"] = q.value("session_date").toDate().toString(Qt::ISODate);
        s["pageStart"] = q.value("page_start").toInt();
        s["pageEnd"] = q.value("page_end").toInt();
        s["source"] = q.value("source").toString();
        rows.append(s);
    }
    checkRead(q, "collectSessions:", failed);
    return rows;
}

QJsonArray SyncRepository::collectTags(const QDateTime &since, bool *failed) const
{
    QSqlQuery q(m_db);
    q.prepare("SELECT uuid, name, color, client_updated_at FROM tags "
              " WHERE client_updated_at > :since ORDER BY client_updated_at");
    q.bindValue(":since", BookWorm::Library::instant(since));

    QJsonArray rows;
    q.exec();

    while (q.next()) {
        QJsonObject t;
        t["uuid"] = q.value("uuid").toString();
        t["updatedAt"] = isoOrNull(q.value("client_updated_at"));
        t["name"] = q.value("name").toString();
        t["color"] = textOrNull(q.value("color"));
        rows.append(t);
    }
    checkRead(q, "collectTags:", failed);
    return rows;
}

QJsonArray SyncRepository::collectQuotes(const QDateTime &since, bool *failed) const
{
    QSqlQuery q(m_db);
    q.prepare("SELECT qq.uuid, b.uuid AS book_uuid, qq.quote, qq.page, qq.client_updated_at "
              "  FROM favorite_quotes qq JOIN books b ON b.id = qq.book_id "
              " WHERE qq.client_updated_at > :since ORDER BY qq.client_updated_at");
    q.bindValue(":since", BookWorm::Library::instant(since));

    QJsonArray rows;
    q.exec();

    while (q.next()) {
        QJsonObject o;
        o["uuid"] = q.value("uuid").toString();
        o["bookUuid"] = q.value("book_uuid").toString();
        o["updatedAt"] = isoOrNull(q.value("client_updated_at"));
        o["quote"] = q.value("quote").toString();
        o["page"] = intOrNull(q.value("page"));
        rows.append(o);
    }
    checkRead(q, "collectQuotes:", failed);
    return rows;
}

QJsonArray SyncRepository::collectHighlights(const QDateTime &since, bool *failed) const
{
    QSqlQuery q(m_db);
    q.prepare("SELECT h.uuid, b.uuid AS book_uuid, h.title, h.page, h.note, h.client_updated_at "
              "  FROM highlights h JOIN books b ON b.id = h.book_id "
              " WHERE h.client_updated_at > :since ORDER BY h.client_updated_at");
    q.bindValue(":since", BookWorm::Library::instant(since));

    QJsonArray rows;
    q.exec();

    while (q.next()) {
        QJsonObject o;
        o["uuid"] = q.value("uuid").toString();
        o["bookUuid"] = q.value("book_uuid").toString();
        o["updatedAt"] = isoOrNull(q.value("client_updated_at"));
        o["title"] = q.value("title").toString();
        o["page"] = intOrNull(q.value("page"));
        o["note"] = textOrNull(q.value("note"));
        rows.append(o);
    }
    checkRead(q, "collectHighlights:", failed);
    return rows;
}

QJsonArray SyncRepository::collectChallenges(const QDateTime &since, bool *failed) const
{
    QSqlQuery q(m_db);
    q.prepare("SELECT uuid, name, deadline, metric, target_value, target_books, "
              "       period_unit, period_count, client_updated_at "
              "  FROM challenges WHERE client_updated_at > :since ORDER BY client_updated_at");
    q.bindValue(":since", BookWorm::Library::instant(since));

    QJsonArray rows;
    q.exec();

    while (q.next()) {
        QJsonObject c;
        c["uuid"] = q.value("uuid").toString();
        c["updatedAt"] = isoOrNull(q.value("client_updated_at"));
        c["name"] = q.value("name").toString();
        c["deadline"] = q.value("deadline").toDate().toString(Qt::ISODate);
        c["metric"] = q.value("metric").toString();
        c["targetValue"] = q.value("target_value").toInt();
        c["targetBooks"] = q.value("target_books").toInt();
        c["periodUnit"] = textOrNull(q.value("period_unit"));
        c["periodCount"] = q.value("period_count").toInt();
        rows.append(c);
    }
    checkRead(q, "collectChallenges:", failed);
    return rows;
}

// ─── Tombstones ──────────────────────────────────────────────────────────────

QJsonArray SyncRepository::pendingTombstones(bool *failed) const
{
    QSqlQuery q(m_db);
    QJsonArray rows;
    q.exec("SELECT entity, uuid, deleted_at FROM sync_tombstones ORDER BY id");
    while (q.next()) {
        QJsonObject t;
        t["entity"] = q.value("entity").toString();
        t["uuid"] = q.value("uuid").toString();
        t["deletedAt"] = isoOrNull(q.value("deleted_at"));
        rows.append(t);
    }
    bool broken = false;
    checkRead(q, "pendingTombstones:", &broken);
    if (failed)
        *failed = broken;
    return broken ? QJsonArray() : rows;
}

void SyncRepository::clearTombstones(const QJsonArray &tombstones)
{
    BookWorm::Transaction transaction(m_db);
    if (!transaction)
        return;   // They are sent again, which changes nothing.

    QSqlQuery q(m_db);
    for (const QJsonValue &v : tombstones) {
        q.prepare("DELETE FROM sync_tombstones WHERE entity = :entity AND uuid = :uuid");
        q.bindValue(":entity", v.toObject().value("entity").toString());
        q.bindValue(":uuid", v.toObject().value("uuid").toString());
        if (!q.exec()) {
            qWarning() << "clearTombstones:" << q.lastError().text();
            return;
        }
    }
    transaction.commit();
}

// ─── Apply ───────────────────────────────────────────────────────────────────

/** Runs one write. False when the error is not this row's, so that all stops. */
static bool applied(QSqlQuery &q, const char *what, int *written)
{
    if (!q.exec()) {
        qWarning() << what << q.lastError().text();
        return BookWorm::isRefusal(q.lastError());
    }
    if (q.numRowsAffected() > 0)
        ++*written;
    return true;
}

bool SyncRepository::bookIdForUuid(const QString &uuid, int *id) const
{
    QSqlQuery q(m_db);
    q.prepare("SELECT id FROM books WHERE uuid = :uuid");
    q.bindValue(":uuid", uuid);
    q.exec();
    *id = q.next() ? q.value(0).toInt() : -1;
    if (!q.lastError().isValid())
        return true;
    qWarning() << "bookIdForUuid:" << q.lastError().text();
    return false;
}

int SyncRepository::applyChanges(const QJsonObject &changes, const QString &serverTime)
{
    // Together, so the disk is written once rather than once a row.
    BookWorm::Transaction transaction(m_db);
    if (!transaction)
        return -1;

    int written = 0;
    QHash<QString, BookTags> bookTags;
    QSet<QString> unknownThere;

    // Same ordering rule as pushing: a session referencing a book that has not
    // been written yet cannot be placed.
    // The links come after the tags, which bring their own uuid and colour.
    const bool ok = applyBooks(changes.value("books").toArray(), &written, &bookTags)
                    && applyTags(changes.value("tags").toArray(), serverTime, &written, &unknownThere)
                    && applyBookTags(bookTags, unknownThere, &written)
                    && applySessions(changes.value("readingSessions").toArray(), &written);

    return ok && transaction.commit() ? written : -1;
}

bool SyncRepository::applyBooks(const QJsonArray &rows, int *written,
                                QHash<QString, BookTags> *tags)
{
    QSqlQuery q(m_db);

    for (const QJsonValue &v : rows) {
        const QJsonObject b = v.toObject();
        const QString uuid = uuidFrom(b.value("uuid"));

        // A tombstone from the server: the row is gone elsewhere, so it goes
        // here too. Hard delete — this client keeps no tombstone for a deletion
        // it did not make.
        if (!b.value("deletedAt").isNull() && b.contains("deletedAt")) {
            q.prepare("DELETE FROM books WHERE uuid = :uuid");
            q.bindValue(":uuid", uuid);
            if (!applied(q, "applyBooks:", written))
                return false;
            continue;
        }

        bool datesOk = true;
        const QVariant startDate = dateFrom(b.value("startDate"), &datesOk);
        const QVariant endDate = dateFrom(b.value("endDate"), &datesOk);
        const QVariant publicationDate = dateFrom(b.value("publicationDate"), &datesOk);
        if (!datesOk) {
            qWarning() << "applyBooks: not a date in" << uuid;
            continue;
        }

        q.prepare(
            "INSERT INTO books (uuid, title, author, genre, page_count, start_date, end_date, "
            "                   rating, status, notes, isbn, publisher, publication_year, "
            "                   publication_date, language, item_type, is_non_fiction, "
            "                   is_priority, audio_mode, current_page, series, summary, "
            "                   review, read_count, cover_hash, client_updated_at) "
            "VALUES (:uuid, :title, :author, :genre, :page_count, :start_date, :end_date, "
            "        :rating, :status, :notes, :isbn, :publisher, :publication_year, "
            "        :publication_date, :language, :item_type, :is_non_fiction, "
            "        :is_priority, :audio_mode, :current_page, :series, :summary, "
            "        :review, :read_count, :cover_hash, :client_updated_at) "
            "ON CONFLICT (uuid) DO UPDATE SET "
            "  title = excluded.title, author = excluded.author, genre = excluded.genre, "
            "  page_count = excluded.page_count, start_date = excluded.start_date, "
            "  end_date = excluded.end_date, rating = excluded.rating, status = excluded.status, "
            "  notes = excluded.notes, isbn = excluded.isbn, publisher = excluded.publisher, "
            "  publication_year = excluded.publication_year, "
            "  publication_date = excluded.publication_date, language = excluded.language, "
            "  item_type = excluded.item_type, is_non_fiction = excluded.is_non_fiction, "
            "  is_priority = excluded.is_priority, audio_mode = excluded.audio_mode, "
            "  current_page = excluded.current_page, series = excluded.series, "
            "  summary = excluded.summary, review = excluded.review, "
            "  read_count = excluded.read_count, cover_hash = excluded.cover_hash, "
            "  client_updated_at = excluded.client_updated_at "
            // Last-write-wins, on the edit time rather than arrival order — the
            // same rule the server applies, so both sides agree on the winner.
            "WHERE excluded.client_updated_at > books.client_updated_at");

        q.bindValue(":uuid", uuid);
        const QString coverHash = b.value("coverHash").toString();
        q.bindValue(":cover_hash", isCoverHash(coverHash) ? QVariant(coverHash) : QVariant());
        q.bindValue(":title", b.value("title").toString());
        q.bindValue(":author", b.value("author").toString());
        q.bindValue(":genre", b.value("genre").toVariant());
        q.bindValue(":page_count", b.value("pageCount").toVariant());
        q.bindValue(":start_date", startDate);
        q.bindValue(":end_date", endDate);
        q.bindValue(":rating", b.value("rating").toVariant());
        q.bindValue(":status", b.value("status").toString());
        q.bindValue(":notes", b.value("notes").toVariant());
        q.bindValue(":isbn", b.value("isbn").toVariant());
        q.bindValue(":publisher", b.value("publisher").toVariant());
        q.bindValue(":publication_year", b.value("publicationYear").toVariant());
        q.bindValue(":publication_date", publicationDate);
        q.bindValue(":language", b.value("language").toVariant());
        q.bindValue(":item_type", b.value("itemType").toVariant());
        q.bindValue(":is_non_fiction", b.value("isNonFiction").toBool());
        q.bindValue(":is_priority", b.value("isPriority").toBool());
        q.bindValue(":audio_mode", b.value("audioMode").toVariant());
        q.bindValue(":current_page", b.value("currentPage").toVariant());
        q.bindValue(":series", b.value("series").toVariant());
        q.bindValue(":summary", b.value("summary").toVariant());
        q.bindValue(":review", b.value("review").toVariant());
        q.bindValue(":read_count", b.value("readCount").toInt());
        q.bindValue(":client_updated_at", instantFrom(b.value("updatedAt")));

        const int before = *written;
        if (!applied(q, "applyBooks:", written))
            return false;
        if (!b.value("tags").isArray())
            continue;
        QStringList names;
        for (const QJsonValue &name : b.value("tags").toArray())
            names << name.toString().trimmed();
        names.removeAll(QString());
        names.removeDuplicates();

        // A row that lost keeps its tags along with everything else, unless it
        // is the same edit without any: version 1.9 lost them on the way here.
        const bool repair = *written == before;
        if (repair) {
            if (names.isEmpty())
                continue;
            q.prepare("SELECT 1 FROM books WHERE uuid = :uuid AND client_updated_at = :updated "
                      "   AND NOT EXISTS (SELECT 1 FROM book_tags WHERE book_id = books.id)");
            q.bindValue(":uuid", uuid);
            q.bindValue(":updated", instantFrom(b.value("updatedAt")));
            if (!q.exec()) {
                qWarning() << "applyBooks:" << q.lastError().text();
                return false;
            }
            if (!q.next())
                continue;
        }
        tags->insert(uuid, { names, repair });
    }
    return true;
}

bool SyncRepository::applyBookTags(const QHash<QString, BookTags> &tags,
                                   const QSet<QString> &unknownThere, int *written)
{
    const char *const what = "applyBookTags:";
    int links = 0;   // Part of a book, not rows of their own.
    for (auto it = tags.cbegin(); it != tags.cend(); ++it) {
        int bookId = -1;
        if (!bookIdForUuid(it.key(), &bookId))
            return false;
        if (bookId < 0)
            continue;   // Deleted further down the same list.

        QSqlQuery q(m_db);
        QStringList names = it->names;
        if (!unknownThere.isEmpty()) {
            q.prepare("SELECT t.name FROM book_tags bt JOIN tags t ON t.id = bt.tag_id WHERE bt.book_id = :book");
            q.bindValue(":book", bookId);
            if (!q.exec()) {
                qWarning() << what << q.lastError().text();
                return false;
            }
            while (q.next()) {
                const QString name = q.value(0).toString();
                if (unknownThere.contains(name) && !names.contains(name))
                    names << name;
            }
        }

        q.prepare("DELETE FROM book_tags WHERE book_id = :book");
        q.bindValue(":book", bookId);
        if (!applied(q, what, &links))
            return false;

        int made = 0;
        for (const QString &name : std::as_const(names)) {
            q.prepare("INSERT INTO tags (name) VALUES (:name) ON CONFLICT (name) DO NOTHING");
            q.bindValue(":name", name);
            if (!applied(q, what, &links))
                return false;
            // No row for a name the schema has just refused.
            q.prepare("INSERT INTO book_tags (book_id, tag_id) SELECT :book, id FROM tags WHERE name = :name");
            q.bindValue(":book", bookId);
            q.bindValue(":name", name);
            if (!applied(q, what, &made))
                return false;
        }
        if (it->repair && made > 0)
            ++*written;   // The book shows something else now.
    }
    return true;
}

bool SyncRepository::applyTags(const QJsonArray &rows, const QString &serverTime, int *written,
                               QSet<QString> *unknownThere)
{
    // Those known by their uuid first. A tag renamed there frees its old name
    // before another one arrives under it.
    QSqlQuery q(m_db);
    if (!q.exec("SELECT uuid FROM tags")) {
        qWarning() << "applyTags:" << q.lastError().text();
        return false;
    }
    QSet<QString> here, there;
    while (q.next())
        here << q.value(0).toString();
    QList<QJsonObject> ordered, others;
    for (const QJsonValue &v : rows) {
        const QString uuid = uuidFrom(v.toObject().value("uuid"));
        there << uuid;
        (here.contains(uuid) ? ordered : others) << v.toObject();
    }
    ordered << others;

    const QString later = instantFrom(serverTime).toString();
    for (const QJsonObject &t : std::as_const(ordered)) {
        const QString uuid = uuidFrom(t.value("uuid"));
        const bool gone = !t.value("deletedAt").isNull() && t.contains("deletedAt");
        const QString when = instantFrom(t.value(gone ? "deletedAt" : "updatedAt")).toString();

        // The same tag here: by its uuid, or else by its name. The server keeps
        // one row for a name, deleted or not, and refuses a second one. So the
        // uuid here gives way, or neither side would hear of the other's edits.
        q.prepare("SELECT id, uuid, name, client_updated_at FROM tags WHERE uuid = :uuid OR name = :name "
                  " ORDER BY uuid = :uuid DESC LIMIT 1");
        q.bindValue(":uuid", uuid);
        q.bindValue(":name", t.value("name").toString());
        if (!q.exec()) {
            qWarning() << "applyTags:" << q.lastError().text();
            return false;
        }
        const bool found = q.next();
        const int id = found ? q.value(0).toInt() : -1;
        const bool sameUuid = found && q.value(1).toString() == uuid;
        const QString name = found ? q.value(2).toString() : QString();
        const QString mine = found ? q.value(3).toString() : QString();
        // Not a tag that the server knows under another name.
        const bool adopt = found && !sameUuid && !uuid.isEmpty() && !there.contains(q.value(1).toString());

        if (!when.isEmpty() && (adopt || (gone && sameUuid))) {
            if (gone && when > mine) {
                q.prepare("DELETE FROM tags WHERE id = :id");
                q.bindValue(":id", id);
                if (!applied(q, "applyTags:", written))
                    return false;
                continue;
            }

            const bool theirs = !gone && when > mine;
            QString time = theirs ? when : mine;
            if (!theirs && time <= qMax(when, later)) {
                // To be sent with the next exchange, which goes by the cursor of
                // this one, and to be newer than the row it meets there.
                time = BookWorm::Library::instant(
                    QDateTime::fromString(qMax(when, later), Qt::ISODateWithMs).addMSecs(1));
            }
            if (gone)
                unknownThere->insert(name);

            if (adopt) {
                // Deleted and made again before the server heard of either.
                q.prepare("DELETE FROM sync_tombstones WHERE entity = 'tags' AND uuid = :uuid");
                q.bindValue(":uuid", uuid);
                if (!q.exec()) {
                    qWarning() << "applyTags:" << q.lastError().text();
                    return false;
                }
            }
            q.prepare("UPDATE tags SET uuid = :uuid, client_updated_at = :time, "
                      "       color = CASE WHEN :theirs THEN :color ELSE color END "
                      " WHERE id = :id AND (uuid <> :uuid OR client_updated_at <> :time)");
            q.bindValue(":uuid", uuid);
            q.bindValue(":time", time);
            q.bindValue(":theirs", theirs);
            q.bindValue(":color", t.value("color").toVariant());
            q.bindValue(":id", id);
            if (!applied(q, "applyTags:", written))
                return false;
            continue;
        }
        if (gone)
            continue;

        q.prepare("INSERT INTO tags (uuid, name, color, client_updated_at) "
                  "VALUES (:uuid, :name, :color, :updated) "
                  "ON CONFLICT (uuid) DO UPDATE SET name = excluded.name, "
                  "  color = excluded.color, client_updated_at = excluded.client_updated_at "
                  "WHERE excluded.client_updated_at > tags.client_updated_at");
        q.bindValue(":uuid", uuid);
        q.bindValue(":name", t.value("name").toString());
        q.bindValue(":color", t.value("color").toVariant());
        q.bindValue(":updated", instantFrom(t.value("updatedAt")));

        if (!applied(q, "applyTags:", written))
            return false;
    }
    return true;
}

bool SyncRepository::applySessions(const QJsonArray &rows, int *written)
{
    QSqlQuery q(m_db);

    for (const QJsonValue &v : rows) {
        const QJsonObject s = v.toObject();
        int bookId = -1;
        if (!bookIdForUuid(uuidFrom(s.value("bookUuid")), &bookId))
            return false;

        // A session whose book has not arrived is skipped, not an error: the
        // next sync carries it once the book exists. Failing the batch would
        // wedge two rows that merely arrived out of order.
        if (bookId < 0)
            continue;

        if (!s.value("deletedAt").isNull() && s.contains("deletedAt")) {
            q.prepare("DELETE FROM reading_sessions WHERE uuid = :uuid");
            q.bindValue(":uuid", uuidFrom(s.value("uuid")));
            if (!applied(q, "applySessions:", written))
                return false;
            continue;
        }

        // The widest range, not last-write-wins. Two devices recording the same
        // reading day produce different UUIDs for one session, so the conflict
        // target is the day — and pages read can only widen, never be lost to a
        // timestamp race.
        q.prepare("INSERT INTO reading_sessions (uuid, book_id, session_date, page_start, "
                  "                              page_end, source, client_updated_at) "
                  "VALUES (:uuid, :book_id, :date, :start, :end, :source, :updated) "
                  "ON CONFLICT (book_id, session_date, source) DO UPDATE SET "
                  "  page_start = min(reading_sessions.page_start, excluded.page_start), "
                  "  page_end = max(reading_sessions.page_end, excluded.page_end)");
        q.bindValue(":uuid", uuidFrom(s.value("uuid")));
        q.bindValue(":book_id", bookId);
        // An invalid day is bound as NULL, which the column refuses.
        q.bindValue(":date", QDate::fromString(s.value("sessionDate").toString(), Qt::ISODate));
        q.bindValue(":start", s.value("pageStart").toInt());
        q.bindValue(":end", s.value("pageEnd").toInt());
        q.bindValue(":source", s.value("source").toString());
        q.bindValue(":updated", instantFrom(s.value("updatedAt")));

        if (!applied(q, "applySessions:", written))
            return false;
    }
    return true;
}

// ── Covers ───────────────────────────────────────────────────────────────────

QString SyncRepository::coverDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + QStringLiteral("/covers");
}

QString SyncRepository::hashFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};

    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f))
        return {};

    return QString::fromLatin1(hash.result().toHex());
}

QVector<SyncRepository::CoverJob> SyncRepository::coversToUpload() const
{
    QVector<CoverJob> jobs;

    QSqlQuery q(m_db);
    if (!q.exec("SELECT id, cover_image_path, cover_hash FROM books "
                " WHERE cover_image_path IS NOT NULL AND cover_image_path <> ''")) {
        qWarning() << "coversToUpload:" << q.lastError().text();
        return jobs;
    }

    while (q.next()) {
        const int id = q.value("id").toInt();
        QString path = q.value("cover_image_path").toString();
        const QString recorded = q.value("cover_hash").toString();

        // QML hands paths around as file: URLs; the database has both forms.
        if (path.startsWith(QStringLiteral("file://")))
            path = QUrl(path).toLocalFile();

        if (!QFileInfo(path).isFile())
            continue;

        // Anything living in the mirror directory is a file this machine
        // downloaded, and is never uploaded — by location, not by name.
        //
        // The name is the tempting test and it is not enough. A pull can write
        // a new cover_hash onto a book whose download then fails, leaving a
        // mirror whose name no longer matches; hashing it would find a
        // difference, upload it, and receive a third hash. That loop happened.
        // Location cannot drift: a mirror was never the user's choice, so if it
        // disagrees with the hash the answer is always to fetch, never to send.
        if (QDir(coverDir()) == QDir(QFileInfo(path).absolutePath()))
            continue;

        const QString actual = hashFile(path);
        if (actual.isEmpty() || actual == recorded)
            continue;

        // The path may have come with an archive and name any file on this
        // machine. Only a picture leaves it, by its contents and not its name.
        if (!QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchContent)
                 .name().startsWith(QStringLiteral("image/"))) {
            qWarning().noquote() << "coversToUpload: not a picture, left out: book" << id;
            continue;
        }

        jobs.append(CoverJob{id, path, actual});
    }
    return jobs;
}

QVector<SyncRepository::CoverJob> SyncRepository::coversToDownload() const
{
    QVector<CoverJob> jobs;

    QSqlQuery q(m_db);
    if (!q.exec("SELECT id, cover_hash, cover_image_path FROM books "
                " WHERE cover_hash IS NOT NULL AND cover_hash <> ''")) {
        qWarning() << "coversToDownload:" << q.lastError().text();
        return jobs;
    }

    while (q.next()) {
        QString path = q.value("cover_image_path").toString();
        if (path.startsWith(QStringLiteral("file://")))
            path = QUrl(path).toLocalFile();

        const QString hash = q.value("cover_hash").toString();
        if (!isCoverHash(hash))
            continue;
        const bool haveFile = !path.isEmpty() && QFile::exists(path);

        // A file this machine downloaded is named after the hash it came from.
        // That name is how a mirror is told apart from a choice: if the book now
        // points at a different hash, the cover was changed somewhere else, and
        // this machine — which never picked one itself — should follow.
        //
        // A file the user chose is left alone even when the hashes differ. It is
        // the one on the screen because they put it there, and a sync is not the
        // moment to overrule that.
        const bool isMirror =
            haveFile && QDir(coverDir()) == QDir(QFileInfo(path).absolutePath());
        if (haveFile && !isMirror)
            continue;
        if (haveFile && QFileInfo(path).completeBaseName() == hash)
            continue;

        CoverJob job{q.value("id").toInt(),
                     coverDir() + QStringLiteral("/") + hash + QStringLiteral(".webp"),
                     hash};
        // The superseded mirror goes with it; nothing else refers to it, and
        // leaving every past cover behind would grow without limit.
        job.supersedes = isMirror ? path : QString();
        jobs.append(job);
    }
    return jobs;
}

void SyncRepository::setCoverHash(int bookId, const QString &hash)
{
    QSqlQuery q(m_db);
    // The timestamp moves, and it has to. Both sides settle conflicts by
    // comparing client_updated_at, so a row that does not advance it is
    // rejected by the server's merge rule and the hash never lands. The row did
    // genuinely change here, so saying so is honest rather than convenient.
    //
    // In the ordinary case this costs nothing: choosing a cover is an edit to
    // the book, which has already moved the timestamp. It matters only on the
    // first sync of a library whose covers predate any of this.
    q.prepare(QStringLiteral("UPDATE books SET cover_hash = :hash, client_updated_at = %1 WHERE id = :id")
                  .arg(NOW));
    q.bindValue(":hash", hash);
    q.bindValue(":id", bookId);
    if (!q.exec())
        qWarning() << "setCoverHash:" << q.lastError().text();
}

void SyncRepository::setCoverFile(int bookId, const QString &hash, const QString &path)
{
    QSqlQuery q(m_db);
    // No timestamp bump here, unlike setCoverHash. Nothing the server cares
    // about changed: it already holds this hash, and cover_image_path is local
    // and never pushed. Advancing the clock would only hand this machine an
    // unearned win in the next conflict.
    q.prepare("UPDATE books SET cover_hash = :hash, cover_image_path = :path WHERE id = :id");
    q.bindValue(":hash", hash);
    q.bindValue(":path", path);
    q.bindValue(":id", bookId);
    if (!q.exec())
        qWarning() << "setCoverFile:" << q.lastError().text();
}

void SyncRepository::retireMirror(const QString &path, int exceptBookId)
{
    if (path.isEmpty())
        return;

    // Shared by another book, so not this one's to delete. Deduplication makes
    // that ordinary rather than rare: two books with the same edition point at
    // one file, and removing it for one of them would blank the other.
    QSqlQuery q(m_db);
    q.prepare("SELECT 1 FROM books WHERE cover_image_path = :path AND id <> :id LIMIT 1");
    q.bindValue(":path", path);
    q.bindValue(":id", exceptBookId);
    if (q.exec() && q.next())
        return;

    QFile::remove(path);
}
