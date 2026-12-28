#include "databasemanager.h"
#include "nameorder.h"
#include "transaction.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QSqlQuery>
#include <QUrl>
#include <QSqlError>
#include <QSqlRecord>
#include <QVariantMap>
#include <QDebug>
#include <algorithm>
#include <cmath>

namespace Library = BookWorm::Library;
using BookWorm::NameOrder;
using BookWorm::Transaction;

namespace {

const QString NOW = QString::fromLatin1(Library::NOW_SQL);

// The time of an edit or a deletion of a row whose own time may come from a clock
// ahead of this one. Not later, it would lose against what it changes.
const QString LATER_THAN_ROW = QStringLiteral(
    "max(%1, strftime('%Y-%m-%dT%H:%M:%fZ', client_updated_at, '+0.001 seconds'))").arg(NOW);

// The time of a new tag: the deletion of one with the same name is not later.
const QString AFTER_DELETIONS = QStringLiteral(
    "max(%1, coalesce((SELECT max(deleted_at) FROM sync_tombstones WHERE entity = 'tags'), ''))").arg(NOW);

// Dates are stored as text, YYYY-MM-DD.
#define YEAR_OF(date) "CAST(strftime('%Y', " date ") AS INTEGER)"

/** The day an instant fell on here. Stored ones are in UTC, where it can differ. */
QDate localDay(const QVariant &instant)
{
    return instant.toDateTime().toLocalTime().date();
}

/** Sorts rows by the text under `key`; equal ones keep their order. */
void sortByName(QVariantList &rows, const QString &key)
{
    const NameOrder before;
    std::stable_sort(rows.begin(), rows.end(), [&](const QVariant &a, const QVariant &b) {
        return before(a.toMap().value(key).toString(), b.toMap().value(key).toString());
    });
}

} // namespace

DatabaseManager &DatabaseManager::instance()
{
    static DatabaseManager inst;
    return inst;
}

DatabaseManager::~DatabaseManager()
{
    disconnect();
}

bool DatabaseManager::connect(QString *error)
{
    if (m_db.isOpen())
        return true;

    if (!m_db.isValid())
        m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"));

    const QString path = Library::filePath();
    QString reason;
    m_lastOpenResult = Library::open(m_db, path, &reason);
    if (m_lastOpenResult != Library::OpenResult::Ok) {
        qCritical().noquote() << "Cannot open the library" << path << "-" << reason;
        if (error)
            *error = reason;
        return false;
    }

    // A book that is read has been read at least once. Only where nothing was
    // counted, so it never overwrites a real reread tally.
    QSqlQuery q(m_db);
    if (!q.exec("UPDATE books SET read_count = 1 WHERE status = 'read' AND read_count = 0"))
        qWarning() << "read_count repair error:" << q.lastError().text();

    qInfo().noquote() << "Library opened:" << path;
    return true;
}

void DatabaseManager::disconnect()
{
    if (m_db.isOpen())
        m_db.close();
}

bool DatabaseManager::isConnected() const
{
    return m_db.isOpen();
}

bool DatabaseManager::isChosen() const
{
    QSqlQuery q(m_db);
    if (!q.exec("SELECT 1 FROM library_info WHERE key = 'chosen'")) {
        qWarning() << "isChosen error:" << q.lastError().text();
        return false;
    }
    return q.next();
}

bool DatabaseManager::setChosen()
{
    QSqlQuery q(m_db);
    if (q.exec("INSERT INTO library_info (key, value) VALUES ('chosen', '1') ON CONFLICT (key) DO NOTHING"))
        return true;
    qWarning() << "setChosen error:" << q.lastError().text();
    return false;
}

// ─── Book CRUD ──────────────────────────────────────────────

QVector<Book> DatabaseManager::fetchAllBooks(bool *failed)
{
    if (failed)
        *failed = true;
    QHash<int, QStringList> tags;
    if (!fetchTagsByBook(m_db, &tags))
        return {};

    QVector<Book> books;
    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM books ORDER BY updated_at DESC, id DESC");
    q.exec();
    while (q.next()) {
        Book book = Book::fromSqlRecord(q.record());
        book.tags = tags.value(book.id);
        books.append(book);
    }
    // Reading can also break off half way.
    if (q.lastError().isValid()) {
        qWarning() << "fetchAllBooks error:" << q.lastError().text();
        return {};
    }
    if (failed)
        *failed = false;
    return books;
}

std::optional<Book> DatabaseManager::fetchBookById(int id, bool *failed)
{
    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM books WHERE id = :id");
    q.bindValue(":id", id);

    if (failed)
        *failed = true;
    if (!q.exec()) {
        qWarning() << "fetchBookById error:" << q.lastError().text();
        return std::nullopt;
    }
    if (!q.next()) {
        if (failed)
            *failed = false;
        qWarning() << "fetchBookById: no book" << id;
        return std::nullopt;
    }

    Book book = Book::fromSqlRecord(q.record());
    bool tagsFailed = false;
    book.tags = fetchTagsForBook(book.id, &tagsFailed);
    if (tagsFailed)
        return std::nullopt;
    if (failed)
        *failed = false;
    return book;
}

int DatabaseManager::insertBook(const Book &book, bool *refused)
{
    QSqlQuery q(m_db);
    q.prepare(
        "INSERT INTO books (title, author, genre, page_count, start_date, end_date, "
        "  rating, status, notes, isbn, publisher, publication_year, language, "
        "  cover_image_path, item_type, is_non_fiction, audio_mode, current_page, series, "
        "  publication_date, summary, review, is_priority, read_count) "
        "VALUES (:title, :author, :genre, :pageCount, :startDate, :endDate, "
        "  :rating, :status, :notes, :isbn, :publisher, :pubYear, :language, "
        "  :coverPath, :itemType, :isNonFiction, :audioMode, :currentPage, :series, "
        "  :pubDate, :summary, :review, :isPriority, :readCount)"
    );

    q.bindValue(":title",        book.title);
    q.bindValue(":author",       book.author);
    q.bindValue(":genre",        book.genre.isEmpty() ? QVariant() : book.genre);
    q.bindValue(":pageCount",    book.pageCount > 0 ? book.pageCount : QVariant());
    q.bindValue(":startDate",    book.startDate.isValid() ? book.startDate : QVariant());
    q.bindValue(":endDate",      book.endDate.isValid() ? book.endDate : QVariant());
    q.bindValue(":rating",       book.rating > 0 ? book.rating : QVariant());
    q.bindValue(":status",       book.status);
    q.bindValue(":notes",        book.notes.isEmpty() ? QVariant() : book.notes);
    q.bindValue(":isbn",         book.isbn.isEmpty() ? QVariant() : book.isbn);
    q.bindValue(":publisher",    book.publisher.isEmpty() ? QVariant() : book.publisher);
    q.bindValue(":pubYear",      book.publicationYear > 0 ? book.publicationYear : QVariant());
    q.bindValue(":language",     book.language.isEmpty() ? QVariant() : book.language);
    q.bindValue(":coverPath",    book.coverImagePath.isEmpty() ? QVariant() : book.coverImagePath);
    q.bindValue(":itemType",     book.itemType);
    q.bindValue(":isNonFiction", book.isNonFiction);
    q.bindValue(":audioMode",    book.audioMode);
    q.bindValue(":currentPage",  book.currentPage);
    q.bindValue(":series",       book.series.isEmpty() ? QVariant() : book.series);
    q.bindValue(":pubDate",      book.publicationDate.isValid() ? book.publicationDate : QVariant());
    q.bindValue(":summary",      book.summary.isEmpty() ? QVariant() : book.summary);
    q.bindValue(":review",       book.review.isEmpty() ? QVariant() : book.review);
    q.bindValue(":isPriority",   book.isPriority);
    // A book added straight as 'read' has been read once even though no completion
    // event ran through markAsRead(); otherwise honour whatever count came in.
    q.bindValue(":readCount",    book.readCount > 0 ? book.readCount
                                 : (book.status == QStringLiteral("read") ? 1 : 0));

    if (!q.exec()) {
        qWarning() << "insertBook error:" << q.lastError().text();
        if (refused)
            *refused = BookWorm::isRefusal(q.lastError());
        return -1;
    }

    return q.lastInsertId().toInt();
}

bool DatabaseManager::updateBook(const Book &book, bool *found)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "UPDATE books SET title = :title, author = :author, genre = :genre, "
        "  page_count = :pageCount, start_date = :startDate, end_date = :endDate, "
        "  rating = :rating, status = :status, notes = :notes, isbn = :isbn, "
        "  publisher = :publisher, publication_year = :pubYear, language = :language, "
        "  cover_image_path = :coverPath, item_type = :itemType, "
        "  is_non_fiction = :isNonFiction, audio_mode = :audioMode, "
        "  current_page = :currentPage, "
        "  series = :series, publication_date = :pubDate, "
        "  summary = :summary, review = :review, is_priority = :isPriority, "
        "  read_count = :readCount, updated_at = %1, client_updated_at = %1 "
        "WHERE id = :id"
    ).arg(NOW));

    q.bindValue(":id",           book.id);
    q.bindValue(":title",        book.title);
    q.bindValue(":author",       book.author);
    q.bindValue(":genre",        book.genre.isEmpty() ? QVariant() : book.genre);
    q.bindValue(":pageCount",    book.pageCount > 0 ? book.pageCount : QVariant());
    q.bindValue(":startDate",    book.startDate.isValid() ? book.startDate : QVariant());
    q.bindValue(":endDate",      book.endDate.isValid() ? book.endDate : QVariant());
    q.bindValue(":rating",       book.rating > 0 ? book.rating : QVariant());
    q.bindValue(":status",       book.status);
    q.bindValue(":notes",        book.notes.isEmpty() ? QVariant() : book.notes);
    q.bindValue(":isbn",         book.isbn.isEmpty() ? QVariant() : book.isbn);
    q.bindValue(":publisher",    book.publisher.isEmpty() ? QVariant() : book.publisher);
    q.bindValue(":pubYear",      book.publicationYear > 0 ? book.publicationYear : QVariant());
    q.bindValue(":language",     book.language.isEmpty() ? QVariant() : book.language);
    q.bindValue(":coverPath",    book.coverImagePath.isEmpty() ? QVariant() : book.coverImagePath);
    q.bindValue(":itemType",     book.itemType);
    q.bindValue(":isNonFiction", book.isNonFiction);
    q.bindValue(":audioMode",    book.audioMode);
    q.bindValue(":currentPage",  book.currentPage);
    q.bindValue(":series",       book.series.isEmpty() ? QVariant() : book.series);
    q.bindValue(":pubDate",      book.publicationDate.isValid() ? book.publicationDate : QVariant());
    q.bindValue(":summary",      book.summary.isEmpty() ? QVariant() : book.summary);
    q.bindValue(":review",       book.review.isEmpty() ? QVariant() : book.review);
    q.bindValue(":isPriority",   book.isPriority);
    q.bindValue(":readCount",    book.readCount);

    if (!q.exec()) {
        qWarning() << "updateBook error:" << q.lastError().text();
        return false;
    }
    if (q.numRowsAffected() == 0) {
        qWarning() << "updateBook: no book" << book.id;
        if (found)
            *found = false;
        return false;
    }
    return true;
}

/**
 * Remember a deletion so sync can tell the server about it.
 *
 * Called before the row goes, because the UUID has to be read while it still
 * exists. A hard DELETE alone cannot propagate: a device that never saw the row
 * cannot distinguish "deleted" from "never existed", so its next pull would
 * re-create it here.
 *
 * Both or neither, in one transaction. Without the tombstone the deletion never
 * reaches the other device; a tombstone for a row that is still here would
 * delete it everywhere else.
 *
 * Not a deleted_at column, unlike on the server. The server must serve tombstones
 * to any client for an indefinite window; this side only has to remember its own
 * until they are pushed, and a column would need a condition in every query here.
 */
bool DatabaseManager::recordTombstone(const QString &entity, int id)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO sync_tombstones (entity, uuid, deleted_at) "
                             "SELECT :entity, uuid, "
                             "       %2 "
                             "  FROM %1 WHERE id = :id "
                             "ON CONFLICT (entity, uuid) DO NOTHING").arg(entity, LATER_THAN_ROW));
    q.bindValue(":entity", entity);
    q.bindValue(":id", id);

    if (q.exec())
        return true;
    qWarning() << "recordTombstone failed for" << entity << id << ":" << q.lastError().text();
    return false;
}

bool DatabaseManager::deleteRow(const QString &table, int id, const char *caller)
{
    Transaction transaction(m_db);
    if (!transaction || !recordTombstone(table, id))
        return false;

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM %1 WHERE id = :id").arg(table));
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning().nospace() << caller << " error: " << q.lastError().text();
        return false;
    }
    return transaction.commit();
}

bool DatabaseManager::deleteBook(int id)
{
    return deleteRow(QStringLiteral("books"), id, "deleteBook");
}

// ─── Tags ───────────────────────────────────────────────────

QStringList DatabaseManager::fetchTagsForBook(int bookId, bool *failed)
{
    QStringList tags;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT t.name FROM tags t "
        "JOIN book_tags bt ON bt.tag_id = t.id "
        "WHERE bt.book_id = :bookId"
    );
    q.bindValue(":bookId", bookId);

    q.exec();
    while (q.next())
        tags.append(q.value(0).toString());
    if (q.lastError().isValid())
        qWarning() << "fetchTagsForBook error:" << q.lastError().text();
    if (failed)
        *failed = q.lastError().isValid();
    std::sort(tags.begin(), tags.end(), NameOrder());
    return tags;
}

bool DatabaseManager::fetchTagsByBook(const QSqlDatabase &db, QHash<int, QStringList> *tags)
{
    QSqlQuery q(db);
    q.exec("SELECT bt.book_id, t.name FROM book_tags bt JOIN tags t ON t.id = bt.tag_id");
    while (q.next())
        (*tags)[q.value(0).toInt()].append(q.value(1).toString());
    if (q.lastError().isValid()) {
        qWarning() << "fetchTagsByBook error:" << q.lastError().text();
        return false;
    }

    const NameOrder before;
    for (QStringList &names : *tags)
        std::sort(names.begin(), names.end(), before);
    return true;
}

QStringList DatabaseManager::fetchAllTags()
{
    QStringList tags;
    QSqlQuery q("SELECT name FROM tags", m_db);
    while (q.next())
        tags.append(q.value(0).toString());
    std::sort(tags.begin(), tags.end(), NameOrder());
    return tags;
}

QVariantList DatabaseManager::fetchAllTagsWithColors()
{
    QVariantList result;
    QSqlQuery q("SELECT id, name, color FROM tags", m_db);
    while (q.next()) {
        QVariantMap entry;
        entry["id"]    = q.value("id").toInt();
        entry["name"]  = q.value("name").toString();
        entry["color"] = q.value("color").toString();
        result.append(entry);
    }
    sortByName(result, QStringLiteral("name"));
    return result;
}

bool DatabaseManager::addTagWithColor(const QString &name, const QString &color)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO tags (name, color, client_updated_at) VALUES (:name, :color, %1) "
                             "ON CONFLICT (name) DO NOTHING").arg(AFTER_DELETIONS));
    q.bindValue(":name", name.trimmed());
    q.bindValue(":color", color.isEmpty() ? "#808080" : color);

    if (!q.exec()) {
        qWarning() << "addTagWithColor error:" << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::updateTag(int id, const QString &name, const QString &color)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE tags SET name = :name, color = :color, client_updated_at = %1 "
                             "WHERE id = :id").arg(LATER_THAN_ROW));
    q.bindValue(":id", id);
    q.bindValue(":name", name.trimmed());
    q.bindValue(":color", color.isEmpty() ? "#808080" : color);

    if (!q.exec()) {
        qWarning() << "updateTag error:" << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deleteTag(int id)
{
    return deleteRow(QStringLiteral("tags"), id, "deleteTag");
}

bool DatabaseManager::syncTagsForBook(int bookId, const QStringList &tags, bool *refused)
{
    Transaction transaction(m_db);
    if (!transaction)
        return false;

    const auto ran = [refused](QSqlQuery &q) {
        if (q.exec())
            return true;
        qWarning() << "syncTagsForBook error:" << q.lastError().text();
        if (refused)
            *refused = BookWorm::isRefusal(q.lastError());
        return false;
    };

    // Remove existing associations
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM book_tags WHERE book_id = :bookId");
    q.bindValue(":bookId", bookId);
    if (!ran(q))
        return false;

    // The same name is one tag, letter for letter, as tags.name is UNIQUE.
    QSet<QString> seen;
    for (const QString &tagName : tags) {
        const QString trimmed = tagName.trimmed();
        if (trimmed.isEmpty() || seen.contains(trimmed))
            continue;
        seen.insert(trimmed);

        // Upsert tag
        QSqlQuery upsert(m_db);
        upsert.prepare(QStringLiteral("INSERT INTO tags (name, client_updated_at) VALUES (:name, %1) "
                                      "ON CONFLICT (name) DO NOTHING").arg(AFTER_DELETIONS));
        upsert.bindValue(":name", trimmed);
        if (!ran(upsert))
            return false;

        // Link book <-> tag
        QSqlQuery link(m_db);
        link.prepare("INSERT INTO book_tags (book_id, tag_id) "
                     "VALUES (:bookId, (SELECT id FROM tags WHERE name = :name))");
        link.bindValue(":bookId", bookId);
        link.bindValue(":name", trimmed);
        if (!ran(link))
            return false;
    }

    return transaction.commit();
}

// ─── Quotes ─────────────────────────────────────────────────

QVariantList DatabaseManager::fetchQuotesForBook(int bookId)
{
    QVariantList quotes;
    QSqlQuery q(m_db);
    q.prepare("SELECT id, quote, page FROM favorite_quotes WHERE book_id = :bookId ORDER BY id");
    q.bindValue(":bookId", bookId);

    if (q.exec()) {
        while (q.next()) {
            QVariantMap entry;
            entry["id"]    = q.value("id").toInt();
            entry["quote"] = q.value("quote").toString();
            entry["page"]  = q.value("page").toInt();
            quotes.append(entry);
        }
    }
    return quotes;
}

bool DatabaseManager::addQuote(int bookId, const QString &quote, int page)
{
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO favorite_quotes (book_id, quote, page) VALUES (:bookId, :quote, :page)");
    q.bindValue(":bookId", bookId);
    q.bindValue(":quote",  quote);
    q.bindValue(":page",   page > 0 ? page : QVariant());

    if (!q.exec()) {
        qWarning() << "addQuote error:" << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::removeQuote(int quoteId)
{
    return deleteRow(QStringLiteral("favorite_quotes"), quoteId, "removeQuote");
}

// ─── Highlights ─────────────────────────────────────────────

QVariantList DatabaseManager::fetchHighlightsForBook(int bookId)
{
    QVariantList list;
    QSqlQuery q(m_db);
    q.prepare("SELECT id, title, page, note FROM highlights "
              "WHERE book_id = :bookId ORDER BY page IS NULL, page, id");
    q.bindValue(":bookId", bookId);

    if (q.exec()) {
        while (q.next()) {
            QVariantMap entry;
            entry["id"]    = q.value("id").toInt();
            entry["title"] = q.value("title").toString();
            entry["page"]  = q.value("page").toInt();
            entry["note"]  = q.value("note").toString();
            list.append(entry);
        }
    }
    return list;
}

bool DatabaseManager::addHighlight(int bookId, const QString &title, int page, const QString &note)
{
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO highlights (book_id, title, page, note) VALUES (:bookId, :title, :page, :note)");
    q.bindValue(":bookId", bookId);
    q.bindValue(":title",  title);
    q.bindValue(":page",   page > 0 ? page : QVariant());
    q.bindValue(":note",   note.isEmpty() ? QVariant() : note);

    if (!q.exec()) {
        qWarning() << "addHighlight error:" << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::removeHighlight(int highlightId)
{
    return deleteRow(QStringLiteral("highlights"), highlightId, "removeHighlight");
}

// ─── Challenges ─────────────────────────────────────────────

bool DatabaseManager::setSeriesBooks(const QString &oldName, const QString &name, const QList<int> &bookIds)
{
    QJsonArray ids;
    for (int id : bookIds)
        ids.append(id);

    // One statement, so a series is never left half changed. Only rows that
    // really change are stamped; the stamp is what sync sends.
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "UPDATE books SET "
        "  series = CASE WHEN id IN (SELECT value FROM json_each(:ids)) THEN :name END, "
        "  updated_at = %1, client_updated_at = %1 "
        "WHERE (id IN (SELECT value FROM json_each(:ids)) AND series IS NOT :name) "
        "   OR (TRIM(series) = :old AND TRIM(series) <> '' "
        "       AND id NOT IN (SELECT value FROM json_each(:ids)))").arg(NOW));
    q.bindValue(":ids", QString::fromUtf8(QJsonDocument(ids).toJson(QJsonDocument::Compact)));
    q.bindValue(":name", name);
    q.bindValue(":old", oldName);

    if (!q.exec()) {
        qWarning() << "setSeriesBooks error:" << q.lastError().text();
        return false;
    }
    return true;
}

QVariantList DatabaseManager::fetchAllChallenges()
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare("SELECT id, name, metric, target_value, deadline, created_at, "
              "  period_unit, period_count "
              "FROM challenges ORDER BY deadline, id");

    if (!q.exec()) {
        qWarning() << "fetchAllChallenges error:" << q.lastError().text();
        return result;
    }

    const QDate today = QDate::currentDate();

    while (q.next()) {
        QVariantMap ch;
        const QString metric = q.value("metric").toString();
        const int target      = q.value("target_value").toInt();
        const QDate start     = localDay(q.value("created_at"));
        const QDate deadline  = q.value("deadline").toDate();

        ch["id"]          = q.value("id").toInt();
        ch["name"]        = q.value("name").toString();
        ch["metric"]      = metric;
        ch["targetValue"] = target;
        ch["deadline"]    = deadline.toString(Qt::ISODate);
        ch["createdAt"]   = start.toString(Qt::ISODate);
        ch["periodUnit"]  = q.value("period_unit").toString();
        ch["periodCount"] = q.value("period_count").toInt();

        // Total span and how much of it has elapsed, both at least 1 day so the
        // per-day metric never divides by zero on its first day.
        const int totalDays   = qMax(1, static_cast<int>(start.daysTo(deadline)) + 1);
        const int daysElapsed = qBound(1, static_cast<int>(start.daysTo(today)) + 1, totalDays);

        double currentValue = 0.0;   // shown to the user (books, pages, or avg/day)
        double progress     = 0.0;   // 0..1 bar fill

        if (metric == QStringLiteral("books")) {
            QSqlQuery cq(m_db);
            cq.prepare("SELECT COUNT(*) FROM books "
                       "WHERE status = 'read' AND end_date IS NOT NULL "
                       "AND end_date >= :start AND end_date <= :deadline");
            cq.bindValue(":start", start);
            cq.bindValue(":deadline", deadline);
            int c = 0;
            if (cq.exec() && cq.next()) c = cq.value(0).toInt();
            currentValue = c;
            progress = target > 0 ? qMin(1.0, static_cast<double>(c) / target) : 0.0;
        } else {
            // Pages actually read (from sessions) inside the window — shared by the
            // 'pages' total and the 'pages_per_day' average.
            QSqlQuery pq(m_db);
            pq.prepare("SELECT COALESCE(SUM(page_end - page_start), 0) FROM reading_sessions "
                       "WHERE session_date >= :start AND session_date <= :deadline");
            pq.bindValue(":start", start);
            pq.bindValue(":deadline", deadline);
            int pages = 0;
            if (pq.exec() && pq.next()) pages = pq.value(0).toInt();

            if (metric == QStringLiteral("pages_per_day")) {
                currentValue = static_cast<double>(pages) / daysElapsed;   // avg so far
                const double needed = static_cast<double>(target) * totalDays;
                progress = needed > 0 ? qMin(1.0, static_cast<double>(pages) / needed) : 0.0;
            } else {   // 'pages'
                currentValue = pages;
                progress = target > 0 ? qMin(1.0, static_cast<double>(pages) / target) : 0.0;
            }
        }

        ch["currentValue"] = currentValue;
        ch["progress"]     = progress;
        result.append(ch);
    }
    return result;
}

int DatabaseManager::insertChallenge(const QString &name, const QString &metric, int targetValue,
                                     const QDate &deadline, const QString &periodUnit, int periodCount)
{
    QSqlQuery q(m_db);
    // target_books is kept in sync for backward compatibility with the old column.
    q.prepare("INSERT INTO challenges (name, metric, target_books, target_value, deadline, "
              "  period_unit, period_count) "
              "VALUES (:name, :metric, :target, :target, :deadline, :unit, :count)");
    q.bindValue(":name", name);
    q.bindValue(":metric", metric);
    q.bindValue(":target", targetValue);
    q.bindValue(":deadline", deadline);
    q.bindValue(":unit", periodUnit);
    q.bindValue(":count", periodCount);

    if (!q.exec()) {
        qWarning() << "insertChallenge error:" << q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toInt();
}

bool DatabaseManager::updateChallenge(int id, const QString &name, const QString &metric, int targetValue,
                                      const QDate &start, const QDate &deadline, bool *found)
{
    Transaction transaction(m_db);
    if (!transaction)
        return false;

    QSqlQuery q(m_db);
    q.prepare("SELECT created_at, deadline, period_unit, period_count FROM challenges WHERE id = :id");
    q.bindValue(":id", id);
    if (!q.exec()) {
        qWarning() << "updateChallenge error:" << q.lastError().text();
        return false;
    }
    if (!q.next()) {
        if (found)
            *found = false;
        return false;
    }

    // The day a challenge starts is the local day of created_at. A start picked by
    // hand is kept as noon, so it stays that day also in the neighbouring zones.
    const bool sameStart = localDay(q.value("created_at")) == start;
    const QVariant createdAt = sameStart ? q.value("created_at")
                                         : Library::instant(QDateTime(start, QTime(12, 0)));
    // Moving either end makes it an explicit range, no longer the period it was
    // set up as.
    const bool samePeriod = sameStart && q.value("deadline").toDate() == deadline;
    const QVariant unit = samePeriod ? q.value("period_unit") : QStringLiteral("custom");
    const QVariant count = samePeriod ? q.value("period_count") : 0;

    // client_updated_at is what makes sync pick the change up.
    q.prepare(QStringLiteral(
        "UPDATE challenges SET name = :name, metric = :metric, "
        "  target_books = :target, target_value = :target, "
        "  period_unit = :unit, period_count = :count, "
        "  created_at = :createdAt, deadline = :deadline, client_updated_at = %1 "
        "WHERE id = :id").arg(NOW));
    q.bindValue(":name", name);
    q.bindValue(":metric", metric);
    q.bindValue(":target", targetValue);
    q.bindValue(":unit", unit);
    q.bindValue(":count", count);
    q.bindValue(":createdAt", createdAt);
    q.bindValue(":deadline", deadline);
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning() << "updateChallenge error:" << q.lastError().text();
        return false;
    }
    return transaction.commit();
}

bool DatabaseManager::deleteChallenge(int id)
{
    return deleteRow(QStringLiteral("challenges"), id, "deleteChallenge");
}

QVariantList DatabaseManager::fetchBooksForChallenge(int challengeId)
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare("SELECT created_at, deadline FROM challenges WHERE id = :id");
    q.bindValue(":id", challengeId);

    if (!q.exec() || !q.next())
        return result;

    QDate start = localDay(q.value("created_at"));
    QDate deadline = q.value("deadline").toDate();

    QSqlQuery booksQ(m_db);
    booksQ.prepare(
        "SELECT id, title, author, end_date, cover_image_path FROM books "
        "WHERE status = 'read' AND end_date IS NOT NULL "
        "AND end_date >= :start AND end_date <= :deadline "
        "ORDER BY end_date, id"
    );
    booksQ.bindValue(":start", start);
    booksQ.bindValue(":deadline", deadline);

    if (booksQ.exec()) {
        while (booksQ.next()) {
            QVariantMap entry;
            entry["id"]      = booksQ.value("id").toInt();
            entry["title"]   = booksQ.value("title").toString();
            entry["author"]  = booksQ.value("author").toString();
            entry["endDate"] = booksQ.value("end_date").toDate().toString(Qt::ISODate);
            entry["coverImagePath"] = booksQ.value("cover_image_path").toString();
            result.append(entry);
        }
    }
    return result;
}

bool DatabaseManager::coverInUse(const QString &path) const
{
    // The form stores a picked file as its URL without the scheme or with it,
    // and either may carry the space in "Application Support" as %20.
    const QUrl url = QUrl::fromLocalFile(path);
    const QString encoded = url.toString(QUrl::FullyEncoded);

    QSqlQuery q(m_db);
    q.prepare("SELECT 1 FROM books WHERE cover_image_path IN (?, ?, ?, ?) LIMIT 1");
    q.addBindValue(path);
    q.addBindValue(url.toString());
    q.addBindValue(encoded);
    q.addBindValue(encoded.mid(7));
    return !q.exec() || q.next();
}

// ─── Reading sessions ───────────────────────────────────────

bool DatabaseManager::recordSession(int bookId, int pageStart, int pageEnd, const QString &source)
{
    // Nothing was read — a correction, or a no-op save.
    if (pageEnd <= pageStart)
        return false;

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO reading_sessions (book_id, session_date, page_start, page_end, source) "
        "VALUES (:bookId, :today, :pageStart, :pageEnd, :source) "
        "ON CONFLICT (book_id, session_date, source) DO UPDATE SET "
        "  page_start = min(reading_sessions.page_start, excluded.page_start), "
        "  page_end = max(reading_sessions.page_end, excluded.page_end), "
        "  client_updated_at = %1"
    ).arg(NOW));
    q.bindValue(":bookId",    bookId);
    q.bindValue(":today",     QDate::currentDate());
    q.bindValue(":pageStart", pageStart);
    q.bindValue(":pageEnd",   pageEnd);
    q.bindValue(":source",    source);

    if (!q.exec()) {
        qWarning() << "recordSession error:" << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deleteSession(int sessionId)
{
    return deleteRow(QStringLiteral("reading_sessions"), sessionId, "deleteSession");
}

bool DatabaseManager::sessionDateTaken(int sessionId, const QDate &newDate)
{
    QSqlQuery q(m_db);
    // A conflict is another row sharing this session's book_id AND source that already
    // sits on newDate. Self-match is excluded so keeping the date is never a conflict.
    q.prepare(
        "SELECT 1 FROM reading_sessions o "
        "JOIN reading_sessions s ON s.book_id = o.book_id AND s.source = o.source "
        "WHERE s.id = :id AND o.id <> :id AND o.session_date = :date LIMIT 1"
    );
    q.bindValue(":id",   sessionId);
    q.bindValue(":date", newDate);

    if (!q.exec()) {
        qWarning() << "sessionDateTaken error:" << q.lastError().text();
        // Fail safe: report "taken" so a failed check never lets a duplicate slip past.
        return true;
    }
    return q.next();
}

bool DatabaseManager::updateSession(int sessionId, const QDate &newDate, int newPages)
{
    if (newPages < 1 || !newDate.isValid())
        return false;

    // page_start is the anchor; the edited page count only moves page_end.
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "UPDATE reading_sessions SET session_date = :date, page_end = page_start + :pages, "
        "       client_updated_at = %1 "
        "WHERE id = :id"
    ).arg(NOW));
    q.bindValue(":date",    newDate);
    q.bindValue(":pages",   newPages);
    q.bindValue(":id",      sessionId);

    if (!q.exec()) {
        qWarning() << "updateSession error:" << q.lastError().text();
        return false;
    }
    if (q.numRowsAffected() == 0) {
        qWarning() << "updateSession: session not found" << sessionId;
        return false;
    }
    return true;
}

// ─── Reading session statistics ────────────────────────────

// The audio mode is read from the book on every query rather than stored on the
// session, so relabelling a book also corrects its past statistics. COALESCE guards
// both a NULL column and a NULL bind, either of which would otherwise make the
// predicate NULL and quietly filter everything out.
QVariantList DatabaseManager::sessionDates(int year, const QString &audioMode)
{
    QVariantList dates;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT DISTINCT s.session_date "
        "FROM reading_sessions s JOIN books b ON b.id = s.book_id "
        "WHERE s.source = 'manual' "
        "  AND (:year = 0 OR " YEAR_OF("s.session_date") " = :year) "
        "  AND (COALESCE(:audio, '') = '' OR COALESCE(b.audio_mode, 'none') = :audio) "
        "ORDER BY s.session_date DESC"
    );
    q.bindValue(":year", year);
    q.bindValue(":audio", audioMode);

    if (!q.exec()) {
        qWarning() << "sessionDates error:" << q.lastError().text();
        return dates;
    }
    while (q.next())
        dates.append(q.value(0).toDate());
    return dates;
}

QVariantList DatabaseManager::pagesPerDay(int year, const QString &audioMode, int lastNDays)
{
    QVariantList result;
    QSqlQuery q(m_db);

    // The rolling window is anchored to today, so it only makes sense for "all time".
    // With a year selected, that window would exclude every day of any past year and
    // the chart would silently come back empty — the year itself is the scope instead.
    if (year > 0) {
        q.prepare(
            "SELECT s.session_date, SUM(s.page_end - s.page_start) AS pages "
            "FROM reading_sessions s JOIN books b ON b.id = s.book_id "
            "WHERE s.source = 'manual' "
            "  AND " YEAR_OF("s.session_date") " = :year "
            "  AND (COALESCE(:audio, '') = '' OR COALESCE(b.audio_mode, 'none') = :audio) "
            "GROUP BY s.session_date ORDER BY s.session_date"
        );
        q.bindValue(":year", year);
    } else {
        q.prepare(
            "SELECT s.session_date, SUM(s.page_end - s.page_start) AS pages "
            "FROM reading_sessions s JOIN books b ON b.id = s.book_id "
            "WHERE s.source = 'manual' "
            "  AND s.session_date >= :from "
            "  AND (COALESCE(:audio, '') = '' OR COALESCE(b.audio_mode, 'none') = :audio) "
            "GROUP BY s.session_date ORDER BY s.session_date"
        );
        q.bindValue(":from", QDate::currentDate().addDays(-lastNDays));
    }
    q.bindValue(":audio", audioMode);

    if (!q.exec()) {
        qWarning() << "pagesPerDay error:" << q.lastError().text();
        return result;
    }
    while (q.next()) {
        QVariantMap entry;
        entry["date"]  = q.value(0).toDate();
        entry["pages"] = q.value(1).toInt();
        result.append(entry);
    }
    return result;
}

QVariantList DatabaseManager::pagesByWeekday(int year, const QString &audioMode)
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT CAST(strftime('%w', s.session_date) AS INTEGER) AS dow, SUM(s.page_end - s.page_start) AS pages "
        "FROM reading_sessions s JOIN books b ON b.id = s.book_id "
        "WHERE s.source = 'manual' "
        "  AND (:year = 0 OR " YEAR_OF("s.session_date") " = :year) "
        "  AND (COALESCE(:audio, '') = '' OR COALESCE(b.audio_mode, 'none') = :audio) "
        "GROUP BY dow ORDER BY dow"
    );
    q.bindValue(":year", year);
    q.bindValue(":audio", audioMode);

    if (!q.exec()) {
        qWarning() << "pagesByWeekday error:" << q.lastError().text();
        return result;
    }
    while (q.next()) {
        QVariantMap entry;
        entry["weekday"] = q.value(0).toInt();  // 0 = Sunday
        entry["pages"]   = q.value(1).toInt();
        result.append(entry);
    }
    return result;
}

QVariantList DatabaseManager::recentSessions(int year, const QString &audioMode, int limit)
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT s.id, s.session_date, s.page_start, s.page_end, s.source, b.title, b.author "
        "FROM reading_sessions s JOIN books b ON b.id = s.book_id "
        "WHERE (:year = 0 OR " YEAR_OF("s.session_date") " = :year) "
        "  AND (COALESCE(:audio, '') = '' OR COALESCE(b.audio_mode, 'none') = :audio) "
        "ORDER BY s.session_date DESC, s.id DESC LIMIT :limit"
    );
    q.bindValue(":year",  year);
    q.bindValue(":audio", audioMode);
    q.bindValue(":limit", limit);

    if (!q.exec()) {
        qWarning() << "recentSessions error:" << q.lastError().text();
        return result;
    }
    while (q.next()) {
        QVariantMap entry;
        entry["id"]     = q.value(0).toInt();
        entry["date"]   = q.value(1).toDate();
        entry["pages"]  = q.value(3).toInt() - q.value(2).toInt();
        entry["source"] = q.value(4).toString();
        entry["title"]  = q.value(5).toString();
        entry["author"] = q.value(6).toString();
        result.append(entry);
    }
    return result;
}

QVariantList DatabaseManager::readingProjections()
{
    QVariantList result;
    QSqlQuery q(m_db);
    // Pace comes from the book's own manual sessions: total pages read over the
    // number of distinct days it was read. A LEFT JOIN keeps books that have no
    // session yet (they come back with zero pace and hasEstimate = false).
    q.prepare(
        "SELECT b.id, b.title, b.author, b.current_page, b.page_count, "
        "  COALESCE(SUM(s.page_end - s.page_start), 0) AS pages_read, "
        "  COUNT(DISTINCT s.session_date) AS reading_days "
        "FROM books b "
        "LEFT JOIN reading_sessions s ON s.book_id = b.id AND s.source = 'manual' "
        "WHERE b.status = 'reading' "
        "GROUP BY b.id, b.title, b.author, b.current_page, b.page_count "
        "ORDER BY b.id"
    );

    if (!q.exec()) {
        qWarning() << "readingProjections error:" << q.lastError().text();
        return result;
    }

    const QDate today = QDate::currentDate();
    while (q.next()) {
        const int currentPage = q.value("current_page").toInt();
        const int pageCount   = q.value("page_count").toInt();
        const int pagesLeft   = qMax(0, pageCount - currentPage);
        if (pagesLeft <= 0)
            continue;  // effectively finished; nothing to project

        const int pagesRead   = q.value("pages_read").toInt();
        const int readingDays = q.value("reading_days").toInt();
        const double pace = readingDays > 0
                            ? static_cast<double>(pagesRead) / readingDays : 0.0;

        QVariantMap entry;
        entry["id"]          = q.value("id").toInt();
        entry["title"]       = q.value("title").toString();
        entry["author"]      = q.value("author").toString();
        entry["currentPage"] = currentPage;
        entry["pageCount"]   = pageCount;
        entry["pagesLeft"]   = pagesLeft;
        entry["pacePerDay"]  = pace;

        if (pace > 0.0) {
            const int daysLeft = static_cast<int>(std::ceil(pagesLeft / pace));
            entry["daysLeft"]    = daysLeft;
            entry["finishDate"]  = today.addDays(daysLeft);
            entry["hasEstimate"] = true;
        } else {
            entry["daysLeft"]    = 0;
            entry["finishDate"]  = QVariant(QMetaType(QMetaType::QDate));
            entry["hasEstimate"] = false;
        }
        result.append(entry);
    }
    sortByName(result, QStringLiteral("title"));
    return result;
}

QVariantList DatabaseManager::fetchSessionsForBookRaw(int bookId)
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare("SELECT session_date, page_start, page_end, source "
              "FROM reading_sessions WHERE book_id = :bookId ORDER BY session_date, id");
    q.bindValue(":bookId", bookId);
    if (!q.exec()) {
        qWarning() << "fetchSessionsForBookRaw error:" << q.lastError().text();
        return result;
    }
    while (q.next()) {
        QVariantMap e;
        e["date"]      = q.value(0).toDate();
        e["pageStart"] = q.value(1).toInt();
        e["pageEnd"]   = q.value(2).toInt();
        e["source"]    = q.value(3).toString();
        result.append(e);
    }
    return result;
}

bool DatabaseManager::restoreSession(int bookId, const QDate &date, int pageStart,
                                     int pageEnd, const QString &source)
{
    QSqlQuery q(m_db);
    // A straight insert; ON CONFLICT keeps it harmless if the same day/source is
    // somehow already present (the UNIQUE constraint would otherwise fail the undo).
    q.prepare(
        "INSERT INTO reading_sessions (book_id, session_date, page_start, page_end, source) "
        "VALUES (:bookId, :date, :pageStart, :pageEnd, :source) "
        "ON CONFLICT (book_id, session_date, source) DO NOTHING"
    );
    q.bindValue(":bookId",    bookId);
    q.bindValue(":date",      date);
    q.bindValue(":pageStart", pageStart);
    q.bindValue(":pageEnd",   pageEnd);
    q.bindValue(":source",    source);
    if (!q.exec()) {
        qWarning() << "restoreSession error:" << q.lastError().text();
        return false;
    }
    return true;
}

int DatabaseManager::totalSessionPages(int year, const QString &audioMode)
{
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT COALESCE(SUM(s.page_end - s.page_start), 0) "
        "FROM reading_sessions s JOIN books b ON b.id = s.book_id "
        "WHERE s.source = 'manual' "
        "  AND (:year = 0 OR " YEAR_OF("s.session_date") " = :year) "
        "  AND (COALESCE(:audio, '') = '' OR COALESCE(b.audio_mode, 'none') = :audio)"
    );
    q.bindValue(":year", year);
    q.bindValue(":audio", audioMode);

    if (!q.exec() || !q.next()) {
        qWarning() << "totalSessionPages error:" << q.lastError().text();
        return 0;
    }
    return q.value(0).toInt();
}

int DatabaseManager::readingDayCount(int year, const QString &audioMode)
{
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT COUNT(DISTINCT s.session_date) "
        "FROM reading_sessions s JOIN books b ON b.id = s.book_id "
        "WHERE s.source = 'manual' "
        "  AND (:year = 0 OR " YEAR_OF("s.session_date") " = :year) "
        "  AND (COALESCE(:audio, '') = '' OR COALESCE(b.audio_mode, 'none') = :audio)"
    );
    q.bindValue(":year", year);
    q.bindValue(":audio", audioMode);

    if (!q.exec() || !q.next()) {
        qWarning() << "readingDayCount error:" << q.lastError().text();
        return 0;
    }
    return q.value(0).toInt();
}

// ─── Reset ──────────────────────────────────────────────────

bool DatabaseManager::resetAllData()
{
    Transaction transaction(m_db);
    if (!transaction)
        return false;

    QSqlQuery q(m_db);
    // Order matters for foreign keys. The tombstones go too: reset is local-only,
    // and queuing one per row would push a wipe to the server, which is not what
    // "reset this computer" asks for.
    for (const char *table : { "favorite_quotes", "highlights", "reading_sessions", "book_tags",
                               "challenges", "books", "tags", "sync_tombstones" }) {
        if (!q.exec(QStringLiteral("DELETE FROM %1").arg(QLatin1String(table)))) {
            qWarning() << "resetAllData error:" << q.lastError().text();
            return false;
        }
    }
    return transaction.commit();
}

// ─── Statistics ─────────────────────────────────────────────

int DatabaseManager::totalBooksRead(int year)
{
    QSqlQuery q(m_db);
    if (year > 0) {
        q.prepare("SELECT COUNT(*) FROM books WHERE status = 'read'"
                  " AND " YEAR_OF("end_date") " = :year");
        q.bindValue(":year", year);
        q.exec();
    } else {
        q.exec("SELECT COUNT(*) FROM books WHERE status = 'read'");
    }
    return q.next() ? q.value(0).toInt() : 0;
}

int DatabaseManager::totalPagesRead(int year)
{
    QSqlQuery q(m_db);
    if (year > 0) {
        q.prepare("SELECT COALESCE(SUM(page_count), 0) FROM books WHERE status = 'read'"
                  " AND " YEAR_OF("end_date") " = :year");
        q.bindValue(":year", year);
        q.exec();
    } else {
        q.exec("SELECT COALESCE(SUM(page_count), 0) FROM books WHERE status = 'read'");
    }
    return q.next() ? q.value(0).toInt() : 0;
}

double DatabaseManager::averageRating(int year)
{
    QSqlQuery q(m_db);
    if (year > 0) {
        q.prepare("SELECT COALESCE(AVG(rating), 0) FROM books WHERE rating > 0"
                  " AND " YEAR_OF("COALESCE(end_date, start_date)") " = :year");
        q.bindValue(":year", year);
        q.exec();
    } else {
        q.exec("SELECT COALESCE(AVG(rating), 0) FROM books WHERE rating > 0");
    }
    return q.next() ? q.value(0).toDouble() : 0.0;
}

QVariantList DatabaseManager::genreDistribution(int year)
{
    QVariantList result;
    QSqlQuery q(m_db);
    if (year > 0) {
        q.prepare("SELECT genre, COUNT(*) as count FROM books "
                  "WHERE status = 'read' AND genre IS NOT NULL AND genre != '' "
                  "AND " YEAR_OF("end_date") " = :year "
                  "GROUP BY genre");
        q.bindValue(":year", year);
        q.exec();
    } else {
        q.exec("SELECT genre, COUNT(*) as count FROM books "
               "WHERE status = 'read' AND genre IS NOT NULL AND genre != '' "
               "GROUP BY genre");
    }

    while (q.next()) {
        QVariantMap entry;
        entry["genre"] = q.value("genre").toString();
        entry["count"] = q.value("count").toInt();
        result.append(entry);
    }
    sortByName(result, QStringLiteral("genre"));
    std::stable_sort(result.begin(), result.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("count").toInt() > b.toMap().value("count").toInt();
    });
    return result;
}

QVariantList DatabaseManager::booksPerMonth()
{
    QVariantList result;
    QSqlQuery q(
        "SELECT strftime('%Y-%m', end_date) as month, COUNT(*) as count "
        "FROM books WHERE status = 'read' AND end_date IS NOT NULL "
        "GROUP BY month ORDER BY month DESC LIMIT 12",
        m_db
    );

    while (q.next()) {
        QVariantMap entry;
        entry["month"] = q.value("month").toString();
        entry["count"] = q.value("count").toInt();
        result.append(entry);
    }

    // Reverse so oldest is first (for charts)
    std::reverse(result.begin(), result.end());
    return result;
}

// ─── Statistics (extended) ──────────────────────────────────

int DatabaseManager::totalBooks(int year)
{
    QSqlQuery q(m_db);
    if (year > 0) {
        q.prepare("SELECT COUNT(*) FROM books"
                  " WHERE " YEAR_OF("COALESCE(end_date, start_date)") " = :year");
        q.bindValue(":year", year);
        q.exec();
    } else {
        q.exec("SELECT COUNT(*) FROM books");
    }
    return q.next() ? q.value(0).toInt() : 0;
}

double DatabaseManager::averagePagesPerBook(int year)
{
    QSqlQuery q(m_db);
    if (year > 0) {
        q.prepare("SELECT COALESCE(AVG(page_count), 0) FROM books "
                  "WHERE status IN ('read', 'reading') AND page_count > 0"
                  " AND " YEAR_OF("COALESCE(end_date, start_date)") " = :year");
        q.bindValue(":year", year);
    } else {
        q.prepare("SELECT COALESCE(AVG(page_count), 0) FROM books "
                  "WHERE status IN ('read', 'reading') AND page_count > 0");
    }
    if (q.exec() && q.next())
        return q.value(0).toDouble();
    return 0.0;
}

// Authors of at least two finished books: one book is not a preference.
QVariantList DatabaseManager::topAuthors(int year)
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT author, COUNT(*) AS count, COALESCE(AVG(NULLIF(rating, 0)), 0) AS avg_rating "
        "FROM books "
        "WHERE status = 'read' AND author <> '' "
        "  AND (:allYears OR " YEAR_OF("end_date") " = :year) "
        "GROUP BY author HAVING COUNT(*) >= 2"
    );
    q.bindValue(":allYears", year <= 0);
    q.bindValue(":year", year);

    if (!q.exec()) {
        qWarning() << "topAuthors error:" << q.lastError().text();
        return result;
    }
    while (q.next()) {
        QVariantMap entry;
        entry["author"]    = q.value("author").toString();
        entry["count"]     = q.value("count").toInt();
        entry["avgRating"] = q.value("avg_rating").toDouble();
        result.append(entry);
    }
    // Cut only once sorted: which of several equal authors is left out is a
    // matter of their names.
    sortByName(result, QStringLiteral("author"));
    std::stable_sort(result.begin(), result.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        if (x.value("count") != y.value("count"))
            return x.value("count").toInt() > y.value("count").toInt();
        return x.value("avgRating").toDouble() > y.value("avgRating").toDouble();
    });
    return result.mid(0, 6);
}

// Every rating from 6 down to 1, including those never given; empty when nothing
// has been rated.
QVariantList DatabaseManager::ratingDistribution(int year)
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT rating, COUNT(*) AS count FROM books "
        "WHERE status = 'read' AND rating IS NOT NULL "
        "  AND (:allYears OR " YEAR_OF("end_date") " = :year) "
        "GROUP BY rating"
    );
    q.bindValue(":allYears", year <= 0);
    q.bindValue(":year", year);

    if (!q.exec()) {
        qWarning() << "ratingDistribution error:" << q.lastError().text();
        return result;
    }
    QHash<int, int> counts;
    while (q.next())
        counts[q.value(0).toInt()] = q.value(1).toInt();
    if (counts.isEmpty())
        return result;

    for (int rating = 6; rating >= 1; --rating)
        result.append(QVariantMap{ { "rating", rating }, { "count", counts.value(rating) } });
    return result;
}

QVariantList DatabaseManager::booksPerYear()
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT "
        "  " YEAR_OF("end_date") " AS year, "
        "  COUNT(*) AS count, "
        "  COALESCE(SUM(page_count), 0) AS total_pages, "
        "  CAST(round(COALESCE(AVG(page_count), 0)) AS INTEGER) AS avg_pages, "
        "  COALESCE(AVG(NULLIF(rating, 0)), 0) AS avg_rating "
        "FROM books "
        "WHERE status = 'read' AND end_date IS NOT NULL "
        "GROUP BY year ORDER BY year DESC"
    );

    if (!q.exec()) {
        qWarning() << "booksPerYear error:" << q.lastError().text();
        return result;
    }

    while (q.next()) {
        QVariantMap entry;
        entry["year"]       = q.value("year").toInt();
        entry["count"]      = q.value("count").toInt();
        entry["totalPages"] = q.value("total_pages").toInt();
        entry["avgPages"]   = q.value("avg_pages").toInt();
        entry["avgRating"]  = q.value("avg_rating").toDouble();
        result.append(entry);
    }
    return result;
}

// Always twelve entries, January to December.
QVariantList DatabaseManager::booksPerMonthForYear(int year)
{
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT CAST(strftime('%m', end_date) AS INTEGER) AS month_num, COUNT(*) AS count "
        "FROM books "
        "WHERE status = 'read' AND " YEAR_OF("end_date") " = :year "
        "GROUP BY month_num"
    );
    q.bindValue(":year", year);

    QHash<int, int> counts;
    if (!q.exec())
        qWarning() << "booksPerMonthForYear error:" << q.lastError().text();
    while (q.next())
        counts[q.value(0).toInt()] = q.value(1).toInt();

    QVariantList result;
    for (int month = 1; month <= 12; ++month)
        result.append(QVariantMap{ { "month", month }, { "count", counts.value(month) } });
    return result;
}

QVariantMap DatabaseManager::statusDistribution(int year)
{
    QVariantMap result;
    result["reading"]   = 0;
    result["read"]      = 0;
    result["planned"]   = 0;

    QSqlQuery q(m_db);
    if (year > 0) {
        q.prepare("SELECT status, COUNT(*) AS count FROM books"
                  " WHERE " YEAR_OF("COALESCE(end_date, start_date)") " = :year"
                  " GROUP BY status");
        q.bindValue(":year", year);
        q.exec();
    } else {
        q.exec("SELECT status, COUNT(*) AS count FROM books GROUP BY status");
    }
    while (q.next()) {
        result[q.value("status").toString()] = q.value("count").toInt();
    }
    return result;
}

QVariantList DatabaseManager::getAvailableYears()
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT DISTINCT y FROM ("
        "  SELECT " YEAR_OF("start_date") " AS y FROM books WHERE start_date IS NOT NULL "
        "  UNION "
        "  SELECT " YEAR_OF("end_date") " AS y FROM books WHERE end_date IS NOT NULL"
        ") sub ORDER BY y DESC"
    );

    if (q.exec()) {
        while (q.next())
            result.append(q.value(0).toInt());
    }
    return result;
}
