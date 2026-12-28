#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class BackupManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit BackupManager(QObject *parent = nullptr);

    // Backup and restore worked on PostgreSQL and are being rebuilt for the library
    // file. Until then all three fail and touch nothing. The two paths are what the
    // interface asks before offering them: empty means unavailable.
    Q_INVOKABLE QString pgDumpPath() const { return QString(); }
    Q_INVOKABLE QString psqlPath() const { return QString(); }

    // Directory the app writes safety backups into. Created on demand.
    Q_INVOKABLE QString safetyBackupDir() const;

    // Emits backupFinished with a message describing what happened, and returns the
    // same success value.
    Q_INVOKABLE bool backupTo(const QString &filePath);

    // What an archive holds. Returns:
    //   valid (bool), error (QString), bookCount (int), hasCovers (bool)
    Q_INVOKABLE QVariantMap inspectArchive(const QString &filePath);

    // Replaces the library with the archive's contents. Emits restoreFinished.
    Q_INVOKABLE bool restoreFrom(const QString &filePath);

signals:
    void backupFinished(bool ok, const QString &message);
    void restoreFinished(bool ok, const QString &message);

private:
    bool copyCovers(const QString &coversDir, QVariantList *entries, int *missing);
    bool writeManifest(const QString &path, const QVariantList &covers, int missing);
    // Copies each covers/<id>.<ext> found under unpackedDir into
    // <AppDataLocation>/covers and points the matching book at it. Never aborts on a
    // per-file failure — the database is already restored by the time this runs, so a
    // bad cover must only be counted, not allowed to look like the whole restore failed.
    void restoreCoversFromArchive(const QString &unpackedDir, int *restored, int *failed);
};
