#include <QtTest>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QSignalSpy>
#include <QSqlDriver>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <sqlite3.h>

#include "backup/backupmanager.h"
#include "backup/dumpimporter.h"
#include "backup/followrestores.h"
#include "controllers/bookcontroller.h"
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

// The same for a restore, which says so exactly once.
QString restoreFrom(const QString &archive, bool expected, bool withSafetyBackup = true)
{
    BackupManager manager;
    QSignalSpy finished(&manager, &BackupManager::restoreFinished);
    QSignalSpy replaced(&manager, &BackupManager::libraryReplaced);
    const bool ok = manager.restoreFrom(archive, withSafetyBackup);
    if (finished.size() != 1 || finished.first().at(0).toBool() != ok || replaced.size() != int(ok))
        return QStringLiteral("(signals and result disagree)");
    const QString message = finished.first().at(1).toString();
    return ok == expected ? message : QStringLiteral("(unexpected result) ") + message;
}

bool exec(const QString &sql, const QSqlDatabase &database = db().database())
{
    QSqlQuery q(database);
    if (q.exec(sql))
        return true;
    qCritical() << sql << q.lastError().text();
    return false;
}

// Every row of the library as it is stored. Without the paths of covers, which
// a restore changes.
QStringList rows()
{
    QStringList out;
    for (const QString &table : Library::TABLES + QStringList(QStringLiteral("library_info"))) {
        QSqlQuery q(db().database());
        if (!q.exec(QStringLiteral("SELECT * FROM %1 ORDER BY rowid").arg(table)))
            qFatal("cannot read %s", qPrintable(table));
        while (q.next()) {
            QStringList row(table);
            const QSqlRecord record = q.record();
            for (int i = 0; i < record.count(); ++i) {
                if (record.fieldName(i) != QStringLiteral("cover_image_path"))
                    row << (record.isNull(i) ? QStringLiteral("NULL") : record.value(i).toString());
            }
            out << row.join(QLatin1Char('|'));
        }
    }
    return out;
}

// A snapshot with the paths of covers taken out, as text writes and reads it.
QJsonValue withoutCovers(const QJsonValue &value)
{
    if (value.isArray()) {
        QJsonArray out;
        for (const QJsonValue &item : value.toArray())
            out.append(withoutCovers(item));
        return out;
    }
    if (!value.isObject())
        return value;
    QJsonObject out = value.toObject();
    for (const QString &key : out.keys()) {
        const bool isPath = key == QStringLiteral("coverImagePath") || key == QStringLiteral("cover");
        out[key] = isPath ? QJsonValue(!out[key].toString().isEmpty()) : withoutCovers(out[key]);
    }
    return out;
}

QByteArray comparable(const QJsonObject &snapshot)
{
    const QJsonObject read = QJsonDocument::fromJson(QJsonDocument(snapshot).toJson()).object();
    return QJsonDocument(withoutCovers(read).toObject()).toJson();
}

// By lines, so that a difference does not print a whole library.
QString difference(const QByteArray &actual, const QByteArray &expected)
{
    const QList<QByteArray> a = actual.split('\n'), e = expected.split('\n');
    for (qsizetype i = 0; i < qMax(a.size(), e.size()); ++i) {
        if (a.value(i) != e.value(i))
            return QStringLiteral("line %1: %2 instead of %3").arg(i + 1)
                .arg(QString::fromUtf8(a.value(i)), QString::fromUtf8(e.value(i)));
    }
    return QString();
}

QString dataDir() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation); }

// What the application keeps of covers, by folder and name.
QMap<QString, QByteArray> storedCovers()
{
    QMap<QString, QByteArray> out;
    const QDir dir(dataDir());
    for (const QString &folder : { QStringLiteral("covers/"), QStringLiteral("restored-covers/") }) {
        for (const QString &name : QDir(dir.filePath(folder)).entryList(QDir::Files | QDir::Hidden))
            out.insert(folder + name, contents(dir.filePath(folder + name)));
    }
    return out;
}

// A picture of one pixel; bytes after its end make it another one.
QByteArray picture(const QByteArray &more = {})
{
    return QByteArray::fromBase64("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk"
                                  "YPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==") + more;
}

QString sha256(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

// What sync would send and fetch: the book and the hash.
QStringList coverTraffic()
{
    QStringList out;
    const SyncRepository repository(db().database());
    for (const SyncRepository::CoverJob &job : repository.coversToUpload())
        out << QStringLiteral("up %1 %2").arg(job.bookId).arg(job.hash);
    for (const SyncRepository::CoverJob &job : repository.coversToDownload())
        out << QStringLiteral("down %1 %2").arg(job.bookId).arg(job.hash);
    out.sort();
    return out;
}

void setCover(int book, const QString &path, const QString &hash)
{
    QSqlQuery q(db().database());
    q.prepare(QStringLiteral("UPDATE books SET cover_image_path = ?, cover_hash = ? WHERE id = ?"));
    q.addBindValue(path);
    q.addBindValue(hash.isEmpty() ? QVariant() : QVariant(hash));
    q.addBindValue(book);
    if (!q.exec())
        qFatal("%s", qPrintable(q.lastError().text()));
}

QString coverPath(int book)
{
    return value(db().database(), QStringLiteral("SELECT cover_image_path FROM books WHERE id = %1")
                                      .arg(book)).toString();
}

// The application's folder a path leads into.
QString folderOf(const QString &path)
{
    const QFileInfo file(path);
    return file.absolutePath().startsWith(dataDir()) ? file.absoluteDir().dirName() : path;
}

const QString FIXTURE = QStringLiteral(DESKTOP_DIR "/tests/db/fixture-1.9.sql");
const QString OLD_ARCHIVE = QStringLiteral(DESKTOP_DIR "/tests/db/archives/library-1.9.zip");

} // namespace

class TestBackup : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    QString at(const QString &name) const { return m_dir.filePath(name); }

    static void importFixture()
    {
        QString error;
        QSqlDatabase live = db().database();
        QVERIFY2(DumpImporter::import(FIXTURE, live, &error), qPrintable(error));
        shortenPath();
    }

    // One path in the fixture is longer than any file name may be, and a backup
    // stops at a cover it cannot look for.
    static void shortenPath()
    {
        QVERIFY(exec(QStringLiteral("UPDATE books SET cover_image_path = NULL WHERE id = 36")));
    }

    // An archive with these files in it.
    QString pack(const QString &name, const QMap<QString, QByteArray> &files) const
    {
        QTemporaryDir staging;
        for (auto it = files.begin(); it != files.end(); ++it) {
            const QString path = staging.filePath(it.key());
            QDir().mkpath(QFileInfo(path).absolutePath());
            write(path, it.value());
        }
        const QString archive = at(name);
        QFile::remove(archive);
        QProcess zip;
        zip.setWorkingDirectory(staging.path());
        zip.start(QStringLiteral("/usr/bin/zip"), { QStringLiteral("-rq"), archive, QStringLiteral(".") });
        if (!zip.waitForFinished() || zip.exitCode() != 0)
            qFatal("cannot make %s", qPrintable(archive));
        return archive;
    }

    // The library file of a backup, after `change` was made to it.
    QByteArray libraryFile(const QStringList &change = {}) const
    {
        const QString path = at(QStringLiteral("changed.sqlite"));
        QFile::remove(path);
        QSqlQuery q(db().database());
        q.prepare(QStringLiteral("VACUUM INTO ?"));
        q.addBindValue(path);
        if (!q.exec())
            qFatal("%s", qPrintable(q.lastError().text()));
        {
            QSqlDatabase file = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                          QStringLiteral("changing"));
            file.setDatabaseName(path);
            if (!file.open())
                qFatal("cannot open the copy");
            for (const QString &sql : change) {
                if (!exec(sql, file))
                    qFatal("cannot change the copy");
            }
        }
        QSqlDatabase::removeDatabase(QStringLiteral("changing"));
        return contents(path);
    }

    static void expectRefusal(int times = 1)
    {
        for (int i = 0; i < times; ++i)
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Restore: .+")));
    }

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(QStringLiteral(".*")));
        QDir(dataDir()).removeRecursively();
        db().disconnect();
        QFile::remove(Library::filePath());
        QVERIFY(db().connect());
    }

    // The choice is about this file: an archive neither makes nor undoes it.
    void a_restore_leaves_the_choice_alone()
    {
        const QString unchosen = at(QStringLiteral("unchosen.zip"));
        QCOMPARE(backUp(unchosen, true), QStringLiteral("Backup saved: 0 covers"));
        QVERIFY(db().setChosen());
        const QString chosen = at(QStringLiteral("chosen.zip"));
        QCOMPARE(backUp(chosen, true), QStringLiteral("Backup saved: 0 covers"));
        QCOMPARE(restoreFrom(unchosen, true, false), QStringLiteral("Restored 0 books"));
        QVERIFY(db().isChosen());

        QVERIFY(exec(QStringLiteral("DELETE FROM library_info")));
        QCOMPARE(restoreFrom(chosen, true, false), QStringLiteral("Restored 0 books"));
        QVERIFY(!db().isChosen());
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

    // ── Restore ──

    void restores_its_own_archive()
    {
        importFixture();
        write(at(QStringLiteral("own.jpg")), "own cover");
        write(at(QStringLiteral("plain")), "a cover without an extension");
        QVERIFY(exec(QStringLiteral("UPDATE books SET cover_image_path = '%1' WHERE id = 5")
                         .arg(at(QStringLiteral("own.jpg")))));
        QVERIFY(exec(QStringLiteral("UPDATE books SET cover_image_path = '%1' WHERE id = 9")
                         .arg(at(QStringLiteral("plain")))));
        QVERIFY(exec(QStringLiteral("INSERT INTO library_info VALUES ('about', 'this file')")));
        // Brackets are a pattern to unzip, and it would match the other file.
        const QString archive = at(QStringLiteral("own [1].zip"));
        write(at(QStringLiteral("own 1.zip")), "another file");
        QVERIFY(!backUp(archive, true).startsWith(QLatin1Char('(')));
        const QByteArray before = comparable(takeSnapshot());
        const QStringList rowsBefore = rows();

        // Not part of the library, so it stays as it is now.
        QVERIFY(exec(QStringLiteral("UPDATE library_info SET value = 'later'")));
        const QStringList rowsExpected = QStringList(rowsBefore)
            .replaceInStrings(QStringLiteral("library_info|about|this file"),
                              QStringLiteral("library_info|about|later"));
        QVERIFY(rowsExpected != rowsBefore);
        QVERIFY(exec(QStringLiteral("DELETE FROM books WHERE id IN (1, 5, 6)")));
        QVERIFY(exec(QStringLiteral("UPDATE books SET title = 'Changed'")));
        QVERIFY(exec(QStringLiteral("DELETE FROM sync_tombstones")));
        QVERIFY(exec(QStringLiteral("DELETE FROM challenges WHERE id = 1")));
        const int newest = addBook(QStringLiteral("Newer"));
        QVERIFY(newest > 0);

        const QString message = restoreFrom(archive, true);
        const QString safety = message.section(QStringLiteral("Safety backup saved to "), 1);
        QCOMPARE(message.section(QStringLiteral(". Safety"), 0, 0),
                 QStringLiteral("Restored 40 books, 2 covers"));
        QCOMPARE(rows(), rowsExpected);
        const QString found = difference(comparable(takeSnapshot()), before);
        QVERIFY2(found.isEmpty(), qPrintable(found));

        QCOMPARE(folderOf(coverPath(5)), QStringLiteral("restored-covers"));
        QCOMPARE(folderOf(coverPath(9)), QStringLiteral("restored-covers"));
        QVERIFY(coverPath(5).endsWith(QStringLiteral(".jpg")));
        QCOMPARE(contents(coverPath(5)), QByteArray("own cover"));
        QCOMPARE(contents(coverPath(9)), QByteArray("a cover without an extension"));

        // The way back holds what was there before the restore.
        QCOMPARE(QFileInfo(safety).absolutePath(), dataDir() + QStringLiteral("/safety-backups"));
        QCOMPARE(BackupManager().inspectArchive(safety).value("bookCount").toInt(), 38);
        QVERIFY(restoreFrom(QUrl::fromLocalFile(safety).toString(), true, false)
                    .startsWith(QStringLiteral("Restored 38 books")));
        QCOMPARE(value(db().database(), QStringLiteral("SELECT count(*) FROM books WHERE title = 'Changed'"))
                     .toInt(), 37);

        // What outside the library still names a book by its number, as an old
        // cover or an exchange under way does, must not find another one.
        QVERIFY(addBook(QStringLiteral("Newest")) > newest);
    }

    void restored_covers_mean_the_same_to_sync_data()
    {
        QTest::addColumn<bool>("old");
        QTest::newRow("its own archive") << false;
        QTest::newRow("a 1.9 archive") << true;
    }

    void restored_covers_mean_the_same_to_sync()
    {
        QFETCH(bool, old);
        importFixture();
        QVERIFY(exec(QStringLiteral("UPDATE books SET cover_image_path = NULL, cover_hash = NULL")));
        const auto chosen = [this](const char *name, const QByteArray &bytes) {
            const QString path = at(QString::fromLatin1(name));
            write(path, bytes);
            return path;
        };
        const QString folder = dataDir() + QStringLiteral("/covers/");
        QVERIFY(QDir().mkpath(folder));
        const auto mirror = [&folder](const QString &hash, const QByteArray &bytes) {
            write(folder + hash + QStringLiteral(".webp"), bytes);
            return folder + hash + QStringLiteral(".webp");
        };
        const QString other = sha256("what the server has now");
        const QString current = sha256("up to date"), outdated = sha256("outdated");
        setCover(1, chosen("new.png", picture("1")), QString());
        setCover(3, chosen("changed.png", picture("3")), other);
        setCover(4, chosen("sent.png", picture("4")), sha256(picture("4")));
        setCover(5, mirror(current, picture("5")), current);
        setCover(6, mirror(current, picture("5")), current);
        setCover(7, mirror(outdated, picture("7")), other);
        const QStringList before = coverTraffic();
        QCOMPARE(before, QStringList({ QStringLiteral("down 7 ") + other,
                                       QStringLiteral("up 1 ") + sha256(picture("1")),
                                       QStringLiteral("up 3 ") + sha256(picture("3")) }));

        QString archive = at(QStringLiteral("synced.zip"));
        QCOMPARE(backUp(archive, true), QStringLiteral("Backup saved: 6 covers"));
        if (old) {
            const QString out = at(QStringLiteral("synced"));
            QVERIFY(extract(archive, out));
            QMap<QString, QByteArray> files = { { "manifest.json", contents(out + "/manifest.json") } };
            for (const QString &name : QDir(out + "/covers").entryList(QDir::Files))
                files["covers/" + name] = contents(out + "/covers/" + name);
            QList<QByteArray> lines = contents(FIXTURE).split('\n');
            bool inBooks = false;
            for (QByteArray &line : lines) {
                if (line.startsWith("COPY public.books (")) { inBooks = true; continue; }
                if (line == "\\.")
                    inBooks = false;
                if (!inBooks)
                    continue;
                QList<QByteArray> fields = line.split('\t');
                const int id = fields[0].toInt();
                const auto stored = [&](const char *column) {
                    const QByteArray text = value(db().database(), QStringLiteral("SELECT %1 FROM books WHERE id = %2")
                                                      .arg(QLatin1String(column)).arg(id)).toByteArray();
                    return text.isEmpty() ? QByteArray("\\N") : text;
                };
                fields[14] = stored("cover_image_path");
                fields[fields.size() - 3] = stored("cover_hash");
                line = fields.join('\t');
            }
            files["database.sql"] = lines.join('\n');
            archive = pack(QStringLiteral("synced-old.zip"), files);
        }

        // Another machine: nothing is there yet.
        db().disconnect();
        QVERIFY(QFile::remove(Library::filePath()));
        QVERIFY(QDir(dataDir()).removeRecursively());
        QVERIFY(db().connect());
        QCOMPARE(restoreFrom(archive, true, false), QStringLiteral("Restored 40 books, 6 covers"));
        QCOMPARE(coverTraffic(), before);
        for (int book : { 1, 3, 4 })
            QCOMPARE(folderOf(coverPath(book)), QStringLiteral("restored-covers"));
        QCOMPARE(coverPath(5), folder + current + QStringLiteral(".webp"));
        QCOMPARE(coverPath(6), coverPath(5));
        QCOMPARE(coverPath(7), folder + outdated + QStringLiteral(".webp"));

        // And again, now that they are where a restore puts them.
        const QMap<QString, QByteArray> covers = storedCovers();
        const QString again = at(QStringLiteral("synced again.zip"));
        QCOMPARE(backUp(again, true), QStringLiteral("Backup saved: 6 covers"));
        QCOMPARE(restoreFrom(again, true, false), QStringLiteral("Restored 40 books, 6 covers"));
        QCOMPARE(coverTraffic(), before);
        QCOMPARE(storedCovers(), covers);

        // They are the user's files: none goes with its book.
        QVERIFY(db().deleteBook(1));
        QCOMPARE(storedCovers(), covers);
    }

    void the_original_path_only_names_a_file_data()
    {
        QTest::addColumn<QString>("original");
        QTest::addColumn<QString>("expected");      // * is a name of our own
        const QString mirrors = QStringLiteral("/Users/other/Library/Application Support/sqtx/BookWorm");
        QTest::newRow("another user") << mirrors + "/covers/abc.webp" << "covers/abc.webp";
        QTest::newRow("a profile") << mirrors + "-Check/covers/5.jpg" << "covers/5.jpg";
        QTest::newRow("another file is there") << mirrors + "/covers/taken.png" << "covers/*";
        QTest::newRow("the folder above") << mirrors + "/covers/.." << "restored-covers/*";
        QTest::newRow("leading out") << mirrors + "/covers/../../x.png" << "restored-covers/*";
        QTest::newRow("a hidden file") << mirrors + "/covers/.x.png" << "restored-covers/*";
        QTest::newRow("no plain name") << mirrors + "/covers/a?b#%2F.png" << "restored-covers/*";
        QTest::newRow("another program") << "/x/sqtx/BookWormy/covers/a.png" << "restored-covers/*";
        QTest::newRow("a chosen one") << "/Users/other/covers/a.png" << "restored-covers/*";
        QTest::newRow("none") << "" << "restored-covers/*";
    }

    void the_original_path_only_names_a_file()
    {
        QFETCH(QString, original);
        QFETCH(QString, expected);
        QVERIFY(QDir().mkpath(dataDir() + QStringLiteral("/covers")));
        write(dataDir() + QStringLiteral("/covers/taken.png"), "of the present library");
        const QJsonObject entry{ { "bookId", 5 }, { "archived", true }, { "archivedName", "5.png" },
                                 { "originalPath", original } };
        const QString archive = pack(QStringLiteral("original.zip"),
            { { "database.sql", contents(FIXTURE) }, { "covers/5.png", picture() },
              { "manifest.json", QJsonDocument(QJsonObject{ { "covers", QJsonArray{ 1, entry } } }).toJson() } });
        QCOMPARE(restoreFrom(archive, true, false), QStringLiteral("Restored 40 books, 1 covers"));
        const QString own = QStringLiteral("5-%1.png").arg(sha256(picture()).left(16));
        QCOMPARE(coverPath(5), dataDir() + QLatin1Char('/') + QString(expected).replace(QLatin1Char('*'), own));
        QCOMPARE(contents(coverPath(5)), picture());
        QCOMPARE(contents(dataDir() + QStringLiteral("/covers/taken.png")), QByteArray("of the present library"));
        QCOMPARE(storedCovers().size(), 2);
    }

    void a_cover_hash_that_is_none_is_dropped()
    {
        importFixture();
        const QStringList before = rows();
        const QString archive = pack(QStringLiteral("hashes.zip"), { { "library.sqlite", libraryFile({
            "PRAGMA recursive_triggers = OFF", "DROP TRIGGER books_touch_updated_at",
            "UPDATE books SET cover_hash = '../../x' WHERE id = 5",
            "UPDATE books SET cover_hash = upper(hex(zeroblob(31))) || 'AB' WHERE id = 6",
            "UPDATE books SET cover_hash = '' WHERE id = 7" }) } });
        QCOMPARE(restoreFrom(archive, true, false), QStringLiteral("Restored 40 books"));
        QCOMPARE(rows(), before);
    }

    void the_old_archive_holds_the_fixture()
    {
        const QString out = at(QStringLiteral("old"));
        QVERIFY(extract(OLD_ARCHIVE, out));
        QCOMPARE(contents(out + QStringLiteral("/database.sql")), contents(FIXTURE));
    }

    void restores_a_1_9_archive()
    {
        QCOMPARE(qgetenv("TZ"), QByteArray("Europe/Warsaw"));
        QVERIFY(addBook(QStringLiteral("Something else")) > 0);
        const QString kept = QStringLiteral("SELECT cover_image_path FROM books WHERE id = 36");

        QCOMPARE(restoreFrom(OLD_ARCHIVE, true, false), QStringLiteral("Restored 40 books, 2 covers"));

        const QJsonObject expected = QJsonDocument::fromJson(
            contents(QStringLiteral(DESKTOP_DIR "/tests/db/expected-1.9.json"))).object();
        QVERIFY(!expected.isEmpty());
        const QString found = difference(comparable(takeSnapshot()), comparable(expected));
        QVERIFY2(found.isEmpty(), qPrintable(found));

        const QString out = at(QStringLiteral("old covers"));
        QVERIFY(extract(OLD_ARCHIVE, out));
        for (int book : { 2, 37 }) {
            QCOMPARE(folderOf(coverPath(book)), QStringLiteral("restored-covers"));
            QCOMPARE(contents(coverPath(book)),
                     contents(out + QStringLiteral("/covers/%1.jpg").arg(book)));
        }
        // Missing already when the backup was made.
        QVERIFY(value(db().database(), kept).toString().startsWith(QStringLiteral("/tmp/covers/ccc")));
        QVERIFY(!QFile::exists(dataDir() + QStringLiteral("/safety-backups")));
    }

    void inspecting_changes_nothing()
    {
        importFixture();
        const QString own = at(QStringLiteral("inspected.zip"));
        QVERIFY(!backUp(own, true).startsWith(QLatin1Char('(')));
        QVERIFY(addBook(QStringLiteral("Newer")) > 0);
        const QByteArray before = contents(Library::filePath());

        const QVariantMap ofOwn = BackupManager().inspectArchive(own);
        QCOMPARE(ofOwn, QVariantMap({ { "valid", true }, { "error", "" }, { "bookCount", 40 },
                                      { "hasCovers", false } }));
        const QVariantMap ofOld = BackupManager().inspectArchive(
            QUrl::fromLocalFile(OLD_ARCHIVE).toString());
        QCOMPARE(ofOld, QVariantMap({ { "valid", true }, { "error", "" }, { "bookCount", 40 },
                                      { "hasCovers", true } }));

        QCOMPARE(contents(Library::filePath()), before);
        QVERIFY(!QFile::exists(dataDir() + QStringLiteral("/covers")));
        QVERIFY(!QFile::exists(dataDir() + QStringLiteral("/safety-backups")));
    }

    void a_failed_restore_changes_nothing_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("error");
        const QString damaged = QStringLiteral("The library in the archive is damaged");
        const QString old = QStringLiteral("Could not read the backup from version 1.9 or earlier. Reason: ");
        const QString foreign = QStringLiteral("The archive is not a BookWorm backup");
        const QString none = QStringLiteral("There is no library in the archive");
        QTest::newRow("no such file") << "missing" << "The file is not a readable ZIP archive";
        QTest::newRow("not a zip") << "text" << "The file is not a readable ZIP archive";
        QTest::newRow("a damaged zip") << "zip" << "The archive could not be unpacked";
        QTest::newRow("no library") << "none" << none;
        QTest::newRow("only covers") << "covers" << none;
        QTest::newRow("both libraries") << "both" << "There are two libraries in the archive";
        QTest::newRow("a dump cut short") << "cut dump"
            << old + "books, line 521: the data ends early";
        QTest::newRow("a dump with a bad value") << "bad dump"
            << old + "books, line 484: the value of title cannot be read";
        QTest::newRow("a dump without its end") << "no end"
            << old + "The backup is cut short: the end of the dump is missing";
        QTest::newRow("a dump that breaks a rule") << "bad rating"
            << old + "books, line 484: CHECK constraint failed: rating >= 1 AND rating <= 6";
        QTest::newRow("a dump with a session of no book") << "orphan dump"
            << old + "reading_sessions, line 571: FOREIGN KEY constraint failed";
        QTest::newRow("a damaged file") << "damaged" << damaged;
        QTest::newRow("an empty file") << "empty" << damaged;
        QTest::newRow("a file of another program") << "other" << damaged;
        QTest::newRow("a table is missing") << "no table" << damaged;
        QTest::newRow("a session of no book") << "orphan" << damaged;
        QTest::newRow("a newer version") << "newer"
            << "The library in the archive was saved by a newer version of BookWorm";
        QTest::newRow("an entry with ..") << "dots" << foreign;
        QTest::newRow("an absolute entry") << "absolute" << foreign;
    }

    void a_failed_restore_changes_nothing()
    {
        QFETCH(QString, kind);
        QFETCH(QString, error);
        // With covers of its own among the application's.
        QVERIFY(!restoreFrom(OLD_ARCHIVE, true, false).startsWith(QLatin1Char('(')));

        const QByteArray dump = contents(FIXTURE);
        const QString file = QStringLiteral("library.sqlite"), sql = QStringLiteral("database.sql");
        QMap<QString, QByteArray> files = { { "manifest.json", "{\"format\": 2}" },
                                            { "covers/2.jpg", "another cover" } };
        const QString outside = QStringLiteral("escaped-from-an-archive.txt");
        if (kind == "both") { files[file] = libraryFile(); files[sql] = dump; }
        else if (kind == "none") files.remove(QStringLiteral("covers/2.jpg"));
        else if (kind == "cut dump") files[sql] = dump.left(dump.size() / 2);
        else if (kind == "bad dump") files[sql] = QByteArray(dump).replace("\tEden\t", "\tEden\\q\t");
        else if (kind == "no end") files[sql] = QByteArray(dump).replace("-- PostgreSQL database dump complete", "--");
        else if (kind == "bad rating")
            files[sql] = QByteArray(dump).replace("2023-07-02\t4\tread", "2023-07-02\t9\tread");
        else if (kind == "orphan dump")
            files[sql] = QByteArray(dump).replace("\n1\t31\t2024-01-29", "\n1\t999\t2024-01-29");
        else if (kind == "damaged" || kind == "zip") {
            files[file] = libraryFile();
            if (kind == "damaged") {
                // The page of an index, so that only a full check finds it.
                const qsizetype found = files[file].lastIndexOf("Dystopia, Classics");
                QVERIFY(found > 0);
                files[file][found] = 'A';
            }
        }
        else if (kind == "empty") files[file] = QByteArray();
        else if (kind == "other") files[file] = libraryFile({ "PRAGMA user_version = 0" });
        else if (kind == "no table") files[file] = libraryFile({ "DROP TABLE book_loans" });
        else if (kind == "orphan")
            files[file] = libraryFile({ "PRAGMA foreign_keys = OFF", "DELETE FROM books WHERE id = 1" });
        else if (kind == "newer") files[file] = libraryFile({ "PRAGMA user_version = 99" });
        else if (kind == "dots") { files[sql] = dump; files["xx/xx/" + outside] = "evil"; }
        else if (kind == "absolute") { files[sql] = dump; files["xtmp/" + outside] = "evil"; }

        QString archive = at(QStringLiteral("failing.zip"));
        QFile::remove(archive);
        if (kind == "text")
            write(archive, "not an archive");
        else if (kind != "missing") {
            archive = pack(QStringLiteral("failing.zip"), files);
            QByteArray bytes = contents(archive);
            // zip itself refuses to store such names.
            bytes.replace("xx/xx/escaped", "../../escaped").replace("xtmp/escaped", "/tmp/escaped");
            if (kind == "zip")
                bytes[bytes.indexOf("library.sqlite") + 3000] = char(bytes.at(bytes.indexOf("library.sqlite") + 3000) ^ 0xff);
            write(archive, bytes);
        }

        const QByteArray snapshot = QJsonDocument(takeSnapshot()).toJson();
        const QByteArray library = contents(Library::filePath());
        const QMap<QString, QByteArray> covers = storedCovers();
        QCOMPARE(covers.size(), 2);

        expectRefusal(2);
        QCOMPARE(restoreFrom(archive, false), error);
        const QVariantMap inspected = BackupManager().inspectArchive(archive);
        QCOMPARE(inspected.value("valid").toBool(), false);
        QCOMPARE(inspected.value("error").toString(), error);

        QCOMPARE(contents(Library::filePath()), library);
        QCOMPARE(difference(QJsonDocument(takeSnapshot()).toJson(), snapshot), QString());
        QCOMPARE(storedCovers(), covers);
        QVERIFY(!QFile::exists(QStringLiteral("/tmp/") + outside));
        QVERIFY(!QFile::exists(QDir::tempPath() + QLatin1Char('/') + outside));
        // An archive that cannot be used is no reason for another backup.
        QVERIFY(!QFile::exists(dataDir() + QStringLiteral("/safety-backups")));
    }

    // Counted before anything is replaced: afterwards it could only be guessed.
    void the_number_of_books_is_known()
    {
        // An official Qt has an SQLite of its own inside. Its connection must not be
        // given to the one of macOS: they lay it out differently.
        {
            QSqlQuery source(QStringLiteral("SELECT sqlite_source_id()"), db().database());
            QVERIFY(source.next());
            if (source.value(0).toString() != QLatin1String(sqlite3_sourceid()))
                QSKIP("Qt does not use the SQLite this test is linked to");
        }
        sqlite3 *live = *static_cast<sqlite3 **>(db().database().driver()->handle().data());
        const auto noCounting = [](void *, int action, const char *, const char *function,
                                   const char *, const char *) {
            return action == SQLITE_FUNCTION && qstrcmp(function, "count") == 0 ? SQLITE_DENY : SQLITE_OK;
        };
        sqlite3_set_authorizer(live, noCounting, nullptr);
        const QString message = restoreFrom(OLD_ARCHIVE, true, false);
        sqlite3_set_authorizer(live, nullptr, nullptr);
        QCOMPARE(message, QStringLiteral("Restored 40 books, 2 covers"));
    }

    void links_in_an_archive_are_not_followed_data()
    {
        QTest::addColumn<QString>("link");
        QTest::newRow("a cover") << "covers/5.jpg";
        QTest::newRow("the covers") << "covers";
        QTest::newRow("the library") << "library.sqlite";
    }

    void links_in_an_archive_are_not_followed()
    {
        QFETCH(QString, link);
        QVERIFY(addBook(QStringLiteral("Solaris")) > 0);
        QTemporaryDir staging, outside;
        QVERIFY(QDir().mkpath(outside.filePath(QStringLiteral("5.jpg.d"))));
        write(outside.filePath(QStringLiteral("5.jpg")), "private");
        write(outside.filePath(QStringLiteral("library.sqlite")), libraryFile());
        if (link != QStringLiteral("library.sqlite"))
            write(staging.filePath(QStringLiteral("library.sqlite")), libraryFile());
        if (link == QStringLiteral("covers/5.jpg"))
            QVERIFY(QDir().mkpath(staging.filePath(QStringLiteral("covers"))));
        QVERIFY(QFile::link(link == QStringLiteral("covers") ? outside.path()
                                : outside.filePath(QFileInfo(link).fileName()), staging.filePath(link)));
        const QString archive = at(QStringLiteral("links.zip"));
        QFile::remove(archive);
        QProcess zip;
        zip.setWorkingDirectory(staging.path());
        zip.start(QStringLiteral("/usr/bin/zip"), { QStringLiteral("-ryq"), archive, QStringLiteral(".") });
        QVERIFY(zip.waitForFinished() && zip.exitCode() == 0);

        const QStringList before = rows();
        if (link == QStringLiteral("covers")) {
            // Not one of the files that are unpacked, so it is never made.
            QCOMPARE(restoreFrom(archive, true, false), QStringLiteral("Restored 1 books"));
        } else {
            expectRefusal();
            QVERIFY(!restoreFrom(archive, false, false).startsWith(QLatin1Char('(')));
        }
        QCOMPARE(rows(), before);
        QVERIFY(storedCovers().isEmpty());
    }

    void a_failure_while_replacing_rolls_back()
    {
        QVERIFY(!restoreFrom(OLD_ARCHIVE, true, false).startsWith(QLatin1Char('(')));
        shortenPath();
        QVERIFY(exec(QStringLiteral("UPDATE books SET title = 'Mine' WHERE id = 1")));
        QVERIFY(exec(QStringLiteral("CREATE TRIGGER refuse BEFORE INSERT ON reading_sessions "
                                    "BEGIN SELECT RAISE(ABORT, 'refused'); END")));
        const QByteArray snapshot = QJsonDocument(takeSnapshot()).toJson();
        const QStringList before = rows();
        const QMap<QString, QByteArray> covers = storedCovers();

        // A cover of the archive differs from the one that is there.
        const QString archive = pack(QStringLiteral("replacing.zip"),
                                     { { "database.sql", contents(FIXTURE) }, { "covers/2.jpg", "other" } });
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
            QStringLiteral("^Restore: INSERT INTO main.reading_sessions: .*refused")));
        QCOMPARE(restoreFrom(archive, false), QStringLiteral("Could not replace the library"));
        QCOMPARE(rows(), before);
        QCOMPARE(difference(QJsonDocument(takeSnapshot()).toJson(), snapshot), QString());
        QCOMPARE(storedCovers(), covers);
        QCOMPARE(QDir(dataDir() + QStringLiteral("/safety-backups")).entryList(QDir::Files).size(), 1);

        // Nothing is left attached or open: the next one works.
        QVERIFY(exec(QStringLiteral("DROP TRIGGER refuse")));
        QCOMPARE(restoreFrom(archive, true, false), QStringLiteral("Restored 40 books, 1 covers"));
        QCOMPARE(contents(coverPath(2)), QByteArray("other"));
    }

    // integrity_check may or may not see it; the live tables do not let it in.
    void a_value_the_schema_forbids_is_refused()
    {
        importFixture();
        const QStringList before = rows();
        const QString archive = pack(QStringLiteral("forbidden.zip"),
            { { "library.sqlite", libraryFile({ "PRAGMA ignore_check_constraints = ON",
                                                "UPDATE books SET rating = 9 WHERE id = 1" }) } });
        expectRefusal();
        QVERIFY(!restoreFrom(archive, false).startsWith(QLatin1Char('(')));
        QCOMPARE(rows(), before);
    }

    void without_a_safety_backup_nothing_is_replaced()
    {
        QVERIFY(addBook(QStringLiteral("Solaris")) > 0);
        const QStringList before = rows();
        // A file where the folder should be.
        QVERIFY(QDir().mkpath(dataDir()));
        write(dataDir() + QStringLiteral("/safety-backups"), "");
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Backup failed: cannot write")));
        expectRefusal();
        QCOMPARE(restoreFrom(OLD_ARCHIVE, false), QStringLiteral("Could not make a safety backup"));
        QCOMPARE(rows(), before);
        QVERIFY(storedCovers().isEmpty());
    }

    void a_restore_inside_a_transaction_is_refused()
    {
        QVERIFY(addBook(QStringLiteral("Solaris")) > 0);
        const QStringList before = rows();
        QVERIFY(db().database().transaction());
        expectRefusal();
        QCOMPARE(restoreFrom(OLD_ARCHIVE, false, false), QStringLiteral("Could not replace the library"));
        QVERIFY(db().database().rollback());
        QCOMPARE(rows(), before);
        QVERIFY(!restoreFrom(OLD_ARCHIVE, true, false).startsWith(QLatin1Char('(')));
    }

    // The file could not be detached after it, and would stay for good.
    void an_unfinished_statement_stops_a_restore()
    {
        importFixture();
        const QStringList before = rows();
        {
            QSqlQuery open(db().database());
            QVERIFY(open.exec(QStringLiteral("SELECT id FROM books")) && open.next());
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
                QStringLiteral("^Restore: .*SQL statements in progress")));
            QCOMPARE(restoreFrom(OLD_ARCHIVE, false, false),
                     QStringLiteral("Could not replace the library"));
        }
        QCOMPARE(rows(), before);
        QCOMPARE(restoreFrom(OLD_ARCHIVE, true, false), QStringLiteral("Restored 40 books, 2 covers"));
    }

    void covers_that_cannot_be_copied_are_counted()
    {
        QVERIFY(QDir().mkpath(dataDir()));
        write(dataDir() + QStringLiteral("/restored-covers"), "a file where the folder should be");
        expectRefusal(2);
        QCOMPARE(restoreFrom(OLD_ARCHIVE, true, false),
                 QStringLiteral("Restored 40 books (2 covers could not be restored)"));
        QCOMPARE(coverPath(37), QStringLiteral("/tmp/covers/1.jpg"));
        QVERIFY(QFile::remove(dataDir() + QStringLiteral("/restored-covers")));

        // Of these only the last is a cover of a book that is there.
        const QString archive = pack(QStringLiteral("odd.zip"),
            { { "database.sql", contents(FIXTURE) }, { "covers/notes.txt", "x" }, { "covers/4000.jpg", "x" },
              { "covers/99999999999.jpg", "x" }, { "covers/deeper/5.jpg", "x" }, { "covers/6.jpg", "six" } });
        expectRefusal(2);
        QCOMPARE(restoreFrom(archive, true, false),
                 QStringLiteral("Restored 40 books, 1 covers (3 covers could not be restored)"));
        QCOMPARE(contents(coverPath(6)), QByteArray("six"));
        QCOMPARE(coverPath(5), QString());
    }

    void managers_follow_a_restore_data()
    {
        QTest::addColumn<QString>("missing");
        QTest::addColumn<QStringList>("announced");
        QTest::newRow("never seeded") << "DELETE FROM achievements_unlocked" << QStringList();
        // Earned and recorded, but not announced yet: that is still to come.
        QTest::newRow("a record is missing")
            << "DELETE FROM achievements_unlocked WHERE key IN ('read_1', 'read_10')"
            << QStringList(QStringLiteral("read_5"));
    }

    // The window's connection is made first here, so only the order of the
    // signals can put the managers before it.
    void managers_follow_a_restore()
    {
        QFETCH(QString, missing);
        QFETCH(QStringList, announced);
        importFixture();
        QVERIFY(exec(missing));
        const QString archive = at(QStringLiteral("followed.zip"));
        QVERIFY(!backUp(archive, true).startsWith(QLatin1Char('(')));
        db().disconnect();
        QVERIFY(QFile::remove(Library::filePath()));
        QVERIFY(db().connect());
        const int deleted = addBook(QStringLiteral("Of the old library"));

        BackupManager manager;
        LoanManager loans;
        AchievementManager achievements;
        BookController books;
        StatisticsProvider statistics;
        books.loadBooks();
        QCOMPARE(loans.holderOf(6), QString());
        const int few = achievements.unlockedCount();
        QVERIFY(books.deleteBook(deleted));
        QSignalSpy unlocked(&achievements, &AchievementManager::unlocked);

        int heard = 0;
        connect(&manager, &BackupManager::restoreFinished, this, [&](bool ok) {
            ++heard;
            QVERIFY(ok);
            QCOMPARE(loans.holderOf(6), QStringLiteral("Alex"));
            QVERIFY(achievements.unlockedCount() > few);
            QCOMPARE(books.model()->rowCount(), 40);
            QCOMPARE(statistics.totalBooks(), 40);
        });
        followRestores(manager, loans, achievements, books, statistics);
        QVERIFY(manager.restoreFrom(archive));
        QCOMPARE(heard, 1);

        achievements.recheck();
        QStringList keys;
        for (const QList<QVariant> &signal : unlocked)
            keys << signal.first().toString();
        QCOMPARE(keys, announced);
        QVERIFY(!books.undoDelete());
        QCOMPARE(value(db().database(), QStringLiteral("SELECT count(*) FROM books")).toInt(), 40);
    }

    // Every message for the user has a Polish entry.
    void messages_are_translated()
    {
        const QString code = QString::fromUtf8(
            contents(QStringLiteral(DESKTOP_DIR "/src/backup/backupmanager.cpp")));
        const QString polish = QString::fromUtf8(
            contents(QStringLiteral(DESKTOP_DIR "/qml/theme/translations.js")));
        const QRegularExpression message(QStringLiteral(
            "\"((?:The (?:file|archive|library in)|There (?:is|are)|Could not) [^\"]+)\""));
        int found = 0;
        for (auto it = message.globalMatch(code); it.hasNext(); ++found) {
            const QString key = it.next().captured(1);
            QVERIFY2(polish.contains(QStringLiteral("\"%1\":").arg(key))
                         || polish.contains(QLatin1Char('"') + key + QStringLiteral("%1\":")),
                     qPrintable(key));
        }
        QVERIFY(found > 12);

        // And every reason why an old backup cannot be read.
        const QString importer = QString::fromUtf8(
            contents(QStringLiteral(DESKTOP_DIR "/src/backup/dumpimporter.cpp")));
        const QRegularExpression reason(QStringLiteral(
            "\"(?:line %1: )?((?:[Tt]he (?:backup|data|table|value)|there is|a (?:COPY|row)|%1 values|another) [^\"]+)\""));
        found = 0;
        for (auto it = reason.globalMatch(importer); it.hasNext(); ++found) {
            const QString key = it.next().captured(1);
            QVERIFY2(polish.contains(QStringLiteral("\"%1\":").arg(key)), qPrintable(key));
        }
        QCOMPARE(found, 14);
    }
};

int main(int argc, char *argv[])
{
    // Restoring writes covers and safety backups into the application's directory,
    // so the home folder is a temporary one. The second name is the one macOS
    // goes by, and it is read only once.
    QTemporaryDir home;
    qputenv("HOME", QFile::encodeName(home.path()));
    qputenv("CFFIXED_USER_HOME", QFile::encodeName(home.path()));
    QCoreApplication app(argc, argv);
    // tests/run-db-tests.sh names it; without that this would be the user's library.
    if (qEnvironmentVariableIsEmpty("BOOKWORM_DB_FILE"))
        qFatal("Run through tests/run-db-tests.sh");
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    // The application's own names, which tell a downloaded cover from a chosen one.
    QCoreApplication::setOrganizationName(QStringLiteral("sqtx"));
    QCoreApplication::setApplicationName(QStringLiteral("BookWorm-tst_backup"));

    if (!home.isValid() || !dataDir().startsWith(home.path() + QLatin1Char('/')))
        qFatal("The application data directory is not a temporary one: %s", qPrintable(dataDir()));

    TestBackup test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_backup.moc"
