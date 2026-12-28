#include "databasemanager.h"
#include "../constants.h"

#include <QSqlQuery>
#include <QUrl>
#include <QSqlError>
#include <QSqlRecord>
#include <QVariantMap>
#include <QDebug>
#include <QSettings>
#include <cmath>

DatabaseManager &DatabaseManager::instance()
{
    static DatabaseManager inst;
    return inst;
}

DatabaseManager::~DatabaseManager()
{
    disconnect();
}

bool DatabaseManager::connect()
{
    if (m_db.isOpen())
        return true;

    m_db = QSqlDatabase::addDatabase(BookWorm::Config::DB_DRIVER);
    m_db.setHostName(BookWorm::Config::dbHost());
    m_db.setPort(BookWorm::Config::dbPort());
    m_db.setDatabaseName(BookWorm::Config::dbName());
    m_db.setUserName(BookWorm::Config::dbUser());
    m_db.setPassword(BookWorm::Config::dbPassword());

    if (!m_db.open()) {
        qCritical() << "Database connection failed:" << m_db.lastError().text();
        return false;
    }

    qInfo() << "Connected to PostgreSQL database:" << BookWorm::Config::dbName();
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

bool DatabaseManager::initializeSchema()
{
    QSqlQuery q(m_db);

    const QStringList statements = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS books ("
            "  id SERIAL PRIMARY KEY,"
            "  title VARCHAR(512) NOT NULL,"
            "  author VARCHAR(512) NOT NULL,"
            "  genre VARCHAR(128),"
            "  page_count INTEGER DEFAULT 0,"
            "  start_date DATE,"
            "  end_date DATE,"
            "  rating SMALLINT CHECK (rating >= 1 AND rating <= 10),"
            "  status VARCHAR(16) NOT NULL DEFAULT 'planned'"
            "    CHECK (status IN ('reading', 'read', 'planned', 'abandoned')),"
            "  notes TEXT,"
            "  isbn VARCHAR(20),"
            "  publisher VARCHAR(256),"
            "  publication_year SMALLINT,"
            "  language VARCHAR(64) DEFAULT 'English',"
            "  cover_image_path VARCHAR(1024),"
            "  created_at TIMESTAMP WITH TIME ZONE DEFAULT NOW(),"
            "  updated_at TIMESTAMP WITH TIME ZONE DEFAULT NOW()"
            ")"
        ),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS tags ("
            "  id SERIAL PRIMARY KEY,"
            "  name VARCHAR(128) NOT NULL UNIQUE"
            ")"
        ),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS book_tags ("
            "  book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,"
            "  tag_id INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,"
            "  PRIMARY KEY (book_id, tag_id)"
            ")"
        ),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS favorite_quotes ("
            "  id SERIAL PRIMARY KEY,"
            "  book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,"
            "  quote TEXT NOT NULL,"
            "  page INTEGER"
            ")"
        )
    };

    for (const auto &sql : statements) {
        if (!q.exec(sql)) {
            qWarning() << "Schema init error:" << q.lastError().text();
            return false;
        }
    }

    // Migrations: add new columns if missing
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS item_type VARCHAR(32) DEFAULT 'book'");
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS is_non_fiction BOOLEAN DEFAULT FALSE");
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS current_page INTEGER DEFAULT 0");
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS series VARCHAR(256)");
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS publication_date DATE");
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS summary TEXT");
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS review TEXT");
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS audio_mode VARCHAR(32) DEFAULT 'none'");
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS is_priority BOOLEAN DEFAULT FALSE");
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS read_count INTEGER NOT NULL DEFAULT 0");
    // The synced identity of a cover: SHA-256 of the bytes that were uploaded.
    // cover_image_path stays alongside it and stays local — it points at
    // wherever the user picked the file on this machine, which means nothing on
    // another. The hash is what travels.
    q.exec("ALTER TABLE books ADD COLUMN IF NOT EXISTS cover_hash CHAR(64)");
    // One-time backfill: books already 'read' before this column existed count as
    // read once. Guarded on read_count = 0 so it never overwrites a real reread tally.
    q.exec("UPDATE books SET read_count = 1 WHERE status = 'read' AND read_count = 0");

    // Update rating constraint to allow 1-6 instead of 1-10
    q.exec("UPDATE books SET rating = LEAST(rating, 6) WHERE rating > 6");
    q.exec("ALTER TABLE books DROP CONSTRAINT IF EXISTS books_rating_check");
    q.exec("ALTER TABLE books ADD CONSTRAINT books_rating_check CHECK (rating >= 1 AND rating <= 6)");

    // Update status constraint to allow 'abandoned'
    q.exec("ALTER TABLE books DROP CONSTRAINT IF EXISTS books_status_check");
    q.exec("ALTER TABLE books ADD CONSTRAINT books_status_check "
           "CHECK (status IN ('reading', 'read', 'planned', 'abandoned'))");

    // Challenges table
    q.exec("CREATE TABLE IF NOT EXISTS challenges ("
           "  id SERIAL PRIMARY KEY,"
           "  name VARCHAR(256) NOT NULL,"
           "  target_books INTEGER NOT NULL DEFAULT 1,"
           "  deadline DATE NOT NULL,"
           "  created_at TIMESTAMP WITH TIME ZONE DEFAULT NOW()"
           ")");
    // Generalise challenges beyond a book count: a metric ('books' | 'pages' |
    // 'pages_per_day'), a generic target, and the period the deadline came from.
    q.exec("ALTER TABLE challenges ADD COLUMN IF NOT EXISTS metric VARCHAR(24) NOT NULL DEFAULT 'books'");
    q.exec("ALTER TABLE challenges ADD COLUMN IF NOT EXISTS target_value INTEGER NOT NULL DEFAULT 1");
    q.exec("ALTER TABLE challenges ADD COLUMN IF NOT EXISTS period_unit VARCHAR(12) DEFAULT 'custom'");
    q.exec("ALTER TABLE challenges ADD COLUMN IF NOT EXISTS period_count INTEGER DEFAULT 0");
    // Book-count challenges keep target_value in step with the legacy target_books.
    q.exec("UPDATE challenges SET target_value = target_books WHERE metric = 'books'");

    // Highlights table
    q.exec("CREATE TABLE IF NOT EXISTS highlights ("
           "  id SERIAL PRIMARY KEY,"
           "  book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,"
           "  title VARCHAR(256) NOT NULL,"
           "  page INTEGER,"
           "  note TEXT,"
           "  created_at TIMESTAMP WITH TIME ZONE DEFAULT NOW()"
           ")");

    // Reading sessions table
    q.exec("CREATE TABLE IF NOT EXISTS reading_sessions ("
           "  id SERIAL PRIMARY KEY,"
           "  book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,"
           "  session_date DATE NOT NULL,"
           "  page_start INTEGER NOT NULL,"
           "  page_end INTEGER NOT NULL,"
           "  source VARCHAR(16) NOT NULL DEFAULT 'manual',"
           "  created_at TIMESTAMP WITH TIME ZONE DEFAULT NOW(),"
           "  UNIQUE (book_id, session_date, source)"
           ")");

    // Indexes (safe to call multiple times)
    q.exec("CREATE INDEX IF NOT EXISTS idx_books_status ON books(status)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_books_genre ON books(genre)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_books_end_date ON books(end_date)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_book_tags_book_id ON book_tags(book_id)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_favorite_quotes_book_id ON favorite_quotes(book_id)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_challenges_deadline ON challenges(deadline)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_highlights_book_id ON highlights(book_id)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_reading_sessions_book_id ON reading_sessions(book_id)");
    q.exec("CREATE INDEX IF NOT EXISTS idx_reading_sessions_date ON reading_sessions(session_date)");

    // Tags: add color column
    q.exec("ALTER TABLE tags ADD COLUMN IF NOT EXISTS color VARCHAR(9) DEFAULT '#808080'");

    // ─── Sync columns ────────────────────────────────────────────────────────
    //
    // Added for every user, whether or not they ever enable sync (D8). Keeping
    // two schema variants would put a conditional in every query that touches a
    // row, to save sixteen bytes each; unused, these are inert.
    //
    // They must match the server's schema exactly — see the numbered migrations
    // under server/migrations/. Two sources of truth for one shape is a real
    // risk, so the shapes are compared directly rather than by reading both:
    //   pg_dump --schema-only, both sides, diff.
    //
    //   uuid               identity that survives crossing machines. A SERIAL
    //                      cannot: two devices offline both mint id 96 for
    //                      different books.
    //   updated_at         server-assigned in the cloud, locally the mirror of
    //                      it. Drives the sync cursor.
    //   client_updated_at  when the user made the edit. Decides last-write-wins,
    //                      and must never be overwritten by a trigger — that
    //                      conflation silently discarded every edit after the
    //                      first when the server first had it.
    //
    // Deletions are NOT a deleted_at column here, unlike on the server. The
    // server must serve tombstones to any client that pulls, for an indefinite
    // window, so it keeps the row. This client only has to remember its own
    // pending deletions until they are pushed — a much smaller requirement,
    // met by sync_tombstones below.
    //
    // The difference is worth the divergence: a deleted_at column would mean
    // adding "AND deleted_at IS NULL" to all fifty-six reads in this file, and
    // the cost of missing one is a deleted book reappearing in a single view.
    static const char *syncTables[] = {
        "books", "tags", "challenges", "favorite_quotes", "highlights", "reading_sessions"
    };

    for (const char *table : syncTables) {
        const QString t = QString::fromLatin1(table);

        // gen_random_uuid() is built into PostgreSQL 13+. On a populated table
        // the default is evaluated per row, so every existing book gets its own
        // identity rather than all sharing one.
        q.exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN IF NOT EXISTS uuid UUID NOT NULL DEFAULT gen_random_uuid()").arg(t));
        q.exec(QStringLiteral("ALTER TABLE %1 DROP CONSTRAINT IF EXISTS %1_uuid_key").arg(t));
        q.exec(QStringLiteral("ALTER TABLE %1 ADD CONSTRAINT %1_uuid_key UNIQUE (uuid)").arg(t));

        q.exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN IF NOT EXISTS updated_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT NOW()").arg(t));
        q.exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN IF NOT EXISTS client_updated_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT NOW()").arg(t));
        q.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_%1_sync ON %1(updated_at)").arg(t));
    }

    // books.updated_at predates this and was nullable with a default. Sync
    // filters on it, and a NULL row is invisible to every pull — so it would
    // simply never leave this machine, silently.
    q.exec("UPDATE books SET updated_at = COALESCE(updated_at, created_at, NOW()) WHERE updated_at IS NULL");
    q.exec("ALTER TABLE books ALTER COLUMN updated_at SET NOT NULL");

    // One-off repair for rows edited before local writes stamped the client
    // clock.
    //
    // `updated_at` moves on every write — a trigger sees to that —
    // but `client_updated_at` did not, and the push selects on the second.
    // Every edit made here since sync was switched on is therefore sitting in
    // this database, invisible to the server and to every other device, with
    // nothing anywhere reporting a problem. On this machine that was 47 books.
    //
    // Copying one to the other is safe: on this machine `updated_at` *is* when
    // the user made the edit. If the server holds something newer, the merge
    // rule rejects the row on arrival rather than losing anything. Guarded so
    // it runs exactly once, because after that the two are written together and
    // the condition can only be met by rows sync has just applied.
    {
        QSettings settings;
        if (!settings.value(QStringLiteral("sync/clientClockBackfilled"), false).toBool()) {
            const QStringList tables = { QStringLiteral("books"), QStringLiteral("tags"),
                                         QStringLiteral("challenges"), QStringLiteral("favorite_quotes"),
                                         QStringLiteral("highlights"), QStringLiteral("reading_sessions") };
            int repaired = 0;
            for (const auto &t : tables) {
                if (q.exec(QStringLiteral("UPDATE %1 SET client_updated_at = updated_at "
                                          "WHERE updated_at > client_updated_at").arg(t))) {
                    repaired += q.numRowsAffected();
                }
            }
            settings.setValue(QStringLiteral("sync/clientClockBackfilled"), true);
            if (repaired > 0)
                qInfo() << "Sync clock repaired on" << repaired << "row(s) edited before local writes stamped it";
        }
    }

    // Outbound deletions, remembered only until sync pushes them.
    //
    // Recorded unconditionally rather than only when sync is enabled: it keeps
    // this class free of any dependency on the sync configuration, and a
    // tombstone for a row the server never had is a no-op when pushed. One row
    // per deletion is not a volume worth optimising against.
    q.exec("CREATE TABLE IF NOT EXISTS sync_tombstones ("
           "  id SERIAL PRIMARY KEY,"
           "  entity VARCHAR(32) NOT NULL,"
           "  uuid UUID NOT NULL,"
           "  deleted_at TIMESTAMP WITH TIME ZONE NOT NULL DEFAULT NOW(),"
           "  UNIQUE (entity, uuid)"
           ")");

    // updated_at is maintained by a trigger rather than by each UPDATE: a query
    // that forgets the assignment does not fail, the row just stops syncing.
    q.exec("CREATE OR REPLACE FUNCTION touch_updated_at() RETURNS TRIGGER AS $$ "
           "BEGIN NEW.updated_at = NOW(); RETURN NEW; END; $$ LANGUAGE plpgsql");

    for (const char *table : syncTables) {
        const QString t = QString::fromLatin1(table);
        q.exec(QStringLiteral("DROP TRIGGER IF EXISTS %1_touch_updated_at ON %1").arg(t));
        q.exec(QStringLiteral("CREATE TRIGGER %1_touch_updated_at BEFORE UPDATE ON %1 "
                              "FOR EACH ROW EXECUTE FUNCTION touch_updated_at()").arg(t));
    }

    // The previous release added these; the tombstone table replaced them
    // before anything read them. Dropping keeps one mechanism rather than two,
    // which is what stops a later reader filtering on the wrong one.
    for (const char *table : syncTables)
        q.exec(QStringLiteral("ALTER TABLE %1 DROP COLUMN IF EXISTS deleted_at").arg(QString::fromLatin1(table)));

    qInfo() << "Database schema initialized";
    return true;
}

// ─── Book CRUD ──────────────────────────────────────────────

QVector<Book> DatabaseManager::fetchAllBooks()
{
    QVector<Book> books;
    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM books ORDER BY updated_at DESC");

    if (!q.exec()) {
        qWarning() << "fetchAllBooks error:" << q.lastError().text();
        return books;
    }

    while (q.next()) {
        Book book = Book::fromSqlRecord(q.record());
        book.tags = fetchTagsForBook(book.id);
        books.append(book);
    }
    return books;
}

std::optional<Book> DatabaseManager::fetchBookById(int id, bool *failed)
{
    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM books WHERE id = :id");
    q.bindValue(":id", id);

    const bool ran = q.exec();
    if (failed)
        *failed = !ran;
    if (!ran || !q.next()) {
        qWarning() << "fetchBookById error:" << q.lastError().text();
        return std::nullopt;
    }

    Book book = Book::fromSqlRecord(q.record());
    book.tags = fetchTagsForBook(book.id);
    return book;
}

int DatabaseManager::insertBook(const Book &book)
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
        "  :pubDate, :summary, :review, :isPriority, :readCount) "
        "RETURNING id"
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

    if (!q.exec() || !q.next()) {
        qWarning() << "insertBook error:" << q.lastError().text();
        return -1;
    }

    return q.value(0).toInt();
}

bool DatabaseManager::updateBook(const Book &book, bool *found)
{
    QSqlQuery q(m_db);
    q.prepare(
        "UPDATE books SET title = :title, author = :author, genre = :genre, "
        "  page_count = :pageCount, start_date = :startDate, end_date = :endDate, "
        "  rating = :rating, status = :status, notes = :notes, isbn = :isbn, "
        "  publisher = :publisher, publication_year = :pubYear, language = :language, "
        "  cover_image_path = :coverPath, item_type = :itemType, "
        "  is_non_fiction = :isNonFiction, audio_mode = :audioMode, "
        "  current_page = :currentPage, "
        "  series = :series, publication_date = :pubDate, "
        "  summary = :summary, review = :review, is_priority = :isPriority, "
        "  read_count = :readCount, updated_at = NOW(), client_updated_at = NOW() "
        "WHERE id = :id"
    );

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
 * Failure is logged but not fatal. Losing a tombstone means the deletion does
 * not reach the other device until something else touches that book — annoying,
 * and much better than refusing to delete a book locally because a bookkeeping
 * insert failed.
 */
void DatabaseManager::recordTombstone(const QString &entity, int id)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO sync_tombstones (entity, uuid) "
                             "SELECT :entity, uuid FROM %1 WHERE id = :id "
                             "ON CONFLICT (entity, uuid) DO NOTHING").arg(entity));
    q.bindValue(":entity", entity);
    q.bindValue(":id", id);

    if (!q.exec())
        qWarning() << "recordTombstone failed for" << entity << id << ":" << q.lastError().text();
}

bool DatabaseManager::deleteBook(int id)
{
    QSqlQuery q(m_db);
    recordTombstone(QStringLiteral("books"), id);

    q.prepare("DELETE FROM books WHERE id = :id");
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning() << "deleteBook error:" << q.lastError().text();
        return false;
    }
    return true;
}

// ─── Tags ───────────────────────────────────────────────────

QStringList DatabaseManager::fetchTagsForBook(int bookId)
{
    QStringList tags;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT t.name FROM tags t "
        "JOIN book_tags bt ON bt.tag_id = t.id "
        "WHERE bt.book_id = :bookId ORDER BY t.name"
    );
    q.bindValue(":bookId", bookId);

    if (q.exec()) {
        while (q.next())
            tags.append(q.value(0).toString());
    }
    return tags;
}

QStringList DatabaseManager::fetchAllTags()
{
    QStringList tags;
    QSqlQuery q("SELECT name FROM tags ORDER BY name", m_db);
    while (q.next())
        tags.append(q.value(0).toString());
    return tags;
}

QVariantList DatabaseManager::fetchAllTagsWithColors()
{
    QVariantList result;
    QSqlQuery q("SELECT id, name, color FROM tags ORDER BY name", m_db);
    while (q.next()) {
        QVariantMap entry;
        entry["id"]    = q.value("id").toInt();
        entry["name"]  = q.value("name").toString();
        entry["color"] = q.value("color").toString();
        result.append(entry);
    }
    return result;
}

bool DatabaseManager::addTagWithColor(const QString &name, const QString &color)
{
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO tags (name, color) VALUES (:name, :color) ON CONFLICT (name) DO NOTHING");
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
    q.prepare("UPDATE tags SET name = :name, color = :color, client_updated_at = NOW() "
              "WHERE id = :id");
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
    QSqlQuery q(m_db);
    recordTombstone(QStringLiteral("tags"), id);

    q.prepare("DELETE FROM tags WHERE id = :id");
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning() << "deleteTag error:" << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::syncTagsForBook(int bookId, const QStringList &tags)
{
    if (!m_db.transaction())
        return false;

    // Remove existing associations
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM book_tags WHERE book_id = :bookId");
    q.bindValue(":bookId", bookId);
    if (!q.exec()) {
        m_db.rollback();
        return false;
    }

    for (const QString &tagName : tags) {
        const QString trimmed = tagName.trimmed();
        if (trimmed.isEmpty())
            continue;

        // Upsert tag
        QSqlQuery upsert(m_db);
        upsert.prepare("INSERT INTO tags (name) VALUES (:name) ON CONFLICT (name) DO NOTHING");
        upsert.bindValue(":name", trimmed);
        if (!upsert.exec()) {
            m_db.rollback();
            return false;
        }

        // Get tag id
        QSqlQuery getId(m_db);
        getId.prepare("SELECT id FROM tags WHERE name = :name");
        getId.bindValue(":name", trimmed);
        if (!getId.exec() || !getId.next()) {
            m_db.rollback();
            return false;
        }
        int tagId = getId.value(0).toInt();

        // Link book <-> tag
        QSqlQuery link(m_db);
        link.prepare("INSERT INTO book_tags (book_id, tag_id) VALUES (:bookId, :tagId)");
        link.bindValue(":bookId", bookId);
        link.bindValue(":tagId", tagId);
        if (!link.exec()) {
            m_db.rollback();
            return false;
        }
    }

    return m_db.commit();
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
    QSqlQuery q(m_db);
    recordTombstone(QStringLiteral("favorite_quotes"), quoteId);

    q.prepare("DELETE FROM favorite_quotes WHERE id = :id");
    q.bindValue(":id", quoteId);

    if (!q.exec()) {
        qWarning() << "removeQuote error:" << q.lastError().text();
        return false;
    }
    return true;
}

// ─── Highlights ─────────────────────────────────────────────

QVariantList DatabaseManager::fetchHighlightsForBook(int bookId)
{
    QVariantList list;
    QSqlQuery q(m_db);
    q.prepare("SELECT id, title, page, note FROM highlights WHERE book_id = :bookId ORDER BY page, id");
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
    QSqlQuery q(m_db);
    recordTombstone(QStringLiteral("highlights"), highlightId);

    q.prepare("DELETE FROM highlights WHERE id = :id");
    q.bindValue(":id", highlightId);

    if (!q.exec()) {
        qWarning() << "removeHighlight error:" << q.lastError().text();
        return false;
    }
    return true;
}

// ─── Challenges ─────────────────────────────────────────────

bool DatabaseManager::setSeriesBooks(const QString &oldName, const QString &name, const QList<int> &bookIds)
{
    QStringList ids;
    for (int id : bookIds)
        ids.append(QString::number(id));

    // One statement, so a series is never left half changed. Only rows that
    // really change are stamped; the stamp is what sync sends.
    QSqlQuery q(m_db);
    q.prepare("UPDATE books SET "
              "  series = CASE WHEN id = ANY(CAST(:ids AS int[])) THEN CAST(:name AS text) END, "
              "  updated_at = NOW(), client_updated_at = NOW() "
              "WHERE (id = ANY(CAST(:ids AS int[])) AND series IS DISTINCT FROM CAST(:name AS text)) "
              "   OR (TRIM(series) = CAST(:old AS text) AND TRIM(series) <> '' "
              "       AND NOT id = ANY(CAST(:ids AS int[])))");
    q.bindValue(":ids", QStringLiteral("{%1}").arg(ids.join(QLatin1Char(','))));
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
              "FROM challenges ORDER BY deadline");

    if (!q.exec()) {
        qWarning() << "fetchAllChallenges error:" << q.lastError().text();
        return result;
    }

    const QDate today = QDate::currentDate();

    while (q.next()) {
        QVariantMap ch;
        const QString metric = q.value("metric").toString();
        const int target      = q.value("target_value").toInt();
        const QDate start     = q.value("created_at").toDateTime().date();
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
              "VALUES (:name, :metric, :target, :target, :deadline, :unit, :count) RETURNING id");
    q.bindValue(":name", name);
    q.bindValue(":metric", metric);
    q.bindValue(":target", targetValue);
    q.bindValue(":deadline", deadline);
    q.bindValue(":unit", periodUnit);
    q.bindValue(":count", periodCount);

    if (!q.exec() || !q.next()) {
        qWarning() << "insertChallenge error:" << q.lastError().text();
        return -1;
    }
    return q.value(0).toInt();
}

bool DatabaseManager::updateChallenge(int id, const QString &name, const QString &metric, int targetValue,
                                      const QDate &start, const QDate &deadline, bool *found)
{
    QSqlQuery q(m_db);
    // The day a challenge starts is the day in created_at. Moving either end makes
    // it an explicit range, no longer the period it was set up as.
    // client_updated_at is what makes sync pick the change up.
    q.prepare("UPDATE challenges SET name = :name, metric = :metric, "
              "  target_books = :target, target_value = :target, "
              "  period_unit = CASE WHEN deadline = :deadline AND created_at::date = :start "
              "                THEN period_unit ELSE 'custom' END, "
              "  period_count = CASE WHEN deadline = :deadline AND created_at::date = :start "
              "                 THEN period_count ELSE 0 END, "
              "  created_at = CASE WHEN created_at::date = :start THEN created_at ELSE CAST(:start AS date) END, "
              "  deadline = :deadline, client_updated_at = NOW() "
              "WHERE id = :id");
    q.bindValue(":name", name);
    q.bindValue(":metric", metric);
    q.bindValue(":target", targetValue);
    q.bindValue(":start", start);
    q.bindValue(":deadline", deadline);
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning() << "updateChallenge error:" << q.lastError().text();
        return false;
    }
    if (found)
        *found = q.numRowsAffected() == 1;
    return q.numRowsAffected() == 1;
}

bool DatabaseManager::deleteChallenge(int id)
{
    QSqlQuery q(m_db);
    recordTombstone(QStringLiteral("challenges"), id);

    q.prepare("DELETE FROM challenges WHERE id = :id");
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning() << "deleteChallenge error:" << q.lastError().text();
        return false;
    }
    return true;
}

QVariantList DatabaseManager::fetchBooksForChallenge(int challengeId)
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare("SELECT created_at, deadline FROM challenges WHERE id = :id");
    q.bindValue(":id", challengeId);

    if (!q.exec() || !q.next())
        return result;

    QDate start = q.value("created_at").toDateTime().date();
    QDate deadline = q.value("deadline").toDate();

    QSqlQuery booksQ(m_db);
    booksQ.prepare(
        "SELECT id, title, author, end_date, cover_image_path FROM books "
        "WHERE status = 'read' AND end_date IS NOT NULL "
        "AND end_date >= :start AND end_date <= :deadline "
        "ORDER BY end_date"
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
    q.prepare(
        "INSERT INTO reading_sessions (book_id, session_date, page_start, page_end, source) "
        "VALUES (:bookId, CURRENT_DATE, :pageStart, :pageEnd, :source) "
        "ON CONFLICT (book_id, session_date, source) DO UPDATE SET "
        "  page_start = LEAST(reading_sessions.page_start, EXCLUDED.page_start), "
        "  page_end = GREATEST(reading_sessions.page_end, EXCLUDED.page_end), "
        "  client_updated_at = NOW()"
    );
    q.bindValue(":bookId",    bookId);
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
    QSqlQuery q(m_db);
    recordTombstone(QStringLiteral("reading_sessions"), sessionId);

    q.prepare("DELETE FROM reading_sessions WHERE id = :id");
    q.bindValue(":id", sessionId);

    if (!q.exec()) {
        qWarning() << "deleteSession error:" << q.lastError().text();
        return false;
    }
    return true;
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
    QSqlQuery sel(m_db);
    sel.prepare("SELECT page_start FROM reading_sessions WHERE id = :id");
    sel.bindValue(":id", sessionId);
    if (!sel.exec() || !sel.next()) {
        qWarning() << "updateSession: session not found" << sessionId;
        return false;
    }
    const int pageStart = sel.value(0).toInt();

    QSqlQuery q(m_db);
    q.prepare(
        "UPDATE reading_sessions SET session_date = :date, page_end = :pageEnd, "
        "       client_updated_at = NOW() "
        "WHERE id = :id"
    );
    q.bindValue(":date",    newDate);
    q.bindValue(":pageEnd", pageStart + newPages);
    q.bindValue(":id",      sessionId);

    if (!q.exec()) {
        qWarning() << "updateSession error:" << q.lastError().text();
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
        "  AND (:year = 0 OR EXTRACT(YEAR FROM s.session_date) = :year) "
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
            "  AND EXTRACT(YEAR FROM s.session_date) = :year "
            "  AND (COALESCE(:audio, '') = '' OR COALESCE(b.audio_mode, 'none') = :audio) "
            "GROUP BY s.session_date ORDER BY s.session_date"
        );
        q.bindValue(":year", year);
    } else {
        q.prepare(
            "SELECT s.session_date, SUM(s.page_end - s.page_start) AS pages "
            "FROM reading_sessions s JOIN books b ON b.id = s.book_id "
            "WHERE s.source = 'manual' "
            "  AND s.session_date >= CURRENT_DATE - :days::integer "
            "  AND (COALESCE(:audio, '') = '' OR COALESCE(b.audio_mode, 'none') = :audio) "
            "GROUP BY s.session_date ORDER BY s.session_date"
        );
        q.bindValue(":days", lastNDays);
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
        "SELECT EXTRACT(DOW FROM s.session_date) AS dow, SUM(s.page_end - s.page_start) AS pages "
        "FROM reading_sessions s JOIN books b ON b.id = s.book_id "
        "WHERE s.source = 'manual' "
        "  AND (:year = 0 OR EXTRACT(YEAR FROM s.session_date) = :year) "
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
        "WHERE (:year = 0 OR EXTRACT(YEAR FROM s.session_date) = :year) "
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
        "ORDER BY b.title"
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
        "  AND (:year = 0 OR EXTRACT(YEAR FROM s.session_date) = :year) "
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
        "  AND (:year = 0 OR EXTRACT(YEAR FROM s.session_date) = :year) "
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
    QSqlQuery q(m_db);
    // Order matters for foreign keys
    bool ok = true;
    ok = q.exec("DELETE FROM favorite_quotes") && ok;
    ok = q.exec("DELETE FROM highlights") && ok;
    ok = q.exec("DELETE FROM reading_sessions") && ok;
    ok = q.exec("DELETE FROM book_tags") && ok;
    ok = q.exec("DELETE FROM challenges") && ok;
    ok = q.exec("DELETE FROM books") && ok;
    ok = q.exec("DELETE FROM tags") && ok;
    // Reset is local-only: queuing a tombstone per row would push a wipe to the
    // server, which is not what "reset this computer" asks for.
    ok = q.exec("DELETE FROM sync_tombstones") && ok;

    if (!ok)
        qWarning() << "resetAllData error:" << q.lastError().text();

    return ok;
}

// ─── Statistics ─────────────────────────────────────────────

int DatabaseManager::totalBooksRead(int year)
{
    QSqlQuery q(m_db);
    if (year > 0) {
        q.prepare("SELECT COUNT(*) FROM books WHERE status = 'read'"
                  " AND EXTRACT(YEAR FROM end_date) = :year");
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
                  " AND EXTRACT(YEAR FROM end_date) = :year");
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
                  " AND EXTRACT(YEAR FROM COALESCE(end_date, start_date)) = :year");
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
                  "AND EXTRACT(YEAR FROM end_date) = :year "
                  "GROUP BY genre ORDER BY count DESC");
        q.bindValue(":year", year);
        q.exec();
    } else {
        q.exec("SELECT genre, COUNT(*) as count FROM books "
               "WHERE status = 'read' AND genre IS NOT NULL AND genre != '' "
               "GROUP BY genre ORDER BY count DESC");
    }

    while (q.next()) {
        QVariantMap entry;
        entry["genre"] = q.value("genre").toString();
        entry["count"] = q.value("count").toInt();
        result.append(entry);
    }
    return result;
}

QVariantList DatabaseManager::booksPerMonth()
{
    QVariantList result;
    QSqlQuery q(
        "SELECT TO_CHAR(end_date, 'YYYY-MM') as month, COUNT(*) as count "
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
                  " WHERE EXTRACT(YEAR FROM COALESCE(end_date, start_date)) = :year");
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
                  " AND EXTRACT(YEAR FROM COALESCE(end_date, start_date)) = :year");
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
        "  AND (:allYears OR EXTRACT(YEAR FROM end_date) = :year) "
        "GROUP BY author HAVING COUNT(*) >= 2 "
        "ORDER BY count DESC, avg_rating DESC, author LIMIT 6"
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
    return result;
}

// Every rating from 6 down to 1, including those never given; empty when nothing
// has been rated.
QVariantList DatabaseManager::ratingDistribution(int year)
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT r.rating, COUNT(b.id) AS count "
        "FROM generate_series(1, 6) AS r(rating) "
        "LEFT JOIN books b ON b.rating = r.rating AND b.status = 'read' "
        "  AND (:allYears OR EXTRACT(YEAR FROM b.end_date) = :year) "
        "GROUP BY r.rating ORDER BY r.rating DESC"
    );
    q.bindValue(":allYears", year <= 0);
    q.bindValue(":year", year);

    if (!q.exec()) {
        qWarning() << "ratingDistribution error:" << q.lastError().text();
        return result;
    }
    int rated = 0;
    while (q.next()) {
        QVariantMap entry;
        entry["rating"] = q.value("rating").toInt();
        entry["count"]  = q.value("count").toInt();
        rated += entry["count"].toInt();
        result.append(entry);
    }
    return rated > 0 ? result : QVariantList();
}

QVariantList DatabaseManager::booksPerYear()
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT "
        "  EXTRACT(YEAR FROM end_date)::INT AS year, "
        "  COUNT(*) AS count, "
        "  COALESCE(SUM(page_count), 0) AS total_pages, "
        "  COALESCE(AVG(page_count), 0)::INT AS avg_pages, "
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

QVariantList DatabaseManager::booksPerMonthForYear(int year)
{
    QVariantList result;
    QSqlQuery q(m_db);
    q.prepare(
        "SELECT m.month_num, COALESCE(b.count, 0) AS count "
        "FROM generate_series(1, 12) AS m(month_num) "
        "LEFT JOIN ("
        "  SELECT EXTRACT(MONTH FROM end_date)::INT AS month_num, COUNT(*) AS count "
        "  FROM books "
        "  WHERE status = 'read' AND end_date IS NOT NULL "
        "    AND EXTRACT(YEAR FROM end_date) = :year "
        "  GROUP BY month_num"
        ") b ON m.month_num = b.month_num "
        "ORDER BY m.month_num"
    );
    q.bindValue(":year", year);

    if (!q.exec()) {
        qWarning() << "booksPerMonthForYear error:" << q.lastError().text();
        // Return 12 zero entries as fallback
        for (int i = 1; i <= 12; ++i) {
            QVariantMap entry;
            entry["month"] = i;
            entry["count"] = 0;
            result.append(entry);
        }
        return result;
    }

    while (q.next()) {
        QVariantMap entry;
        entry["month"] = q.value("month_num").toInt();
        entry["count"] = q.value("count").toInt();
        result.append(entry);
    }

    // Ensure exactly 12 entries
    if (result.size() < 12) {
        result.clear();
        for (int i = 1; i <= 12; ++i) {
            QVariantMap entry;
            entry["month"] = i;
            entry["count"] = 0;
            result.append(entry);
        }
    }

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
                  " WHERE EXTRACT(YEAR FROM COALESCE(end_date, start_date)) = :year"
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
        "  SELECT EXTRACT(YEAR FROM start_date)::INT AS y FROM books WHERE start_date IS NOT NULL "
        "  UNION "
        "  SELECT EXTRACT(YEAR FROM end_date)::INT AS y FROM books WHERE end_date IS NOT NULL"
        ") sub ORDER BY y DESC"
    );

    if (q.exec()) {
        while (q.next())
            result.append(q.value(0).toInt());
    }
    return result;
}
