#include <QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QSignalSpy>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "backup/backupmanager.h"
#include "backup/dumpimporter.h"
#include "database/library.h"
#include "snapshot.h"

namespace Library = BookWorm::Library;

namespace {

DatabaseManager &db() { return DatabaseManager::instance(); }

QVariant value(const QSqlDatabase &database, const QString &sql)
{
    QSqlQuery q(database);
    if (!q.exec(sql))
        qFatal("%s: %s", qPrintable(q.lastError().text()), qPrintable(sql));
    return q.next() ? q.value(0) : QVariant();
}

QByteArray contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void write(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
        qFatal("cannot write %s", qPrintable(path));
}

int addBook(const QString &title, const QString &cover = QString())
{
    Book book;
    book.title = title;
    book.author = QStringLiteral("Stanisław Lem");
    book.status = QStringLiteral("planned");
    book.coverImagePath = cover;
    return db().insertBook(book);
}

// The names in the archive, one per entry.
QStringList entries(const QString &archive)
{
    QProcess unzip;
    unzip.start(QStringLiteral("/usr/bin/unzip"), { QStringLiteral("-Z1"), archive });
    if (!unzip.waitForFinished() || unzip.exitCode() != 0)
        return {};
    QStringList names = QString::fromUtf8(unzip.readAllStandardOutput())
                            .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    names.sort();
    return names;
}

bool extract(const QString &archive, const QString &into)
{
    return QProcess::execute(QStringLiteral("/usr/bin/unzip"),
                             { QStringLiteral("-q"), archive, QStringLiteral("-d"), into }) == 0;
}

// What the manager said, and only once. Its return value has to agree.
QString backUp(const QString &destination, bool expected)
{
    BackupManager manager;
    QSignalSpy spy(&manager, &BackupManager::backupFinished);
    const bool ok = manager.backupTo(destination);
    if (spy.size() != 1 || spy.first().at(0).toBool() != ok)
        return QStringLiteral("(signal and result disagree)");
    const QString message = spy.first().at(1).toString();
    return ok == expected ? message : QStringLiteral("(unexpected result) ") + message;
}

} // namespace

class TestBackup : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    QString at(const QString &name) const { return m_dir.filePath(name); }

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(QStringLiteral(".*")));
        db().disconnect();
        QFile::remove(Library::filePath());
        QVERIFY(db().connect());
    }

    // After the whole library has been read, as after visiting every page: a
    // query left open anywhere would stop the copy.
    void an_archive_is_complete()
    {
        QString error;
        QSqlDatabase live = db().database();
        QVERIFY2(DumpImporter::import(QStringLiteral(DESKTOP_DIR "/tests/db/fixture-1.9.sql"),
                                      live, &error), qPrintable(error));
        db().disconnect();
        QVERIFY(db().connect());
        live = db().database();
        QSqlQuery q(live);
        QVERIFY(q.exec(QStringLiteral("UPDATE books SET cover_image_path = NULL")));
        write(at(QStringLiteral("first.JPG")), "first cover");
        write(at(QStringLiteral("second")), "second cover");
        const int first = addBook(QStringLiteral("Solaris"), at(QStringLiteral("first.JPG")));
        const int second = addBook(QStringLiteral("Eden"),
                                   QUrl::fromLocalFile(at(QStringLiteral("second"))).toString());
        QVERIFY(first > 0 && second > 0);
        q.finish();
        takeSnapshot();

        const QString archive = at(QStringLiteral("complete.zip"));
        QCOMPARE(backUp(archive, true), QStringLiteral("Backup saved: 2 covers"));

        QCOMPARE(entries(archive),
                 QStringList({ QStringLiteral("covers/"),
                               QStringLiteral("covers/%1.jpg").arg(first),
                               QStringLiteral("covers/%1").arg(second),
                               QStringLiteral("library.sqlite"),
                               QStringLiteral("manifest.json") }));
        QVERIFY(!QFile::exists(archive + QStringLiteral(".part")));

        const QString out = at(QStringLiteral("complete"));
        QVERIFY(extract(archive, out));
        QCOMPARE(contents(out + QStringLiteral("/covers/%1.jpg").arg(first)), QByteArray("first cover"));

        const QJsonObject manifest =
            QJsonDocument::fromJson(contents(out + QStringLiteral("/manifest.json"))).object();
        QCOMPARE(manifest.value("format").toInt(), 2);
        QCOMPARE(manifest.value("app").toString(), QStringLiteral("BookWorm"));
        QVERIFY(!manifest.value("createdAt").toString().isEmpty());
        QCOMPARE(manifest.value("coversTotal").toInt(), 2);
        QCOMPARE(manifest.value("coversMissing").toInt(), 0);

        // Bytes 18 and 19 of the header are 1 for a rollback journal, 2 for WAL.
        const QString copy = out + QStringLiteral("/library.sqlite");
        QCOMPARE(contents(copy).mid(18, 2), QByteArray("\x01\x01", 2));
        {
            QSqlDatabase other = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                           QStringLiteral("copy"));
            other.setDatabaseName(copy);
            other.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
            QVERIFY(other.open());
            QCOMPARE(value(other, QStringLiteral("PRAGMA integrity_check")).toString(),
                     QStringLiteral("ok"));
            QCOMPARE(value(other, QStringLiteral("PRAGMA journal_mode")).toString(),
                     QStringLiteral("delete"));
            QCOMPARE(value(other, QStringLiteral("PRAGMA user_version")).toInt(),
                     Library::SCHEMA_VERSION);
            for (const QString &table : Library::TABLES) {
                const QString count = QStringLiteral("SELECT count(*) FROM ") + table;
                QVERIFY2(value(live, count).toInt() > 0, qPrintable(table));
                QCOMPARE(value(other, count), value(live, count));
            }
            // The paths are as they were: a restore decides where covers go.
            QCOMPARE(value(other, QStringLiteral("SELECT cover_image_path FROM books WHERE id = %1")
                                      .arg(first)).toString(), at(QStringLiteral("first.JPG")));
        }
        QSqlDatabase::removeDatabase(QStringLiteral("copy"));
    }

    void a_missing_cover_is_reported()
    {
        write(at(QStringLiteral("there.png")), "cover");
        QVERIFY(addBook(QStringLiteral("Solaris"), at(QStringLiteral("there.png"))) > 0);
        QVERIFY(addBook(QStringLiteral("Eden"), at(QStringLiteral("gone.png"))) > 0);

        const QString archive = at(QStringLiteral("missing.zip"));
        QCOMPARE(backUp(archive, true), QStringLiteral("Backup saved: 1 covers, 1 missing"));
        QVERIFY(entries(archive).contains(QStringLiteral("library.sqlite")));
    }

    void a_later_backup_replaces_the_archive()
    {
        const QString archive = at(QStringLiteral("twice.zip"));
        write(archive, "something older");
        write(archive + QStringLiteral(".part"), "left by a run that was stopped");
        QCOMPARE(backUp(archive, true), QStringLiteral("Backup saved: 0 covers"));
        QCOMPARE(entries(archive), QStringList({ QStringLiteral("covers/"),
                                                 QStringLiteral("library.sqlite"),
                                                 QStringLiteral("manifest.json") }));
        QVERIFY(!QFile::exists(archive + QStringLiteral(".part")));
    }

    void an_existing_archive_survives_a_failure()
    {
        const QString folder = at(QStringLiteral("locked"));
        QVERIFY(QDir().mkpath(folder));
        const QString archive = folder + QStringLiteral("/library.zip");
        write(archive, "the good backup");

        const QFile::Permissions before = QFile::permissions(folder);
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner));
        const auto unlock = qScopeGuard([&] { QFile::setPermissions(folder, before); });
        if (QFile(folder + QStringLiteral("/probe")).open(QIODevice::WriteOnly))
            QSKIP("Permissions do not bind this user");

        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
            QStringLiteral("^Backup failed: cannot write .*\\.part: .+")));
        QCOMPARE(backUp(archive, false), QStringLiteral("Could not write to ") + archive);
        QCOMPARE(contents(archive), QByteArray("the good backup"));
        QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList(QStringLiteral("library.zip")));
    }

    // One byte of an index is wrong. VACUUM INTO carries that into the copy,
    // and only the check of the copy can tell.
    void a_damaged_library_is_not_reported_as_saved()
    {
        Book book;
        book.title = QStringLiteral("Solaris");
        book.author = QStringLiteral("Stanisław Lem");
        book.genre = QStringLiteral("Qxzgenre");
        book.status = QStringLiteral("planned");
        QVERIFY(db().insertBook(book) > 0);
        const int page = value(db().database(), QStringLiteral(
            "SELECT rootpage FROM sqlite_master WHERE name = 'idx_books_genre'")).toInt();
        const int size = value(db().database(), QStringLiteral("PRAGMA page_size")).toInt();
        QVERIFY(page > 1 && size > 0);

        db().disconnect();
        QByteArray bytes = contents(Library::filePath());
        const qsizetype found = bytes.indexOf("Qxzgenre", qsizetype(page - 1) * size);
        QVERIFY(found >= 0 && found < qsizetype(page) * size);
        bytes[found] = 'A';
        write(Library::filePath(), bytes);
        QVERIFY(db().connect());

        const QString archive = at(QStringLiteral("damaged.zip"));
        write(archive, "the good backup");
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
            QStringLiteral("^Backup failed: integrity check failed: .*idx_books_genre")));
        QCOMPARE(backUp(archive, false), QStringLiteral("The archive failed its check"));
        QCOMPARE(contents(archive), QByteArray("the good backup"));
        QVERIFY(!QFile::exists(archive + QStringLiteral(".part")));
    }

    void a_cover_that_cannot_be_read_fails_the_backup_data()
    {
        QTest::addColumn<bool>("lockFolder");
        QTest::newRow("the file") << false;
        QTest::newRow("its folder") << true;
    }

    // It is there, so calling it missing would replace an archive that may hold it.
    void a_cover_that_cannot_be_read_fails_the_backup()
    {
        QFETCH(bool, lockFolder);
        const QString folder = at(QStringLiteral("private-%1").arg(int(lockFolder)));
        QVERIFY(QDir().mkpath(folder));
        const QString cover = folder + QStringLiteral("/cover.png");
        write(cover, "cover");
        QVERIFY(addBook(QStringLiteral("Solaris"), cover) > 0);
        const QString archive = at(QStringLiteral("unreadable-%1.zip").arg(int(lockFolder)));
        write(archive, "the good backup");

        const QString locked = lockFolder ? folder : cover;
        const QFile::Permissions before = QFile::permissions(locked);
        QVERIFY(QFile::setPermissions(locked, QFile::Permissions()));
        const auto unlock = qScopeGuard([&] { QFile::setPermissions(locked, before); });
        if (QFile(cover).open(QIODevice::ReadOnly))
            QSKIP("Permissions do not bind this user");

        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
            QStringLiteral("^Backup failed: cover .*cover\\.png: .+")));
        QCOMPARE(backUp(archive, false), QStringLiteral("Could not copy the cover ") + cover);
        QCOMPARE(contents(archive), QByteArray("the good backup"));
        QVERIFY(!QFile::exists(archive + QStringLiteral(".part")));
    }

    void works_with_awkward_paths()
    {
        const QString folder = at(QStringLiteral("Kuba's books/Żółć i łąka"));
        QVERIFY(QDir().mkpath(folder));
        const QString archive = folder + QStringLiteral("/kopia 'ą ę'.zip");
        QVERIFY(addBook(QStringLiteral("Solaris")) > 0);
        QCOMPARE(backUp(archive, true), QStringLiteral("Backup saved: 0 covers"));
        QVERIFY(entries(archive).contains(QStringLiteral("library.sqlite")));

        // As a file dialog gives it.
        const QString second = folder + QStringLiteral("/druga kopia.zip");
        QCOMPARE(backUp(QUrl::fromLocalFile(second).toString(), true),
                 QStringLiteral("Backup saved: 0 covers"));
        QVERIFY(QFile::exists(second));
    }

    // SQLite cannot copy around either: it has to be said, and nothing written.
    void an_unfinished_statement_fails_the_backup()
    {
        QVERIFY(addBook(QStringLiteral("Solaris")) > 0);
        const QString archive = at(QStringLiteral("blocked.zip"));
        {
            QSqlQuery open(db().database());
            QVERIFY(open.exec(QStringLiteral("SELECT id FROM books")) && open.next());
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
                QStringLiteral("^Backup failed: .*SQL statements in progress")));
            QCOMPARE(backUp(archive, false), QStringLiteral("Could not copy the library"));
        }
        QVERIFY(!QFile::exists(archive));
        QVERIFY(!QFile::exists(archive + QStringLiteral(".part")));
    }

    void an_open_transaction_fails_the_backup()
    {
        const QString archive = at(QStringLiteral("transaction.zip"));
        QVERIFY(db().database().transaction());
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
            QStringLiteral("^Backup failed: .*within a transaction")));
        QCOMPARE(backUp(archive, false), QStringLiteral("Could not copy the library"));
        QVERIFY(db().database().rollback());
        QVERIFY(!QFile::exists(archive));
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    // tests/run-db-tests.sh names it; without that this would be the user's library.
    if (qEnvironmentVariableIsEmpty("BOOKWORM_DB_FILE"))
        qFatal("Run through tests/run-db-tests.sh");
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QCoreApplication::setOrganizationName(QStringLiteral("bookworm-test"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_backup"));

    TestBackup test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_backup.moc"
