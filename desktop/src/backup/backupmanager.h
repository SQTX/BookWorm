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

    // Whether an archive can be restored, and what is in it. Touches nothing but a
    // temporary directory. Returns:
    //   valid (bool), error (QString), bookCount (int), hasCovers (bool)
    Q_INVOKABLE QVariantMap inspectArchive(const QString &filePath);

    // Replaces the library with that of an archive, made by this version or by 1.9
    // and earlier. All of it or nothing: whenever this fails, the library and its
    // covers are as they were. A backup of the present library is made first, into
    // safetyBackupDir(), and without it nothing is replaced; only a library with
    // nothing in it can do without. Emits restoreStarted, and restoreFinished once,
    // as backupTo() does.
    Q_INVOKABLE bool restoreFrom(const QString &filePath, bool withSafetyBackup = true);

signals:
    void backupFinished(bool ok, const QString &message);
    void restoreStarted();
    // The library is another one now. Emitted before restoreFinished, so that
    // whoever keeps a part of it in memory reads it again before the window hears.
    void libraryReplaced();
    void restoreFinished(bool ok, const QString &message);

private:
    // On failure `error` says why, and `uncopied` names the cover if it was one.
    bool copyCovers(const QString &coversDir, QVariantList *entries, int *missing,
                    QString *uncopied, QString *error);
    bool writeManifest(const QString &path, const QVariantList &covers, int missing);
    // The steps of a restore. `error` is a message for the user; the log has more.
    bool restore(const QString &filePath, bool withSafetyBackup, QString *message);
    bool unpack(const QString &archive, const QString &directory, QString *error);
    // Makes the library in an unpacked archive, of either kind, into a complete file
    // of the current schema at outPath, and counts its books.
    bool buildLibrary(const QString &unpackedDir, const QString &outPath, qint64 *books, QString *error);
    // Puts the contents of that file in the place of the live ones.
    bool replaceContents(const QString &builtPath, QString *error);
    // Copies covers/<id>.<ext> into the application's data and points the books at
    // them. The library is already restored by then, so what cannot be copied is
    // only counted.
    void restoreCovers(const QString &unpackedDir, int *restored, int *failed);
};
