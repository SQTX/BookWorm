#include <QtTest>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QUuid>

#include <memory>

#include "backup/dumpimporter.h"
#include "constants.h"
#include "database/library.h"

namespace Library = BookWorm::Library;

namespace {

// A connection of its own, gone with the object.
struct Connection {
    const QString name = QUuid::createUuid().toString();
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);

    ~Connection()
    {
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
    }
};

bool run(QSqlDatabase &db, const QString &sql, const QVariantList &values = {})
{
    QSqlQuery q(db);
    if (!q.prepare(sql))
        return false;
    for (const QVariant &v : values)
        q.addBindValue(v);
    return q.exec();
}

QVariant value(QSqlDatabase &db, const QString &sql)
{
    QSqlQuery q(db);
    if (!q.exec(sql))
        qFatal("%s: %s", qPrintable(q.lastError().text()), qPrintable(sql));
    return q.next() ? q.value(0) : QVariant();
}

int count(QSqlDatabase &db, const QString &table)
{
    return value(db, QStringLiteral("SELECT COUNT(*) FROM %1").arg(table)).toInt();
}

int rowsEverywhere(QSqlDatabase &db)
{
    int rows = 0;
    for (const QString &table : Library::TABLES)
        rows += count(db, table);
    return rows;
}

QByteArray contents(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("cannot read %s", qPrintable(path));
    return file.readAll();
}

// The library file and whatever SQLite keeps beside it, by name.
QMap<QString, QByteArray> filesBeside(const QString &path)
{
    const QFileInfo info(path);
    QMap<QString, QByteArray> files;
    const QStringList names = info.dir().entryList({ info.fileName() + '*' }, QDir::Files | QDir::Hidden);
    for (const QString &name : names)
        files.insert(name, contents(info.dir().filePath(name)));
    return files;
}

// One COPY block as pg_dump writes it. Columns by spaces, values by '|'.
QByteArray block(const char *table, const char *columns, const QList<QByteArray> &rows)
{
    QByteArray text = QByteArray("COPY public.") + table + " ("
        + QByteArray(columns).split(' ').join(", ") + ") FROM stdin;\n";
    for (QByteArray row : rows)
        text += row.replace('|', '\t') + '\n';
    return text + "\\.\n\n\n";
}

const QByteArray TRAILER = "--\n-- PostgreSQL database dump complete\n--\n";

const char *BOOK_COLUMNS = "id title author status updated_at";
const QByteArray BOOK_ROW = "1|Solaris|Stanislaw Lem|planned|2024-03-10 00:30:00+01";

QByteArray oneBook()
{
    return block("books", BOOK_COLUMNS, { BOOK_ROW });
}

} // namespace

class TestLibrary : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    int m_files = 0;

    QString freshPath(const char *suffix = "sqlite")
    {
        return m_dir.filePath(QStringLiteral("%1.%2").arg(++m_files).arg(QLatin1String(suffix)));
    }

    QString written(const QByteArray &text)
    {
        const QString path = freshPath("sql");
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size())
            qFatal("cannot write %s", qPrintable(path));
        return path;
    }

    void openNew(Connection &c)
    {
        QString error;
        QCOMPARE(Library::open(c.db, freshPath(), &error), Library::OpenResult::Ok);
        QCOMPARE(error, QString());
    }

    void load(Connection &c, const QString &path)
    {
        openNew(c);
        QString error;
        QVERIFY2(DumpImporter::import(path, c.db, &error), qPrintable(error));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QStandardPaths::setTestModeEnabled(true);
    }

    void the_path_can_be_named_and_follows_the_profile()
    {
        qputenv("BOOKWORM_DB_FILE", "/somewhere/else.sqlite");
        QCOMPARE(Library::filePath(), QStringLiteral("/somewhere/else.sqlite"));
        qunsetenv("BOOKWORM_DB_FILE");

        qputenv("BOOKWORM_PROFILE", "Check");
        QCoreApplication::setApplicationName(BookWorm::Config::appName());
        QVERIFY2(Library::filePath().endsWith(QStringLiteral("/BookWorm-Check/library.sqlite")),
                 qPrintable(Library::filePath()));
        qunsetenv("BOOKWORM_PROFILE");
    }

    void an_instant_is_stored_in_utc_with_milliseconds()
    {
        const QDateTime when(QDate(2024, 3, 10), QTime(0, 30), QTimeZone::fromSecondsAheadOfUtc(3600));
        QCOMPARE(Library::instant(when), QStringLiteral("2024-03-09T23:30:00.000Z"));
    }

    void opens_twice()
    {
        const QString path = m_dir.filePath(QStringLiteral("new/folder/library.sqlite"));
        {
            Connection c;
            QCOMPARE(Library::open(c.db, path), Library::OpenResult::Ok);
            QCOMPARE(value(c.db, "PRAGMA user_version").toInt(), 1);
            QCOMPARE(value(c.db, "PRAGMA foreign_keys").toInt(), 1);
            const QStringList tables = c.db.tables();
            for (const QString &table : Library::TABLES)
                QVERIFY2(tables.contains(table), qPrintable(table));
            QVERIFY(tables.contains(QStringLiteral("library_info")));
            QVERIFY(!Library::TABLES.contains(QStringLiteral("library_info")));
        }
        const QByteArray before = contents(path);
        Connection c;
        QCOMPARE(Library::open(c.db, path), Library::OpenResult::Ok);
        QCOMPARE(value(c.db, "PRAGMA foreign_keys").toInt(), 1);
        c.db.close();
        QCOMPARE(contents(path), before);
    }

    // A WAL file as a program that died leaves it: the last change only in -wal.
    // `before` is run in journal mode WAL and checkpointed, `pending` is not.
    QString leftInWal(const QString &from, const QStringList &before, const QStringList &pending)
    {
        const QString copy = freshPath();
        Connection c;
        c.db.setDatabaseName(from);
        if (!c.db.open())
            qFatal("cannot open %s", qPrintable(from));
        for (const QString &sql : QStringList{ "PRAGMA journal_mode = WAL" } + before
                 + QStringList{ "PRAGMA wal_checkpoint(TRUNCATE)", "PRAGMA wal_autocheckpoint = 0" }
                 + pending) {
            if (!run(c.db, sql))
                qFatal("failed: %s", qPrintable(sql));
        }
        if (!QFile::copy(from, copy)
            || (!pending.isEmpty() && !QFile::copy(from + "-wal", copy + "-wal")))
            qFatal("cannot copy %s", qPrintable(from));
        return copy;
    }

    void a_newer_wal_file_is_not_touched_data()
    {
        QTest::addColumn<QStringList>("before");
        QTest::addColumn<QStringList>("pending");
        QTest::addColumn<int>("files");
        QTest::newRow("closed cleanly")
            << QStringList{ "CREATE TABLE later (x)", "PRAGMA user_version = 99" }
            << QStringList() << 1;
        QTest::newRow("newer only in the wal")
            << QStringList{ "CREATE TABLE later (x)", "PRAGMA user_version = 1" }
            << QStringList{ "PRAGMA user_version = 99" } << 2;
        QTest::newRow("newer in both")
            << QStringList{ "CREATE TABLE later (x)", "PRAGMA user_version = 99" }
            << QStringList{ "INSERT INTO later VALUES (1)" } << 2;
    }

    void a_newer_wal_file_is_not_touched()
    {
        QFETCH(QStringList, before);
        QFETCH(QStringList, pending);
        QFETCH(int, files);
        const QString path = leftInWal(freshPath(), before, pending);
        const QMap<QString, QByteArray> left = filesBeside(path);
        QCOMPARE(left.size(), files);

        Connection c;
        QString error;
        QCOMPARE(Library::open(c.db, path, &error), Library::OpenResult::TooNew);
        QVERIFY(!error.isEmpty());
        QVERIFY(!c.db.isOpen());
        QCOMPARE(filesBeside(path).keys(), left.keys());
        QCOMPARE(filesBeside(path), left);
    }

    void a_wal_file_is_accepted_and_becomes_one_file()
    {
        const QString made = freshPath();
        {
            Connection c;
            QCOMPARE(Library::open(c.db, made), Library::OpenResult::Ok);
        }
        const QString path = leftInWal(made, {}, { "INSERT INTO tags (name) VALUES ('kept')" });
        QCOMPARE(filesBeside(path).size(), 2);
        {
            Connection c;
            QString error;
            QCOMPARE(Library::open(c.db, path, &error), Library::OpenResult::Ok);
            QCOMPARE(value(c.db, "SELECT name FROM tags").toString(), QStringLiteral("kept"));
            QCOMPARE(value(c.db, "PRAGMA journal_mode").toString(), QStringLiteral("delete"));
        }
        QCOMPARE(filesBeside(path).keys(), QStringList{ QFileInfo(path).fileName() });
    }

    void a_negative_version_is_refused()
    {
        const QString path = freshPath();
        {
            Connection c;
            c.db.setDatabaseName(path);
            QVERIFY(c.db.open());
            QVERIFY(run(c.db, "PRAGMA user_version = -1"));
        }
        const QByteArray before = contents(path);
        Connection c;
        QString error;
        QCOMPARE(Library::open(c.db, path, &error), Library::OpenResult::Failed);
        QVERIFY2(error.contains("version"), qPrintable(error));
        QCOMPARE(contents(path), before);
    }

    void two_first_starts_at_once_both_succeed()
    {
        for (int round = 0; round < 40; ++round) {
            const QString path = freshPath();
            QAtomicInt waiting = 2;
            QString errors[2];
            std::unique_ptr<QThread> threads[2];
            for (int i = 0; i < 2; ++i) {
                threads[i].reset(QThread::create([&, i] {
                    Connection c;
                    waiting.deref();
                    while (waiting.loadAcquire() > 0) {}
                    if (Library::open(c.db, path, &errors[i]) != Library::OpenResult::Ok
                        && errors[i].isEmpty())
                        errors[i] = QStringLiteral("not opened");
                }));
                threads[i]->start();
            }
            for (auto &thread : threads)
                QVERIFY(thread->wait());
            QCOMPARE(errors[0], QString());
            QCOMPARE(errors[1], QString());
        }
    }

    void a_schema_step_that_fails_leaves_nothing()
    {
        // A table in the way, met after others have been created.
        const QString path = freshPath();
        {
            Connection c;
            c.db.setDatabaseName(path);
            QVERIFY(c.db.open());
            QVERIFY(run(c.db, "CREATE TABLE highlights (x)"));
        }
        {
            Connection c;
            QCOMPARE(Library::open(c.db, path), Library::OpenResult::Failed);
        }
        Connection c;
        c.db.setDatabaseName(path);
        QVERIFY(c.db.open());
        QCOMPARE(c.db.tables(), QStringList{ "highlights" });
        QCOMPARE(value(c.db, "PRAGMA user_version").toInt(), 0);
    }

    void a_newer_file_is_refused()
    {
        const QString path = freshPath();
        {
            Connection c;
            c.db.setDatabaseName(path);
            QVERIFY(c.db.open());
            QVERIFY(run(c.db, "CREATE TABLE later (x)"));
            QVERIFY(run(c.db, "PRAGMA user_version = 99"));
        }
        const QByteArray before = contents(path);
        Connection c;
        QString error;
        QCOMPARE(Library::open(c.db, path, &error), Library::OpenResult::TooNew);
        QVERIFY(!error.isEmpty());
        QVERIFY(!c.db.isOpen());
        QCOMPARE(contents(path), before);
    }

    void a_file_that_is_no_database_is_not_opened()
    {
        const QString path = written(QByteArray(4096, 'x'));
        Connection c;
        QString error;
        QCOMPARE(Library::open(c.db, path, &error), Library::OpenResult::Failed);
        QVERIFY(!error.isEmpty());
        QCOMPARE(contents(path), QByteArray(4096, 'x'));
    }

    void limits_are_enforced_data()
    {
        QTest::addColumn<QString>("sql");
        QTest::addColumn<int>("limit");
        const auto row = [](const char *name, const char *sql, int limit) {
            QTest::newRow(name) << QString::fromLatin1(sql) << limit;
        };
        row("title", "INSERT INTO books (title, author) VALUES (?, 'a')", 512);
        row("author", "INSERT INTO books (title, author) VALUES ('t', ?)", 512);
        row("genre", "INSERT INTO books (title, author, genre) VALUES ('t', 'a', ?)", 128);
        row("isbn", "INSERT INTO books (title, author, isbn) VALUES ('t', 'a', ?)", 20);
        row("publisher", "INSERT INTO books (title, author, publisher) VALUES ('t', 'a', ?)", 256);
        row("series", "INSERT INTO books (title, author, series) VALUES ('t', 'a', ?)", 256);
        row("cover path", "INSERT INTO books (title, author, cover_image_path) VALUES ('t', 'a', ?)", 1024);
        row("tag", "INSERT INTO tags (name) VALUES (?)", 128);
        row("highlight title", "INSERT INTO highlights (book_id, title) VALUES (1, ?)", 256);
        row("challenge name", "INSERT INTO challenges (name, deadline) VALUES (?, '2025-01-01')", 256);
        row("counterparty", "INSERT INTO book_loans (book_id, direction, counterparty, loaned_on) "
                            "VALUES (1, 'lent', ?, '2025-01-01')", 256);
    }

    void limits_are_enforced()
    {
        QFETCH(QString, sql);
        QFETCH(int, limit);
        Connection c;
        openNew(c);
        QVERIFY(run(c.db, "INSERT INTO books (title, author) VALUES ('t', 'a')"));
        // The emoji is one character, as in PostgreSQL, though QString holds two.
        const QString emoji = QStringLiteral("\U0001F600");
        QVERIFY(!run(c.db, sql, { QString(limit, 'x') + emoji }));
        QVERIFY(run(c.db, sql, { QString(limit - 1, 'x') + emoji }));
    }

    void rules_are_enforced()
    {
        Connection c;
        openNew(c);
        QVERIFY(run(c.db, "INSERT INTO books (title, author, rating) VALUES ('t', 'a', 6)"));
        QVERIFY(!run(c.db, "INSERT INTO books (title, author, rating) VALUES ('t', 'a', 0)"));
        QVERIFY(!run(c.db, "INSERT INTO books (title, author, rating) VALUES ('t', 'a', 7)"));
        QVERIFY(!run(c.db, "INSERT INTO books (title, author, status) VALUES ('t', 'a', 'lost')"));
        QVERIFY(!run(c.db, "INSERT INTO books (title, author, is_priority) VALUES ('t', 'a', 2)"));
        QVERIFY(!run(c.db, "INSERT INTO books (title, author, publication_year) VALUES ('t', 'a', 32768)"));
        const QString loan = QStringLiteral(
            "INSERT INTO book_loans (book_id, direction, counterparty, loaned_on, returned_on) "
            "VALUES (1, 'lent', 'Alex', '2025-01-01', ?)");
        QVERIFY(run(c.db, loan, { QStringLiteral("2025-02-01") }));
        QVERIFY(run(c.db, loan, { QVariant() }));
        QVERIFY(!run(c.db, loan, { QVariant() }));
        QVERIFY(!run(c.db, "INSERT INTO favorite_quotes (book_id, quote) VALUES (99, 'q')"));
        QCOMPARE(count(c.db, "books"), 1);

        QVERIFY(run(c.db, "DELETE FROM books"));
        QCOMPARE(count(c.db, "book_loans"), 0);
    }

    void what_must_be_unique_is()
    {
        Connection c;
        openNew(c);
        QVERIFY(run(c.db, "INSERT INTO books (title, author, uuid) VALUES ('t', 'a', 'u')"));
        QVERIFY(!run(c.db, "INSERT INTO books (title, author, uuid) VALUES ('t', 'a', 'u')"));
        QVERIFY(run(c.db, "INSERT INTO tags (name) VALUES ('n')"));
        QVERIFY(!run(c.db, "INSERT INTO tags (name) VALUES ('n')"));
        const QString session = QStringLiteral(
            "INSERT INTO reading_sessions (book_id, session_date, page_start, page_end, source) "
            "VALUES (1, ?, 0, 1, ?)");
        QVERIFY(run(c.db, session, { "2025-01-01", "manual" }));
        QVERIFY(run(c.db, session, { "2025-01-02", "manual" }));
        QVERIFY(run(c.db, session, { "2025-01-01", "completion" }));
        QVERIFY(!run(c.db, session, { "2025-01-01", "manual" }));
    }

    void what_belongs_to_a_deleted_row_goes_with_it()
    {
        Connection c;
        openNew(c);
        const QStringList filling = {
            "INSERT INTO books (title, author) VALUES ('t', 'a')",
            "INSERT INTO books (title, author) VALUES ('u', 'a')",
            "INSERT INTO tags (name) VALUES ('n')",
            "INSERT INTO book_tags VALUES (1, 1)",
            "INSERT INTO book_tags VALUES (2, 1)",
            "INSERT INTO favorite_quotes (book_id, quote) VALUES (1, 'q')",
            "INSERT INTO highlights (book_id, title) VALUES (1, 'h')",
            "INSERT INTO reading_sessions (book_id, session_date, page_start, page_end) "
            "VALUES (1, '2025-01-01', 0, 1)",
            "INSERT INTO book_loans (book_id, direction, counterparty, loaned_on) "
            "VALUES (1, 'lent', 'Alex', '2025-01-01')"
        };
        for (const QString &sql : filling)
            QVERIFY2(run(c.db, sql), qPrintable(sql));

        QVERIFY(run(c.db, "DELETE FROM books WHERE id = 1"));
        for (const char *table : { "favorite_quotes", "highlights", "reading_sessions", "book_loans" })
            QCOMPARE(count(c.db, table), 0);
        QCOMPARE(count(c.db, "book_tags"), 1);
        QVERIFY(run(c.db, "DELETE FROM tags"));
        QCOMPARE(count(c.db, "book_tags"), 0);
        QCOMPARE(count(c.db, "books"), 1);
    }

    void an_update_moves_updated_at_data()
    {
        QTest::addColumn<QString>("table");
        QTest::addColumn<QString>("insert");
        QTest::addColumn<QString>("change");
        const auto row = [](const char *table, const char *columns, const char *values, const char *change) {
            const QString old = QStringLiteral("'2000-01-01T00:00:00.000Z'");
            QTest::newRow(table) << QString(table)
                << QStringLiteral("INSERT INTO %1 (%2, updated_at, client_updated_at) VALUES (%3, %4, %4)")
                       .arg(table, columns, values, old)
                << QStringLiteral("UPDATE %1 SET %2").arg(table, change);
        };
        row("books", "title, author", "'t', 'a'", "title = 'u'");
        row("tags", "name", "'n'", "name = 'm'");
        row("challenges", "name, deadline", "'n', '2025-01-01'", "name = 'm'");
        row("favorite_quotes", "book_id, quote", "1, 'q'", "quote = 'r'");
        row("highlights", "book_id, title", "1, 't'", "title = 'u'");
        row("reading_sessions", "book_id, session_date, page_start, page_end",
            "1, '2025-01-01', 0, 1", "page_end = 2");
    }

    void an_update_moves_updated_at()
    {
        QFETCH(QString, table);
        QFETCH(QString, insert);
        QFETCH(QString, change);
        Connection c;
        openNew(c);
        if (table != QStringLiteral("books"))
            QVERIFY(run(c.db, "INSERT INTO books (title, author) VALUES ('t', 'a')"));
        QVERIFY(run(c.db, insert));
        QSqlQuery q(c.db);
        QVERIFY(q.exec(change));
        QCOMPARE(q.numRowsAffected(), 1);
        const QString updated = value(c.db, "SELECT updated_at FROM " + table).toString();
        QVERIFY2(updated > QStringLiteral("2025"), qPrintable(updated));
        QCOMPARE(value(c.db, "SELECT client_updated_at FROM " + table).toString(),
                 QStringLiteral("2000-01-01T00:00:00.000Z"));

        // A time that was set on purpose stays.
        QVERIFY(run(c.db, "UPDATE " + table + " SET updated_at = '2001-01-01T00:00:00.000Z'"));
        QCOMPARE(value(c.db, "SELECT updated_at FROM " + table).toString(),
                 QStringLiteral("2001-01-01T00:00:00.000Z"));
    }

    void new_rows_get_a_uuid()
    {
        Connection c;
        openNew(c);
        QVERIFY(run(c.db, "INSERT INTO tags (name) VALUES ('a')"));
        QVERIFY(run(c.db, "INSERT INTO tags (name) VALUES ('b')"));
        const QRegularExpression form(QRegularExpression::anchoredPattern(
            "[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}"));
        const QString first = value(c.db, "SELECT uuid FROM tags WHERE name = 'a'").toString();
        const QString second = value(c.db, "SELECT uuid FROM tags WHERE name = 'b'").toString();
        QVERIFY2(form.match(first).hasMatch(), qPrintable(first));
        QVERIFY2(form.match(second).hasMatch(), qPrintable(second));
        QVERIFY(first != second);

        const QRegularExpression instant(QRegularExpression::anchoredPattern(
            "\\d{4}-\\d\\d-\\d\\dT\\d\\d:\\d\\d:\\d\\d\\.\\d{3}Z"));
        const QString stored = value(c.db, "SELECT client_updated_at FROM tags").toString();
        QVERIFY2(instant.match(stored).hasMatch(), qPrintable(stored));
    }

    void imports_the_recorded_library()
    {
        const QString fixture = QStringLiteral(DESKTOP_DIR "/tests/db/fixture-1.9.sql");
        Connection c;
        load(c, fixture);

        // Counted from the file itself, block by block.
        QHash<QString, int> lines;
        QString table;
        const QList<QByteArray> dump = contents(fixture).split('\n');
        for (const QByteArray &line : dump) {
            if (line.startsWith("COPY public.")) {
                table = QString::fromLatin1(line.mid(12, line.indexOf(' ', 12) - 12));
                lines[table] = 0;
            } else if (line == "\\.") {
                table.clear();
            } else if (!table.isEmpty()) {
                ++lines[table];
            }
        }
        QCOMPARE(lines.size(), Library::TABLES.size());
        for (const QString &name : Library::TABLES) {
            QVERIFY2(lines.value(name) > 0, qPrintable(name));
            QCOMPARE(count(c.db, name), lines.value(name));
        }

        const QString awkward = QStringLiteral(
            "Tab\there\nSecond line\r\nA backslash \\ and a typed \\t \\n \\N\n"
            "\"Double\" and 'single' quotes, emoji \U0001F4DA, "
            "Za\u017C\u00F3\u0142\u0107 g\u0119\u015Bl\u0105 ja\u017A\u0144\n"
            "\\.\n\n  trailing spaces  ");
        QCOMPARE(value(c.db, "SELECT notes FROM books WHERE id = 37").toString(), awkward);
        QCOMPARE(value(c.db, "SELECT quote FROM favorite_quotes WHERE id = 1").toString(), awkward);
        QCOMPARE(value(c.db, "SELECT note FROM highlights WHERE id = 2").toString(), awkward);
        QCOMPARE(value(c.db, "SELECT quote FROM favorite_quotes WHERE id = 2").toString(),
                 QStringLiteral("\\N"));
        QCOMPARE(value(c.db, "SELECT quote FROM favorite_quotes WHERE id = 3").toString(),
                 QStringLiteral("\\."));
        QCOMPARE(value(c.db, "SELECT note FROM highlights WHERE id = 3").toString(),
                 QStringLiteral("\\N"));

        // Empty text is not the same as none.
        QCOMPARE(value(c.db, "SELECT typeof(notes) FROM books WHERE id = 4").toString(),
                 QStringLiteral("text"));
        QCOMPARE(value(c.db, "SELECT typeof(isbn) FROM books WHERE id = 4").toString(),
                 QStringLiteral("null"));
        // A column with a default that was empty in 1.9 stays empty.
        QCOMPARE(value(c.db, "SELECT typeof(item_type) FROM books WHERE id = 35").toString(),
                 QStringLiteral("null"));

        QCOMPARE(value(c.db, "SELECT uuid FROM books WHERE id = 33").toString(),
                 QStringLiteral("b0000000-0000-4000-8000-000000000033"));
        QCOMPARE(value(c.db, "SELECT created_at FROM books WHERE id = 33").toString(),
                 QStringLiteral("2023-02-03T08:33:33.988Z"));
        QCOMPARE(value(c.db, "SELECT updated_at FROM books WHERE id = 33").toString(),
                 QStringLiteral("2025-02-27T10:57:57.699Z"));
        QCOMPARE(value(c.db, "SELECT client_updated_at FROM books WHERE id = 33").toString(),
                 QStringLiteral("2025-02-03T10:03:33.905Z"));
        QCOMPARE(value(c.db, "SELECT typeof(is_non_fiction) || is_non_fiction FROM books WHERE id = 33")
                     .toString(), QStringLiteral("integer0"));
        QCOMPARE(value(c.db, "SELECT read_count FROM books WHERE id = 1").toInt(), 3);
        QCOMPARE(value(c.db, "SELECT shown_at FROM achievements_unlocked WHERE key = 'read_5'").isNull(),
                 true);

        // The next new book does not take an old one's number.
        QVERIFY(run(c.db, "INSERT INTO books (title, author) VALUES ('Emma', 'Jane Austen')"));
        QCOMPARE(value(c.db, "SELECT MAX(id) FROM books").toInt(), 41);
    }

    void instants_are_converted_data()
    {
        QTest::addColumn<QByteArray>("given");
        QTest::addColumn<QString>("stored");
        const auto row = [](const char *name, const char *given, const char *stored) {
            QTest::newRow(name) << QByteArray(given) << QString(stored);
        };
        row("+01", "2024-03-10 00:30:00.123456+01", "2024-03-09T23:30:00.123Z");
        row("+05:30", "2024-03-10 00:30:00.5+05:30", "2024-03-09T19:00:00.500Z");
        row("-03", "2024-12-31 23:00:00-03", "2025-01-01T02:00:00.000Z");
        row("carried", "2024-12-31 23:59:59.999500+00", "2025-01-01T00:00:00.000Z");
        row("seconds in offset", "1890-01-01 12:00:00+01:24:00", "1890-01-01T10:36:00.000Z");
    }

    void instants_are_converted()
    {
        QFETCH(QByteArray, given);
        QFETCH(QString, stored);
        Connection c;
        load(c, written(block("books", BOOK_COLUMNS, { "1|T|A|planned|" + given }) + TRAILER));
        QCOMPARE(value(c.db, "SELECT updated_at FROM books").toString(), stored);
    }

    void an_older_dump_loads()
    {
        // Children first, a column and a table that mean nothing now.
        const QByteArray dump =
            block("book_tags", "book_id tag_id", { "1|1" })
            + block("books", "id title author status rating created_at updated_at deleted_at",
                    { "1|Solaris|Stanislaw Lem|read|4|2023-01-01 10:00:00+01|2023-02-01 10:00:00+01|\\N",
                      "2|Eden|Stanislaw Lem|planned|\\N|2023-01-01 10:00:00+01|\\N|\\N" })
            + block("challenges", "id name target_books deadline", { "1|Winter|52|2023-03-31" })
            + block("tags", "id name", { "1|favourite" })
            + block("forgotten", "id anything", { "1|x" })
            + TRAILER;
        Connection c;
        load(c, written(dump));

        QCOMPARE(count(c.db, "books"), 2);
        QCOMPARE(count(c.db, "book_tags"), 1);
        QCOMPARE(count(c.db, "book_loans"), 0);
        QCOMPARE(count(c.db, "achievements_unlocked"), 0);
        QCOMPARE(value(c.db, "SELECT read_count FROM books WHERE id = 1").toInt(), 1);
        QCOMPARE(value(c.db, "SELECT read_count FROM books WHERE id = 2").toInt(), 0);
        QCOMPARE(value(c.db, "SELECT client_updated_at FROM books WHERE id = 1").toString(),
                 QStringLiteral("2023-02-01T09:00:00.000Z"));
        // As 1.9 repaired it: a book never stamped takes the time it was added.
        QCOMPARE(value(c.db, "SELECT updated_at || client_updated_at FROM books WHERE id = 2").toString(),
                 QStringLiteral("2023-01-01T09:00:00.000Z2023-01-01T09:00:00.000Z"));
        QCOMPARE(value(c.db, "SELECT COUNT(DISTINCT uuid) FROM books").toInt(), 2);
        QCOMPARE(value(c.db, "SELECT target_value FROM challenges").toInt(), 52);
        QCOMPARE(value(c.db, "SELECT metric FROM challenges").toString(), QStringLiteral("books"));
        QCOMPARE(value(c.db, "SELECT color FROM tags").toString(), QStringLiteral("#808080"));
    }

    void old_achievements_are_not_announced_again()
    {
        Connection c;
        load(c, written(oneBook()
                        + block("achievements_unlocked", "key unlocked_at",
                                { "read_1|2025-02-02 20:20:21+01" })
                        + TRAILER));
        QCOMPARE(value(c.db, "SELECT shown_at FROM achievements_unlocked").toString(),
                 QStringLiteral("2025-02-02T19:20:21.000Z"));
    }

    void the_rarer_escapes_and_quoted_columns_are_read()
    {
        Connection c;
        load(c, written(block("books", "id \"title\" author \"notes\"", { "1|T|A|a\\bb\\fc\\vd" })
                        + TRAILER));
        QCOMPARE(value(c.db, "SELECT hex(notes) FROM books").toString(),
                 QStringLiteral("6108620C630B64"));
        QCOMPARE(value(c.db, "SELECT title FROM books").toString(), QStringLiteral("T"));
    }

    // Characters that Qt takes for a byte order mark when it hands SQLite text.
    void a_leading_byte_order_mark_is_kept_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::newRow("U+FEFF") << QByteArray("\xEF\xBB\xBF" "ab");
        QTest::newRow("U+FFFE") << QByteArray("\xEF\xBF\xBE" "ab");
    }

    void a_leading_byte_order_mark_is_kept()
    {
        QFETCH(QByteArray, text);
        const QByteArray longest = text + QByteArray(509, 'x');     // 512 characters
        Connection c;
        load(c, written(block("books", "id title author notes", { "1|" + longest + "|A|" + text })
                        + TRAILER));
        QCOMPARE(value(c.db, "SELECT hex(notes) FROM books").toByteArray(), text.toHex().toUpper());
        QCOMPARE(value(c.db, "SELECT hex(title) FROM books").toByteArray(), longest.toHex().toUpper());
        QCOMPARE(value(c.db, "SELECT typeof(notes) || length(title) FROM books").toString(),
                 QStringLiteral("text512"));
        Connection other;
        openNew(other);
        QVERIFY(!DumpImporter::import(
            written(block("books", "id title author", { "1|" + longest + "x|A" }) + TRAILER),
            other.db, nullptr));
    }

    void a_long_line_is_read_whole()
    {
        const QByteArray notes(3 * 1024 * 1024, 'x');
        Connection c;
        load(c, written(block("books", "id title author notes", { "1|T|A|" + notes }) + TRAILER));
        QCOMPARE(value(c.db, "SELECT length(notes) FROM books").toInt(), notes.size());
    }

    void a_damaged_dump_changes_nothing_data()
    {
        QTest::addColumn<QByteArray>("dump");
        QTest::addColumn<QString>("says");
        const auto row = [](const char *name, const QByteArray &dump, const char *says) {
            QTest::newRow(name) << dump << QString(says);
        };
        // A good book and tag before each fault, so that there is something to undo.
        const QByteArray good = oneBook() + block("tags", "id name", { "1|favourite" });
        const auto quote = [&good](const char *columns, const QByteArray &line) {
            return good + block("favorite_quotes", columns, { line }) + TRAILER;
        };

        QByteArray open = block("favorite_quotes", "id book_id quote", { "1|1|SECRET" });
        open.truncate(open.indexOf("\\."));
        row("block without end", good + open, "favorite_quotes");
        row("a value too few", quote("id book_id quote", "1|SECRET"), "favorite_quotes, line");
        row("a value too many", quote("id book_id quote", "1|1|SECRET|x"), "favorite_quotes, line");
        row("no books", block("tags", "id name", { "1|SECRET" }) + TRAILER, "books");
        row("empty file", QByteArray(), "books");
        row("cut between blocks", good, "cut short");
        row("unknown escape", quote("id book_id quote", "1|1|SECRET\\q"), "favorite_quotes, line");
        row("lone backslash", quote("id book_id quote", "1|1|SECRET\\"), "favorite_quotes, line");
        row("not UTF-8", quote("id book_id quote", "1|1|SECRET\xff"), "favorite_quotes, line");
        row("not a number", quote("id book_id quote page", "1|1|q|SECRET"), "favorite_quotes, line");
        row("no id", quote("id book_id quote", "\\N|1|SECRET"), "favorite_quotes, line");
        row("no id column", quote("book_id quote", "1|SECRET"), "favorite_quotes");
        row("missing book", quote("id book_id quote", "1|9|SECRET"), "favorite_quotes, line");
        row("not a boolean",
            block("books", "id title author is_priority", { "1|T|A|SECRET" }) + TRAILER, "books, line");
        row("not a date",
            block("books", "id title author end_date", { "1|T|A|SECRET" }) + TRAILER, "books, line");
        row("not an instant",
            block("books", "id title author updated_at", { "1|T|A|infinity" }) + TRAILER, "books, line");
        row("breaks a rule",
            block("books", "id title author rating", { "1|SECRET|A|7" }) + TRAILER, "books, line");
        row("twice the same tag",
            good + block("book_tags", "book_id tag_id", { "1|1", "1|1" }) + TRAILER, "book_tags, line");
        row("a table twice", good + oneBook() + TRAILER, "books");
        QByteArray unknown = block("forgotten", "id x", { "1|SECRET" });
        unknown.truncate(unknown.indexOf("\\."));
        row("unknown block without end",
            oneBook() + unknown + block("tags", "id name", { "1|SECRET" }) + TRAILER,
            "another table, line");
        row("a NUL byte", quote("id book_id quote", QByteArray("1|1|SECRET\0x", 12)),
            "favorite_quotes, line");
        row("unreadable header",
            good + "COPY public.highlights FROM stdin;\n1\t1\tSECRET\n\\.\n" + TRAILER, "line");
    }

    void a_damaged_dump_changes_nothing()
    {
        QFETCH(QByteArray, dump);
        QFETCH(QString, says);
        Connection c;
        openNew(c);
        QString error;
        QVERIFY(!DumpImporter::import(written(dump), c.db, &error));
        QVERIFY2(error.contains(says), qPrintable(error));
        // The message may end up in a log: nothing from the library in it.
        QVERIFY2(!error.contains(QStringLiteral("SECRET")), qPrintable(error));
        QCOMPARE(rowsEverywhere(c.db), 0);
    }

    void a_missing_dump_is_an_error()
    {
        Connection c;
        openNew(c);
        QString error;
        QVERIFY(!DumpImporter::import(m_dir.filePath("nothing.sql"), c.db, &error));
        QVERIFY(!error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestLibrary)
#include "tst_library.moc"
