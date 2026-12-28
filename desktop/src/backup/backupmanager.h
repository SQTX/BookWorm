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

    // Directory the app writes safety backups into. Created on demand.
    Q_INVOKABLE QString safetyBackupDir() const;

    // Writes a ZIP holding a copy of the library, the covers and a manifest. A file
    // already at filePath is replaced only by an archive that passed its check.
    // Emits backupFinished with a message describing what happened, and returns the
    // same success value.
    Q_INVOKABLE bool backupTo(const QString &filePath);

    // Restore worked on PostgreSQL and is being rebuilt for the library file.
    // Until then both fail and touch nothing.

    // What an archive holds. Returns:
    //   valid (bool), error (QString), bookCount (int), hasCovers (bool)
    Q_INVOKABLE QVariantMap inspectArchive(const QString &filePath);

    // Replaces the library with the archive's contents. Emits restoreFinished.
    Q_INVOKABLE bool restoreFrom(const QString &filePath);

signals:
    void backupFinished(bool ok, const QString &message);
    void restoreFinished(bool ok, const QString &message);

private:
    // On failure `error` says why, and `uncopied` names the cover if it was one.
    bool copyCovers(const QString &coversDir, QVariantList *entries, int *missing,
                    QString *uncopied, QString *error);
    bool writeManifest(const QString &path, const QVariantList &covers, int missing);
    // Copies each covers/<id>.<ext> found under unpackedDir into
    // <AppDataLocation>/covers and points the matching book at it. Never aborts on a
    // per-file failure — the database is already restored by the time this runs, so a
    // bad cover must only be counted, not allowed to look like the whole restore failed.
    void restoreCoversFromArchive(const QString &unpackedDir, int *restored, int *failed);
};
