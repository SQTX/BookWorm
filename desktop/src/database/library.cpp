#include "library.h"
#include "../constants.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QtEndian>

#include <optional>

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
    // As far as the server's column goes: one row beyond it stops every sync.
    "  publication_year INTEGER CHECK (publication_year BETWEEN -32768 AND 32767),"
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

// user_version as the header of the file has it, without SQLite touching
// anything. 0 for a file that is not there or not a database: opening tells.
int versionInHeader(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    const QByteArray header = file.read(64);
    if (header.size() < 64 || !header.startsWith("SQLite format 3"))
        return 0;
    return qFromBigEndian<qint32>(header.constData() + 60);
}

// What a WAL holds is newer than the header, and reading it through the file
// itself would already change it. So it is read from a copy of the two.
std::optional<int> versionThroughWal(const QString &path)
{
    QTemporaryDir temp;
    const QString copy = temp.filePath(QStringLiteral("library.sqlite"));
    if (!temp.isValid() || !QFile::copy(path, copy)
        || !QFile::copy(path + QStringLiteral("-wal"), copy + QStringLiteral("-wal")))
        return std::nullopt;
    for (const QString &file : { copy, copy + QStringLiteral("-wal") })
        QFile::setPermissions(file, QFile::ReadOwner | QFile::WriteOwner);

    std::optional<int> version;
    const QString name = QUuid::createUuid().toString();
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(copy);
        if (db.open()) {
            QSqlQuery q(db);
            if (q.exec(QStringLiteral("PRAGMA user_version")) && q.next())
                version = q.value(0).toInt();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return version;
}

// Why a file of this version is not to be opened; empty when it is.
QString refusalFor(int version)
{
    if (version > SCHEMA_VERSION)
        return QStringLiteral("The library was written by a newer version of BookWorm");
    if (version < 0)
        return QStringLiteral("The library has a version number that means nothing: %1").arg(version);
    return QString();
}

OpenResult resultFor(int version)
{
    return version > SCHEMA_VERSION ? OpenResult::TooNew : OpenResult::Failed;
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

    // Looked at before SQLite opens the file, which alone can change it.
    const QString real = QFileInfo(path).exists() ? QFileInfo(path).canonicalFilePath() : path;
    int found = versionInHeader(real);
    if (found <= SCHEMA_VERSION && QFileInfo(real + QStringLiteral("-wal")).size() > 0) {
        const std::optional<int> version = versionThroughWal(real);
        if (!version)
            return refuse(db, error, QStringLiteral("Cannot read the version of %1").arg(path));
        found = *version;
    }
    if (!refusalFor(found).isEmpty())
        return refuse(db, error, refusalFor(found), resultFor(found));

    db.setDatabaseName(real);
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
        const auto readVersion = [&q, &run, &failure, &refusal]() {
            int version = 0;
            if (run(QStringLiteral("PRAGMA user_version")) && q.next())
                version = q.value(0).toInt();
            q.finish();
            if (failure.isEmpty() && !refusalFor(version).isEmpty()) {
                failure = refusalFor(version);
                refusal = resultFor(version);
            }
            return version;
        };

        int version = readVersion();
        // The library is one file, also when another tool has switched it to WAL.
        if (failure.isEmpty() && run(QStringLiteral("PRAGMA journal_mode = DELETE"))
            && q.next() && q.value(0).toString() == QStringLiteral("delete")) {
            // Apple's SQLite leaves the WAL index behind. The change needs the
            // file to itself, so nothing can be using it now.
            QFile::remove(real + QStringLiteral("-shm"));
        }
        q.finish();
        if (failure.isEmpty())
            run(QStringLiteral("PRAGMA foreign_keys = ON"));

        const QList<QStringList> steps = schemaSteps();
        while (failure.isEmpty() && version < steps.size()) {
            // The write lock first, then the version again: another start may
            // have done this step while we waited.
            if (!run(QStringLiteral("BEGIN IMMEDIATE")))
                break;
            version = readVersion();
            if (failure.isEmpty() && version < steps.size()) {
                for (const QString &sql : steps.at(version)) {
                    if (!run(sql))
                        break;
                }
                if (failure.isEmpty())
                    run(QStringLiteral("PRAGMA user_version = %1").arg(++version));
            }
            q.finish();
            if (failure.isEmpty())
                run(QStringLiteral("COMMIT"));
            if (!failure.isEmpty())
                q.exec(QStringLiteral("ROLLBACK"));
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
