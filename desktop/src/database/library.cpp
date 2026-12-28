#include "library.h"
#include "../constants.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

namespace BookWorm::Library {

#define BOOKWORM_NOW "strftime('%Y-%m-%dT%H:%M:%fZ','now')"

const char *const NOW_SQL = BOOKWORM_NOW;

const QStringList TABLES = {
    QStringLiteral("books"),
    QStringLiteral("tags"),
    QStringLiteral("book_tags"),
    QStringLiteral("favorite_quotes"),
    QStringLiteral("challenges"),
    QStringLiteral("highlights"),
    QStringLiteral("reading_sessions"),
    QStringLiteral("book_loans"),
    QStringLiteral("achievements_unlocked"),
    QStringLiteral("sync_tombstones")
};

namespace {

// The column types are SQLite's to store loosely, and DumpImporter's to read:
// it converts a value by the type declared here (BOOLEAN, DATE, TIMESTAMP).
#define NOW_DEFAULT "DEFAULT (" BOOKWORM_NOW ")"

// A version 4 UUID, as gen_random_uuid() made them.
#define UUID_COLUMN \
    "uuid TEXT NOT NULL UNIQUE DEFAULT (lower(hex(randomblob(4)) || '-' || hex(randomblob(2)) " \
    "|| '-4' || substr(hex(randomblob(2)), 2) || '-' || substr('89ab', 1 + (random() & 3), 1) " \
    "|| substr(hex(randomblob(2)), 2) || '-' || hex(randomblob(6))))"

#define SYNC_TIMES \
    "updated_at TIMESTAMP NOT NULL " NOW_DEFAULT ", " \
    "client_updated_at TIMESTAMP NOT NULL " NOW_DEFAULT

#define BOOK_ID "book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE"

// SQLite ignores the number in VARCHAR(n), so the limits are checks.
const char *const VERSION_1[] = {
    "CREATE TABLE books ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  title TEXT NOT NULL CHECK (length(title) <= 512),"
    "  author TEXT NOT NULL CHECK (length(author) <= 512),"
    "  genre TEXT CHECK (length(genre) <= 128),"
    "  page_count INTEGER DEFAULT 0,"
    "  start_date DATE,"
    "  end_date DATE,"
    "  rating INTEGER CHECK (rating >= 1 AND rating <= 6),"
    "  status TEXT NOT NULL DEFAULT 'planned'"
    "    CHECK (status IN ('reading', 'read', 'planned', 'abandoned')),"
    "  notes TEXT,"
    "  isbn TEXT CHECK (length(isbn) <= 20),"
    "  publisher TEXT CHECK (length(publisher) <= 256),"
    "  publication_year INTEGER,"
    "  language TEXT DEFAULT 'English' CHECK (length(language) <= 64),"
    "  cover_image_path TEXT CHECK (length(cover_image_path) <= 1024),"
    "  created_at TIMESTAMP " NOW_DEFAULT ","
    "  item_type TEXT DEFAULT 'book' CHECK (length(item_type) <= 32),"
    "  is_non_fiction BOOLEAN DEFAULT 0 CHECK (is_non_fiction IN (0, 1)),"
    "  current_page INTEGER DEFAULT 0,"
    "  series TEXT CHECK (length(series) <= 256),"
    "  publication_date DATE,"
    "  summary TEXT,"
    "  review TEXT,"
    "  audio_mode TEXT DEFAULT 'none' CHECK (length(audio_mode) <= 32),"
    "  is_priority BOOLEAN DEFAULT 0 CHECK (is_priority IN (0, 1)),"
    "  read_count INTEGER NOT NULL DEFAULT 0,"
    "  cover_hash TEXT CHECK (length(cover_hash) <= 64),"
    "  " UUID_COLUMN ","
    "  " SYNC_TIMES
    ")",

    "CREATE TABLE tags ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  name TEXT NOT NULL UNIQUE CHECK (length(name) <= 128),"
    "  color TEXT DEFAULT '#808080' CHECK (length(color) <= 9),"
    "  " UUID_COLUMN ","
    "  " SYNC_TIMES
    ")",

    "CREATE TABLE book_tags ("
    "  " BOOK_ID ","
    "  tag_id INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,"
    "  PRIMARY KEY (book_id, tag_id)"
    ")",

    "CREATE TABLE favorite_quotes ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  " BOOK_ID ","
    "  quote TEXT NOT NULL,"
    "  page INTEGER,"
    "  " UUID_COLUMN ","
    "  " SYNC_TIMES
    ")",

    "CREATE TABLE challenges ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  name TEXT NOT NULL CHECK (length(name) <= 256),"
    "  target_books INTEGER NOT NULL DEFAULT 1,"
    "  deadline DATE NOT NULL,"
    "  created_at TIMESTAMP " NOW_DEFAULT ","
    "  metric TEXT NOT NULL DEFAULT 'books' CHECK (length(metric) <= 24),"
    "  target_value INTEGER NOT NULL DEFAULT 1,"
    "  period_unit TEXT DEFAULT 'custom' CHECK (length(period_unit) <= 12),"
    "  period_count INTEGER DEFAULT 0,"
    "  " UUID_COLUMN ","
    "  " SYNC_TIMES
    ")",

    "CREATE TABLE highlights ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  " BOOK_ID ","
    "  title TEXT NOT NULL CHECK (length(title) <= 256),"
    "  page INTEGER,"
    "  note TEXT,"
    "  created_at TIMESTAMP " NOW_DEFAULT ","
    "  " UUID_COLUMN ","
    "  " SYNC_TIMES
    ")",

    "CREATE TABLE reading_sessions ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  " BOOK_ID ","
    "  session_date DATE NOT NULL,"
    "  page_start INTEGER NOT NULL,"
    "  page_end INTEGER NOT NULL,"
    "  source TEXT NOT NULL DEFAULT 'manual' CHECK (length(source) <= 16),"
    "  created_at TIMESTAMP " NOW_DEFAULT ","
    "  " UUID_COLUMN ","
    "  " SYNC_TIMES ","
    "  UNIQUE (book_id, session_date, source)"
    ")",

    // loaned_on has no default: today is the application's to say, not SQL's.
    "CREATE TABLE book_loans ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  " BOOK_ID ","
    "  direction TEXT NOT NULL CHECK (direction IN ('lent', 'borrowed')),"
    "  counterparty TEXT NOT NULL CHECK (length(counterparty) <= 256),"
    "  loaned_on DATE NOT NULL,"
    "  returned_on DATE,"
    "  note TEXT,"
    "  created_at TIMESTAMP NOT NULL " NOW_DEFAULT
    ")",

    "CREATE TABLE achievements_unlocked ("
    "  key TEXT NOT NULL PRIMARY KEY CHECK (length(key) <= 64),"
    "  unlocked_at TIMESTAMP NOT NULL " NOW_DEFAULT ","
    "  shown_at TIMESTAMP"
    ")",

    "CREATE TABLE sync_tombstones ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  entity TEXT NOT NULL CHECK (length(entity) <= 32),"
    "  uuid TEXT NOT NULL,"
    "  deleted_at TIMESTAMP NOT NULL " NOW_DEFAULT ","
    "  UNIQUE (entity, uuid)"
    ")",

    // About this file rather than in the library, so not one of TABLES:
    // a restore leaves it alone.
    "CREATE TABLE library_info (key TEXT NOT NULL PRIMARY KEY, value TEXT)",

    "CREATE INDEX idx_books_status ON books(status)",
    "CREATE INDEX idx_books_genre ON books(genre)",
    "CREATE INDEX idx_books_end_date ON books(end_date)",
    "CREATE INDEX idx_book_tags_book_id ON book_tags(book_id)",
    "CREATE INDEX idx_favorite_quotes_book_id ON favorite_quotes(book_id)",
    "CREATE INDEX idx_challenges_deadline ON challenges(deadline)",
    "CREATE INDEX idx_highlights_book_id ON highlights(book_id)",
    "CREATE INDEX idx_reading_sessions_book_id ON reading_sessions(book_id)",
    "CREATE INDEX idx_reading_sessions_date ON reading_sessions(session_date)",
    "CREATE UNIQUE INDEX idx_book_loans_open ON book_loans (book_id) WHERE returned_on IS NULL",
    "CREATE INDEX idx_book_loans_book ON book_loans (book_id)"
};

// The tables sync reads: indexed by updated_at, which a trigger maintains.
const char *const SYNC_TABLES[] = {
    "books", "tags", "challenges", "favorite_quotes", "highlights", "reading_sessions"
};

QStringList version1()
{
    QStringList statements;
    for (const char *sql : VERSION_1)
        statements << QString::fromLatin1(sql);
    for (const char *table : SYNC_TABLES) {
        const QString t = QString::fromLatin1(table);
        statements << QStringLiteral("CREATE INDEX idx_%1_sync ON %1(updated_at)").arg(t);
        // A forgotten assignment would not fail, the row would just stop
        // syncing. One that sets updated_at itself is left as it is.
        // Joined rather than formatted: the time format has its own % signs.
        statements << QStringLiteral("CREATE TRIGGER ") + t + QStringLiteral("_touch_updated_at "
                          "AFTER UPDATE ON ") + t
                          + QStringLiteral(" WHEN NEW.updated_at IS OLD.updated_at BEGIN UPDATE ") + t
                          + QStringLiteral(" SET updated_at = " BOOKWORM_NOW
                                           " WHERE rowid = NEW.rowid; END");
    }
    return statements;
}

// Step n takes a file from version n - 1 to n.
QList<QStringList> schemaSteps()
{
    return { version1() };
}

OpenResult refuse(QSqlDatabase &db, QString *error, const QString &why,
                  OpenResult result = OpenResult::Failed)
{
    if (error)
        *error = why;
    db.close();
    return result;
}

} // namespace

QString filePath()
{
    // The application data directory already carries the BOOKWORM_PROFILE name.
    return Config::envOr("BOOKWORM_DB_FILE",
                         QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                             + QStringLiteral("/library.sqlite"));
}

OpenResult open(QSqlDatabase &db, const QString &path, QString *error)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return refuse(db, error, QStringLiteral("Cannot create the folder for %1").arg(path));

    db.setDatabaseName(path);
    if (!db.open())
        return refuse(db, error, db.lastError().databaseText());

    QString failure;
    OpenResult refusal = OpenResult::Failed;
    {
        // The queries are gone before the connection is closed.
        QSqlQuery q(db);
        const auto run = [&q, &failure](const QString &sql) {
            if (q.exec(sql))
                return true;
            failure = q.lastError().databaseText();
            return false;
        };

        // Read before anything is written: a newer file must stay as it is.
        int version = 0;
        if (run(QStringLiteral("PRAGMA user_version")) && q.next())
            version = q.value(0).toInt();
        q.finish();

        if (failure.isEmpty() && version > SCHEMA_VERSION) {
            failure = QStringLiteral("The library was written by a newer version of BookWorm");
            refusal = OpenResult::TooNew;
        } else if (failure.isEmpty() && run(QStringLiteral("PRAGMA foreign_keys = ON"))) {
            const QList<QStringList> steps = schemaSteps();
            for (int step = version; failure.isEmpty() && step < steps.size(); ++step) {
                if (!db.transaction()) {
                    failure = db.lastError().databaseText();
                    break;
                }
                bool done = true;
                for (const QString &sql : steps.at(step))
                    done = done && run(sql);
                done = done && run(QStringLiteral("PRAGMA user_version = %1").arg(step + 1));
                q.finish();
                if (done && !db.commit()) {
                    failure = db.lastError().databaseText();
                    done = false;
                }
                if (!done)
                    db.rollback();
            }
        }
    }

    if (!failure.isEmpty())
        return refuse(db, error, failure, refusal);
    return OpenResult::Ok;
}

QString instant(const QDateTime &when)
{
    return when.toUTC().toString(Qt::ISODateWithMs);
}

} // namespace BookWorm::Library
