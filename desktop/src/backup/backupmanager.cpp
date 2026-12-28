#include "backupmanager.h"

#include "../database/databasemanager.h"
#include "../database/library.h"
#include "../database/transaction.h"
#include "../constants.h"
#include "../sync/syncrepository.h"
#include "dumpimporter.h"

#include <filesystem>
#include <system_error>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QUuid>

namespace Library = BookWorm::Library;

namespace {
const QString LIBRARY_ENTRY = QStringLiteral("library.sqlite");
const QString DUMP_ENTRY = QStringLiteral("database.sql");
const QString MANIFEST_ENTRY = QStringLiteral("manifest.json");

// Runs a tool to its end. `output` gets what it printed, `error` why it failed.
bool run(const QString &program, const QStringList &arguments, const QString &directory,
         QString *error, QByteArray *output = nullptr)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.start(program, arguments);
    // Generous: the covers of a large library take a while.
    if (!process.waitForFinished(120000)) {
        *error = program + QStringLiteral(": ") + process.errorString();
        process.kill();
        process.waitForFinished();
        return false;
    }
    const QByteArray printed = process.readAllStandardOutput();
    if (output)
        *output = printed;
    if (process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0)
        return true;
    // unzip reports some of its errors on stdout.
    QString said = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (said.isEmpty())
        said = QString::fromUtf8(printed).trimmed();
    *error = QStringLiteral("%1 exited with %2: %3").arg(program).arg(process.exitCode()).arg(said);
    return false;
}

// -1 when the table cannot be counted.
qint64 rowCount(const QSqlDatabase &db, const QString &table)
{
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("SELECT count(*) FROM ") + table) || !q.next())
        return -1;
    return q.value(0).toLongLong();
}

// What integrity_check found; empty when nothing.
QString damage(const QSqlDatabase &db)
{
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("PRAGMA integrity_check")) || !q.next())
        return QStringLiteral("integrity check did not run: ") + q.lastError().text();
    const QString found = q.value(0).toString();
    return found == QStringLiteral("ok") ? QString() : QStringLiteral("integrity check failed: ") + found;
}

// Why the copy does not hold the library; empty when it does.
QString checkCopy(const QString &path, const QSqlDatabase &live)
{
    const QString name = QStringLiteral("backup-check");
    QString wrong;
    {
        // Read-only, and not through Library::open(), which writes.
        QSqlDatabase copy = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        copy.setDatabaseName(path);
        copy.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        if (!copy.open()) {
            wrong = copy.lastError().text();
        } else {
            wrong = damage(copy);
            for (const QString &table : Library::TABLES) {
                if (!wrong.isEmpty())
                    break;
                const qint64 rows = rowCount(copy, table);
                if (rows < 0 || rows != rowCount(live, table))
                    wrong = QStringLiteral("%1 differs from the library").arg(table);
            }
        }
    }
    QSqlDatabase::removeDatabase(name);
    return wrong;
}

// Looks at what is in the finished archive, not at what was put into it.
QString checkArchive(const QString &archive, int expectedCovers, const QString &directory,
                     const QSqlDatabase &live)
{
    QString error;
    // Reads every entry and checks its CRC: the listing below has names only.
    if (!run(QStringLiteral("/usr/bin/unzip"), { QStringLiteral("-tqq"), archive }, directory, &error))
        return error;

    QByteArray listing;
    if (!run(QStringLiteral("/usr/bin/unzip"), { QStringLiteral("-Z1"), archive }, directory, &error,
             &listing))
        return error;

    const QStringList names = QString::fromUtf8(listing).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (!names.contains(LIBRARY_ENTRY) || !names.contains(MANIFEST_ENTRY))
        return QStringLiteral("the library or the manifest is not in the archive");

    int covers = 0;
    for (const QString &name : names) {
        if (name.startsWith(QStringLiteral("covers/")) && !name.endsWith(QLatin1Char('/')))
            ++covers;
    }
    if (covers != expectedCovers)
        return QStringLiteral("%1 covers in the archive, expected %2").arg(covers).arg(expectedCovers);

    if (!run(QStringLiteral("/usr/bin/unzip"),
             { QStringLiteral("-q"), archive, LIBRARY_ENTRY, QStringLiteral("-d"), directory },
             directory, &error))
        return error;

    return checkCopy(directory + QLatin1Char('/') + LIBRARY_ENTRY, live);
}

// A connection of its own to a file in a temporary directory, gone with the
// object. Never for the live library: closing it would drop that one's locks.
struct Connection
{
    const QString name = QUuid::createUuid().toString();
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);

    Connection() = default;
    Connection(const Connection &) = delete;
    Connection &operator=(const Connection &) = delete;
    ~Connection()
    {
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
    }
};

// The message for the user goes to `error`, the detail to the log.
bool refuse(QString *error, const QString &message, const QString &detail = QString())
{
    qWarning().noquote() << "Restore:" << (detail.isEmpty() ? message : detail);
    *error = message;
    return false;
}

const QString DAMAGED = QStringLiteral("The library in the archive is damaged");
// Followed by the reason.
const QString OLD_UNREADABLE =
    QStringLiteral("Could not read the backup from version 1.9 or earlier. Reason: ");
const QString NEWER =
    QStringLiteral("The library in the archive was saved by a newer version of BookWorm");

QString localPath(const QString &path)
{
    return path.startsWith(QStringLiteral("file://")) ? QUrl(path).toLocalFile() : path;
}

QStringList columnsOf(const QSqlDatabase &db, const QString &table)
{
    QStringList columns;
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("PRAGMA main.table_info(%1)").arg(table)))
        return {};
    while (q.next())
        columns << q.value(1).toString();
    return columns;
}

// What is wrong with a library file nobody has opened yet; empty when nothing is.
// Library::open() alone would make a new library out of an empty file.
QString checkUnpacked(const QString &path, bool *newer)
{
    Connection file;
    file.db.setDatabaseName(path);
    if (!file.db.open())
        return file.db.lastError().text();
    QSqlQuery q(file.db);
    if (!q.exec(QStringLiteral("PRAGMA user_version")) || !q.next())
        return QStringLiteral("no version: ") + q.lastError().text();
    const int version = q.value(0).toInt();
    *newer = version > Library::SCHEMA_VERSION;
    if (*newer || version < 1)
        return QStringLiteral("a library of version %1").arg(version);
    q.finish();
    return damage(file.db);
}

// Why a library of the current schema cannot take the live one's place.
QString checkBuilt(const QSqlDatabase &built, const QSqlDatabase &live)
{
    const QString damaged = damage(built);
    if (!damaged.isEmpty())
        return damaged;
    for (const QString &table : Library::TABLES) {
        const QStringList present = columnsOf(built, table);
        for (const QString &column : columnsOf(live, table)) {
            if (!present.contains(column))
                return QStringLiteral("%1.%2 is not there").arg(table, column);
        }
    }
    QSqlQuery q(built);
    if (!q.exec(QStringLiteral("PRAGMA foreign_key_check")))
        return QStringLiteral("foreign key check did not run: ") + q.lastError().text();
    if (q.next())
        return QStringLiteral("a row of %1 belongs to nothing").arg(q.value(0).toString());
    return QString();
}

// The covers in an unpacked archive, by the names copyCovers() gives them.
QFileInfoList coverFiles(const QString &unpackedDir)
{
    return QDir(unpackedDir + QStringLiteral("/covers")).entryInfoList(QDir::Files, QDir::Name);
}

// The names that covers downloaded by sync had, by their names in the archive.
// Sync knows them by where they are: in "covers" of BookWorm's own data, of any
// user, on any Mac. The manifest may say anything, so only a plain name counts.
QHash<QString, QString> downloadedCovers(const QString &unpackedDir)
{
    static const QRegularExpression form(
        QStringLiteral("/%1/%2(?:-[^/]+)?/covers/([A-Za-z0-9_-][A-Za-z0-9._-]*)\\z")
            .arg(QLatin1String(BookWorm::Config::APP_ORG), QLatin1String(BookWorm::Config::APP_NAME)));
    QHash<QString, QString> names;
    QFile manifest(unpackedDir + QLatin1Char('/') + MANIFEST_ENTRY);
    if (!manifest.open(QIODevice::ReadOnly))
        return names;
    const QJsonArray covers = QJsonDocument::fromJson(manifest.readAll()).object()
                                  .value(QStringLiteral("covers")).toArray();
    for (const QJsonValue &cover : covers) {
        const QRegularExpressionMatch match =
            form.match(cover[QStringLiteral("originalPath")].toString());
        if (match.hasMatch())
            names.insert(cover[QStringLiteral("archivedName")].toString(), match.captured(1));
    }
    return names;
}

bool holds(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.readAll() == bytes;
}

} // namespace

BackupManager::BackupManager(QObject *parent)
    : QObject(parent)
{
}

// <AppDataLocation>/safety-backups. Created on demand so a fresh install has
// somewhere to put the pre-restore safety copy without a separate setup step.
QString BackupManager::safetyBackupDir() const
{
    const QString base =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString dir = base + QStringLiteral("/safety-backups");
    QDir().mkpath(dir);
    return dir;
}

// Covers are named by book id so per-year duplicates cannot overwrite each other.
// A missing source file is recorded, not fatal — a broken image path must not cost
// the user their library. A file that is there and cannot be copied is fatal: the
// new archive would replace one that may still hold it.
bool BackupManager::copyCovers(const QString &coversDir, QVariantList *entries, int *missing,
                               QString *uncopied, QString *error)
{
    if (!QDir().mkpath(coversDir)) {
        // Without this check every copy below fails and all covers get reported as
        // "missing", which reads like broken image paths rather than the real cause.
        *error = QStringLiteral("cannot create ") + coversDir;
        return false;
    }
    *missing = 0;

    QSqlQuery q(DatabaseManager::instance().database());
    if (!q.exec("SELECT id, cover_image_path FROM books "
                "WHERE cover_image_path IS NOT NULL AND cover_image_path <> ''")) {
        *error = q.lastError().text();
        return false;
    }

    while (q.next()) {
        const int bookId = q.value(0).toInt();
        QString sourcePath = q.value(1).toString();
        if (sourcePath.startsWith(QStringLiteral("file://")))
            sourcePath = QUrl(sourcePath).toLocalFile();

        QVariantMap entry;
        entry["bookId"]       = bookId;
        entry["originalPath"] = sourcePath;

        // Not QFileInfo: it also says "does not exist" when it may not look.
        std::error_code statError;
        const std::filesystem::file_status status =
            std::filesystem::status(std::filesystem::path(sourcePath.toStdString()), statError);
        if (status.type() != std::filesystem::file_type::not_found && statError) {
            *uncopied = sourcePath;
            *error = QString::fromStdString(statError.message());
            return false;
        }
        if (!std::filesystem::is_regular_file(status)) {
            entry["archived"] = false;
            ++(*missing);
            entries->append(entry);
            continue;
        }

        const QString suffix = QFileInfo(sourcePath).suffix().toLower();
        const QString archivedName = suffix.isEmpty()
            ? QString::number(bookId)
            : QStringLiteral("%1.%2").arg(bookId).arg(suffix);
        QFile source(sourcePath);
        if (!source.copy(coversDir + QLatin1Char('/') + archivedName)) {
            *uncopied = sourcePath;
            *error = source.errorString();
            return false;
        }

        entry["archived"]     = true;
        entry["archivedName"] = archivedName;
        entries->append(entry);
    }

    // next() is also false when reading fails half way.
    if (q.lastError().isValid()) {
        *error = q.lastError().text();
        return false;
    }
    return true;
}

bool BackupManager::writeManifest(const QString &path, const QVariantList &covers, int missing)
{
    QVariantMap manifest;
    manifest["app"]           = QStringLiteral("BookWorm");
    // 2: the library is a SQLite file. Archives without it hold a PostgreSQL dump.
    manifest["format"]        = 2;
    manifest["createdAt"]     = QDateTime::currentDateTime().toString(Qt::ISODate);
    manifest["coversTotal"]   = covers.size();
    manifest["coversMissing"] = missing;
    manifest["covers"]        = covers;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "writeManifest could not open" << path;
        return false;
    }

    const QByteArray json = QJsonDocument::fromVariant(manifest).toJson(QJsonDocument::Indented);
    if (file.write(json) != json.size() || !file.flush()) {
        qWarning() << "writeManifest could not write" << path << ":" << file.errorString();
        return false;
    }
    return true;
}

bool BackupManager::backupTo(const QString &filePath)
{
    const QString destination = localPath(filePath);

    // The message is for the user, the detail for the log.
    const auto failed = [this](const QString &message, const QString &detail = QString()) {
        if (!detail.isEmpty())
            qWarning().noquote() << "Backup failed:" << detail;
        emit backupFinished(false, message);
        return false;
    };

    QTemporaryDir temp;
    const QString staging = temp.filePath(QStringLiteral("bookworm-backup"));
    const QString check = temp.filePath(QStringLiteral("check"));
    if (!temp.isValid() || !QDir().mkpath(staging) || !QDir().mkpath(check))
        return failed(QStringLiteral("Could not create a temporary directory"));

    // 1. A consistent copy of the library, in one file. SQLite refuses while a
    // query is unfinished or a transaction open.
    const QSqlDatabase db = DatabaseManager::instance().database();
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("VACUUM INTO ?"));
        q.addBindValue(staging + QLatin1Char('/') + LIBRARY_ENTRY);
        if (!q.exec())
            return failed(QStringLiteral("Could not copy the library"), q.lastError().text());
    }

    // 2. Covers
    QVariantList coverEntries;
    int missingCovers = 0;
    QString uncopied;
    QString error;
    if (!copyCovers(staging + QStringLiteral("/covers"), &coverEntries, &missingCovers,
                    &uncopied, &error)) {
        if (uncopied.isEmpty())
            return failed(QStringLiteral("Could not read cover paths"), error);
        return failed(QStringLiteral("Could not copy the cover ") + uncopied,
                      QStringLiteral("cover %1: %2").arg(uncopied, error));
    }

    // 3. Manifest
    if (!writeManifest(staging + QLatin1Char('/') + MANIFEST_ENTRY, coverEntries, missingCovers))
        return failed(QStringLiteral("Could not write the manifest"));

    // 4. Zip. Run from inside the staging directory so archive paths stay relative.
    const QString stagedZip = temp.filePath(QStringLiteral("backup.zip"));
    if (!run(QStringLiteral("/usr/bin/zip"),
             { QStringLiteral("-r"), QStringLiteral("-q"), stagedZip, QStringLiteral(".") }, staging,
             &error))
        return failed(QStringLiteral("Could not create the archive"), error);

    // 5. Verify before it reaches the destination
    const int covers = coverEntries.size() - missingCovers;
    const QString wrong = checkArchive(stagedZip, covers, check, db);
    if (!wrong.isEmpty())
        return failed(QStringLiteral("The archive failed its check"), wrong);

    // 6. Move into place. A ".part" file next to the destination first: the
    // temporary directory may be on another volume, and a copy that fails half
    // way must not touch a good archive. The rename then replaces it at once,
    // where QFile::rename would need the old one removed first.
    const QString partPath = destination + QStringLiteral(".part");
    QFile::remove(partPath);
    QFile staged(stagedZip);
    error.clear();
    if (!staged.copy(partPath)) {
        error = staged.errorString();
    } else if (QFileInfo(partPath).size() != staged.size()) {
        error = QStringLiteral("%1 of %2 bytes arrived")
                    .arg(QFileInfo(partPath).size()).arg(staged.size());
    } else {
        std::error_code renameError;
        std::filesystem::rename(std::filesystem::path(partPath.toStdString()),
                                std::filesystem::path(destination.toStdString()), renameError);
        if (renameError)
            error = QString::fromStdString(renameError.message());
    }
    if (!error.isEmpty()) {
        QFile::remove(partPath);
        return failed(QStringLiteral("Could not write to ") + destination,
                      QStringLiteral("cannot write %1: %2").arg(partPath, error));
    }

    QString message = QStringLiteral("Backup saved: %1 covers").arg(covers);
    if (missingCovers > 0)
        message += QStringLiteral(", %1 missing").arg(missingCovers);

    emit backupFinished(true, message);
    return true;
}

QVariantMap BackupManager::inspectArchive(const QString &filePath)
{
    QVariantMap result = { { "valid", false }, { "error", QString() }, { "bookCount", 0 },
                           { "hasCovers", false } };
    QTemporaryDir temp;
    const QString built = temp.filePath(QStringLiteral("built.sqlite"));
    QString error;
    qint64 books = 0;
    if (!unpack(localPath(filePath), temp.path(), &error)
        || !buildLibrary(temp.filePath(QStringLiteral("content")), built, &books, &error)) {
        result["error"] = error;
        return result;
    }

    result["valid"]     = true;
    result["bookCount"] = int(books);
    result["hasCovers"] = !coverFiles(temp.filePath(QStringLiteral("content"))).isEmpty();
    return result;
}

bool BackupManager::restoreFrom(const QString &filePath, bool withSafetyBackup)
{
    emit restoreStarted();
    QString message;
    const bool ok = restore(localPath(filePath), withSafetyBackup, &message);
    if (ok)
        emit libraryReplaced();
    emit restoreFinished(ok, message);
    return ok;
}

bool BackupManager::restore(const QString &filePath, bool withSafetyBackup, QString *message)
{
    // 1. The whole library from the archive, in a temporary file. Anything wrong
    // with the archive shows here, before the live library is involved.
    QTemporaryDir temp;
    const QString content = temp.filePath(QStringLiteral("content"));
    const QString built = temp.filePath(QStringLiteral("built.sqlite"));
    qint64 books = 0;
    if (!unpack(filePath, temp.path(), message) || !buildLibrary(content, built, &books, message))
        return false;

    // 2. The way back. Milliseconds, so that two restores never share a name.
    QString safetyPath;
    if (withSafetyBackup) {
        safetyPath = safetyBackupDir() + QStringLiteral("/before-restore-%1.zip")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")));
        if (!backupTo(safetyPath))
            return refuse(message, QStringLiteral("Could not make a safety backup"));
    }

    // 3. The library, in one transaction.
    if (!replaceContents(built, message))
        return false;

    // 4. The covers. From here on it can no longer fail.
    int covers = 0;
    int failedCovers = 0;
    restoreCovers(content, &covers, &failedCovers);

    *message = QStringLiteral("Restored %1 books").arg(books);
    if (covers > 0)
        *message += QStringLiteral(", %1 covers").arg(covers);
    if (failedCovers > 0)
        *message += QStringLiteral(" (%1 covers could not be restored)").arg(failedCovers);
    if (withSafetyBackup)
        *message += QStringLiteral(". Safety backup saved to ") + safetyPath;
    return true;
}

// Unpacks what a restore needs into <directory>/content. The archive may come from
// anywhere, so nothing in it may lead out of there.
bool BackupManager::unpack(const QString &archive, const QString &directory, QString *error)
{
    const QString content = directory + QStringLiteral("/content");
    // unzip would take a name such as "library [1].zip" for a pattern, and could
    // open another file. This name has nothing to interpret.
    const QString zip = directory + QStringLiteral("/archive.zip");
    if (directory.isEmpty() || !QDir().mkpath(content)
        || !QFile::link(QFileInfo(archive).absoluteFilePath(), zip))
        return refuse(error, QStringLiteral("Could not create a temporary directory"));

    const QString unzip = QStringLiteral("/usr/bin/unzip");
    QString why;
    QByteArray listing;
    if (!run(unzip, { QStringLiteral("-Z1"), zip }, directory, &why, &listing))
        return refuse(error, QStringLiteral("The file is not a readable ZIP archive"), why);

    const QString foreign = QStringLiteral("The archive is not a BookWorm backup");
    QStringList wanted;
    const QStringList names = QString::fromUtf8(listing).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &name : names) {
        // unzip leaves such parts out by itself. No backup has them, though.
        const QString path = QString(name).replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (path.startsWith(QLatin1Char('/'))
            || path.split(QLatin1Char('/')).contains(QStringLiteral("..")))
            return refuse(error, foreign, QStringLiteral("the archive has an entry that leads out of it"));
        const QString pattern = name.startsWith(QStringLiteral("covers/")) && !name.endsWith(QLatin1Char('/'))
            ? QStringLiteral("covers/*") : name;
        if ((pattern == LIBRARY_ENTRY || pattern == DUMP_ENTRY || pattern == MANIFEST_ENTRY
             || pattern == QStringLiteral("covers/*"))
            && !wanted.contains(pattern))
            wanted << pattern;
    }
    // Without a name unzip would unpack everything.
    if (wanted.isEmpty())
        return refuse(error, QStringLiteral("There is no library in the archive"));

    if (!run(unzip, QStringList{ QStringLiteral("-q"), QStringLiteral("-o"), zip } + wanted
                        + QStringList{ QStringLiteral("-d"), content }, directory, &why))
        return refuse(error, QStringLiteral("The archive could not be unpacked"), why);

    // Reading through a link would read a file from outside the archive.
    QDirIterator it(content, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (it.nextFileInfo().isSymLink())
            return refuse(error, foreign, QStringLiteral("the archive has a link in it"));
    }
    return true;
}

bool BackupManager::buildLibrary(const QString &unpackedDir, const QString &outPath, qint64 *books,
                                 QString *error)
{
    const QString file = unpackedDir + QLatin1Char('/') + LIBRARY_ENTRY;
    const QString dump = unpackedDir + QLatin1Char('/') + DUMP_ENTRY;
    const bool hasFile = QFileInfo(file).isFile();
    const bool hasDump = QFileInfo(dump).isFile();
    if (!hasFile && !hasDump)
        return refuse(error, QStringLiteral("There is no library in the archive"));
    // Which one is meant cannot be told.
    if (hasFile && hasDump)
        return refuse(error, QStringLiteral("There are two libraries in the archive"));

    if (hasFile) {
        if (!QFile::copy(file, outPath)
            || !QFile::setPermissions(outPath, QFile::ReadOwner | QFile::WriteOwner))
            return refuse(error, QStringLiteral("The archive could not be unpacked"),
                          QStringLiteral("cannot copy ") + file);
        bool newer = false;
        const QString wrong = checkUnpacked(outPath, &newer);
        if (!wrong.isEmpty())
            return refuse(error, newer ? NEWER : DAMAGED, wrong);
    }

    // An old backup may be the only copy of a library, so its message says what is
    // wrong. The reasons name tables and columns, and nothing that is in them.
    const auto failed = [hasDump, error](const QString &why) {
        return refuse(error, hasDump ? OLD_UNREADABLE + why : DAMAGED, why);
    };

    Connection built;
    QString why;
    const Library::OpenResult opened = Library::open(built.db, outPath, &why);
    if (opened == Library::OpenResult::TooNew)
        return refuse(error, NEWER, why);
    if (opened != Library::OpenResult::Ok || (hasDump && !DumpImporter::import(dump, built.db, &why)))
        return failed(why);
    why = checkBuilt(built.db, DatabaseManager::instance().database());
    if (!why.isEmpty())
        return failed(why);
    // Counted here, where it may still fail.
    *books = rowCount(built.db, QStringLiteral("books"));
    return *books >= 0 || failed(QStringLiteral("the books cannot be counted"));
}

bool BackupManager::replaceContents(const QString &builtPath, QString *error)
{
    const QString message = QStringLiteral("Could not replace the library");
    const QSqlDatabase db = DatabaseManager::instance().database();

    // Through the one connection there is. Inside a transaction the file could not
    // be detached again.
    {
        QSqlQuery q(db);
        if (!q.exec(QStringLiteral("BEGIN")) || !q.exec(QStringLiteral("COMMIT")))
            return refuse(error, message, q.lastError().text());
        q.prepare(QStringLiteral("ATTACH DATABASE ? AS restored"));
        q.addBindValue(builtPath);
        if (!q.exec())
            return refuse(error, message, q.lastError().text());
    }
    // Declared before the transaction, so it runs after that has ended.
    const auto detach = qScopeGuard([&db] {
        QSqlQuery q(db);
        if (!q.exec(QStringLiteral("DETACH DATABASE restored")))
            qWarning() << "Restore: cannot detach:" << q.lastError().text();
    });

    // Nor could it with a query unfinished somewhere. VACUUM refuses to run beside
    // one, and to the temporary file it does no harm.
    {
        QSqlQuery q(db);
        if (!q.exec(QStringLiteral("VACUUM restored")))
            return refuse(error, message, q.lastError().text());
    }

    BookWorm::Transaction transaction(db);
    if (!transaction)
        return refuse(error, message);

    QStringList statements;
    for (const QString &table : Library::TABLES)
        statements.prepend(QStringLiteral("DELETE FROM main.") + table);
    for (const QString &table : Library::TABLES) {
        const QStringList columns = columnsOf(db, table);
        // The hash of a cover becomes a part of a path and of an address.
        const QStringList values = QStringList(columns).replaceInStrings(
            QRegularExpression(QStringLiteral("\\Acover_hash\\z")),
            QStringLiteral("CASE WHEN length(cover_hash) = 64 "
                           "AND cover_hash NOT GLOB '*[^0-9a-f]*' THEN cover_hash END"));
        statements << QStringLiteral("INSERT INTO main.%1 (%2) SELECT %3 FROM restored.%1 ORDER BY rowid")
                          .arg(table, columns.join(QStringLiteral(", ")), values.join(QStringLiteral(", ")));
    }
    for (const QString &sql : std::as_const(statements)) {
        QSqlQuery q(db);
        if (!q.exec(sql))
            return refuse(error, message, sql.section(QLatin1Char(' '), 0, 2) + QStringLiteral(": ")
                                              + q.lastError().text());
    }
    return transaction.commit() || refuse(error, message);
}

void BackupManager::restoreCovers(const QString &unpackedDir, int *restored, int *failed)
{
    *restored = 0;
    *failed = 0;
    const QFileInfoList files = coverFiles(unpackedDir);
    if (files.isEmpty())
        return;

    // A cover keeps what it means to sync. One the user chose is uploaded when it
    // changes, and never replaced. One that sync downloaded is recognised by its
    // folder and name: it is never uploaded, and replaced when the name is not
    // the hash the book has.
    const QString chosenDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/restored-covers");
    const QHash<QString, QString> downloaded = downloadedCovers(unpackedDir);

    // The files first. A name of our own has the contents in it, so a cover that
    // is already there is never written over, and the window shows no stale picture.
    QList<QPair<int, QString>> copied;
    for (const QFileInfo &info : files) {
        // copyCovers() leaves out the extension of a file that has none.
        static const QRegularExpression form(QStringLiteral("\\A([1-9]\\d*)(?:\\.([^.]+))?\\z"));
        const QRegularExpressionMatch match = form.match(info.fileName());
        bool isId = false;
        const int bookId = match.captured(1).toInt(&isId);
        QFile source(info.filePath());
        if (!isId || !source.open(QIODevice::ReadOnly)) {
            qWarning() << "Restore: cannot use the cover" << info.fileName();
            continue;
        }
        const QByteArray bytes = source.readAll();
        const QString hash = QString::fromLatin1(
            QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex().left(16));
        // The window makes an address of the path, so no signs that mean something there.
        static const QRegularExpression plain(QStringLiteral("\\A[A-Za-z0-9]{1,16}\\z"));
        const QString suffix = match.captured(2);
        const QString ownName = QStringLiteral("%1-%2").arg(bookId).arg(hash)
            + (plain.match(suffix).hasMatch() ? QLatin1Char('.') + suffix : QString());

        const QString originalName = downloaded.value(info.fileName());
        const QDir directory(originalName.isEmpty() ? chosenDir : SyncRepository::coverDir());
        QString path = directory.filePath(originalName.isEmpty() ? ownName : originalName);
        if (!originalName.isEmpty() && QFileInfo::exists(path) && !holds(path, bytes))
            path = directory.filePath(ownName);
        if (!holds(path, bytes)) {
            // In one step, so that half a picture never carries the name.
            QSaveFile target(path);
            if (source.error() != QFile::NoError || !directory.mkpath(QStringLiteral("."))
                || !target.open(QIODevice::WriteOnly)
                || target.write(bytes) != bytes.size() || !target.commit()) {
                qWarning().noquote() << "Restore: cannot copy the cover" << info.fileName() << "-"
                                     << (source.error() ? source.errorString() : target.errorString());
                continue;
            }
        }
        copied.append({ bookId, path });
    }

    // Then the books, whose times stay as they are: the library is shown in the
    // order of updated_at. A trigger has moved it, so it is put back.
    const QSqlDatabase db = DatabaseManager::instance().database();
    BookWorm::Transaction transaction(db);
    int pointed = 0;
    bool ok = bool(transaction);
    for (const auto &[bookId, path] : std::as_const(copied)) {
        if (!ok)
            break;
        QSqlQuery q(db);
        q.prepare(QStringLiteral("SELECT updated_at FROM books WHERE id = ?"));
        q.addBindValue(bookId);
        ok = q.exec();
        if (!ok || !q.next())
            continue;
        const QString updatedAt = q.value(0).toString();
        q.finish();

        q.prepare(QStringLiteral("UPDATE books SET cover_image_path = ? WHERE id = ?"));
        q.addBindValue(path);
        q.addBindValue(bookId);
        if (!q.exec()) {
            qWarning() << "Restore: cover of book" << bookId << ":" << q.lastError().text();
            ok = BookWorm::isRefusal(q.lastError());
            continue;
        }
        q.prepare(QStringLiteral("UPDATE books SET updated_at = ? WHERE id = ?"));
        q.addBindValue(updatedAt);
        q.addBindValue(bookId);
        ok = q.exec();
        if (ok)
            ++pointed;
    }
    if (!ok || !transaction.commit()) {
        qWarning() << "Restore: the books could not be pointed at their covers";
        pointed = 0;
    }
    *restored = pointed;
    *failed = int(files.size()) - pointed;
}
