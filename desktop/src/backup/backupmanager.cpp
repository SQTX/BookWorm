#include "backupmanager.h"

#include "../database/databasemanager.h"
#include "../database/library.h"

#include <filesystem>
#include <system_error>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>

namespace Library = BookWorm::Library;

namespace {
const QString UNAVAILABLE = QStringLiteral("Not available in this build");
const QString LIBRARY_ENTRY = QStringLiteral("library.sqlite");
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
            QSqlQuery q(copy);
            if (!q.exec(QStringLiteral("PRAGMA integrity_check")) || !q.next())
                wrong = QStringLiteral("integrity check did not run: ") + q.lastError().text();
            else if (q.value(0).toString() != QStringLiteral("ok"))
                wrong = QStringLiteral("integrity check failed: ") + q.value(0).toString();
            q.finish();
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
    QString destination = filePath;
    if (destination.startsWith(QStringLiteral("file://")))
        destination = QUrl(destination).toLocalFile();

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

QVariantMap BackupManager::inspectArchive(const QString &)
{
    return { { "valid", false }, { "error", UNAVAILABLE }, { "bookCount", 0 }, { "hasCovers", false } };
}

bool BackupManager::restoreFrom(const QString &)
{
    emit restoreFinished(false, UNAVAILABLE);
    return false;
}

// Archived covers are named "<bookId>.<ext>" by copyCovers() in backupTo(), so the
// book id can be recovered from the file name alone without reading the manifest.
void BackupManager::restoreCoversFromArchive(const QString &unpackedDir, int *restored, int *failed)
{
    *restored = 0;
    *failed = 0;

    const QString coversSrcDir = unpackedDir + QStringLiteral("/covers");
    QDir srcDir(coversSrcDir);
    if (!srcDir.exists())
        return; // Archive had no covers section; that is not a failure.

    const QString coversDestDir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/covers");
    if (!QDir().mkpath(coversDestDir)) {
        qWarning() << "restoreCoversFromArchive could not create" << coversDestDir;
        *failed = srcDir.entryList(QDir::Files).size();
        return;
    }

    const QSqlDatabase db = DatabaseManager::instance().database();
    const QStringList entries = srcDir.entryList(QDir::Files, QDir::Name);

    for (const QString &fileName : entries) {
        const int dot = fileName.lastIndexOf(QLatin1Char('.'));
        const QString stem = dot >= 0 ? fileName.left(dot) : fileName;

        bool ok = false;
        const int bookId = stem.toInt(&ok);
        if (!ok) {
            qWarning() << "restoreCoversFromArchive: unexpected file name" << fileName;
            ++(*failed);
            continue;
        }

        const QString destPath = coversDestDir + QLatin1Char('/') + fileName;
        QFile::remove(destPath); // Overwrite anything left behind by a previous restore.
        if (!QFile::copy(coversSrcDir + QLatin1Char('/') + fileName, destPath)) {
            qWarning() << "restoreCoversFromArchive could not copy" << fileName;
            ++(*failed);
            continue;
        }

        QSqlQuery q(db);
        q.prepare(QStringLiteral("UPDATE books SET cover_image_path = :path WHERE id = :id"));
        q.bindValue(QStringLiteral(":path"), destPath);
        q.bindValue(QStringLiteral(":id"), bookId);
        if (!q.exec()) {
            qWarning() << "restoreCoversFromArchive UPDATE failed for book" << bookId
                       << ":" << q.lastError().text();
            ++(*failed);
            continue;
        }

        ++(*restored);
    }
}
