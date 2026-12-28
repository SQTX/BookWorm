#include "backupmanager.h"

#include "../database/databasemanager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUrl>

namespace {
const QString UNAVAILABLE = QStringLiteral("Not available in this build");
}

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
// the user their library.
bool BackupManager::copyCovers(const QString &coversDir, QVariantList *entries, int *missing)
{
    if (!QDir().mkpath(coversDir)) {
        // Without this check every copy below fails and all covers get reported as
        // "missing", which reads like broken image paths rather than the real cause.
        qWarning() << "copyCovers could not create" << coversDir;
        return false;
    }
    *missing = 0;

    QSqlQuery q(DatabaseManager::instance().database());
    if (!q.exec("SELECT id, cover_image_path FROM books "
                "WHERE cover_image_path IS NOT NULL AND cover_image_path <> ''")) {
        qWarning() << "copyCovers query failed:" << q.lastError().text();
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

        const QFileInfo info(sourcePath);
        if (!info.exists() || !info.isFile()) {
            entry["archived"] = false;
            ++(*missing);
            entries->append(entry);
            continue;
        }

        const QString suffix = info.suffix().toLower();
        const QString archivedName = suffix.isEmpty()
            ? QString::number(bookId)
            : QStringLiteral("%1.%2").arg(bookId).arg(suffix);
        if (!QFile::copy(sourcePath, coversDir + QLatin1Char('/') + archivedName)) {
            entry["archived"] = false;
            ++(*missing);
            entries->append(entry);
            continue;
        }

        entry["archived"]     = true;
        entry["archivedName"] = archivedName;
        entries->append(entry);
    }

    return true;
}

bool BackupManager::writeManifest(const QString &path, const QVariantList &covers, int missing)
{
    QVariantMap manifest;
    manifest["app"]           = QStringLiteral("BookWorm");
    manifest["createdAt"]     = QDateTime::currentDateTime().toString(Qt::ISODate);
    manifest["coversTotal"]   = covers.size();
    manifest["coversMissing"] = missing;
    manifest["covers"]        = covers;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "writeManifest could not open" << path;
        return false;
    }

    file.write(QJsonDocument::fromVariant(manifest).toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

bool BackupManager::backupTo(const QString &)
{
    emit backupFinished(false, UNAVAILABLE);
    return false;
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
