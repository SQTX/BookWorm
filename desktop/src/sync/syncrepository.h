#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QHash>
#include <QSet>
#include <QVector>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>

/**
 * Translates between the local database and the shape `/v1/sync` speaks.
 *
 * Kept out of DatabaseManager on purpose. That class is already 1400 lines and
 * is what every view reads through; sync is a second consumer with different
 * needs — it wants rows by UUID including ones the UI never shows, and it must
 * write rows the user did not create. Mixing the two would put "is this a sync
 * write or a user write?" into methods that currently do not have to care.
 *
 * Field names match the server's `books/schemas.js`, which in turn matches
 * `Book::toVariantMap()`. Three places agree by construction rather than by
 * anyone remembering.
 */
class SyncRepository
{
public:
    explicit SyncRepository(QSqlDatabase db);

    // A read that fails sets `failed` and returns nothing. Then nothing may be
    // sent: the cursor would move past rows the server never got.

    /** Everything this machine holds, in push order — books before the rows
     *  that reference them. */
    QJsonObject collectAll(bool *failed = nullptr) const;

    /** Only what changed since the last successful sync, plus tombstones. */
    QJsonObject collectChangedSince(const QDateTime &since, bool *failed = nullptr) const;

    /**
     * Apply a `changes` object from the server; `serverTime` came with it and
     * will be the cursor. A row the schema refuses is left
     * out; any other error undoes everything.
     *
     * @returns rows written, or -1 when nothing was stored. The caller must not
     *   move its cursor then: the changes have to be asked for again.
     */
    int applyChanges(const QJsonObject &changes, const QString &serverTime = {});

    /** Deletions waiting to be told to the server. */
    QJsonArray pendingTombstones(bool *failed = nullptr) const;

    /** Forget tombstones the server has accepted. */
    void clearTombstones(const QJsonArray &tombstones);

    /** -1 when it cannot be read, which is not an empty library. */
    int bookCount() const;

    /** One cover that has to move, in either direction. */
    struct CoverJob {
        int bookId = 0;
        QString path;   ///< Where the file is, or is going.
        QString hash;   ///< Empty when uploading — that is what comes back.
        QString supersedes;   ///< Mirror file this one replaces, if any.
    };

    /**
     * Books whose cover exists here but not on the server.
     *
     * A book qualifies when its file is readable and its recorded hash does not
     * match the file's contents, which covers both "never uploaded" and
     * "replaced since". The hash is recomputed from the bytes rather than
     * trusted, because nothing stops the user swapping the image behind the
     * application's back.
     *
     * One exception, and it matters: files this machine downloaded are skipped
     * outright, recognised by living in coverDir(). The server stores the hash
     * of what was *uploaded* and serves back a re-encoded WebP, so their bytes
     * hash differently from the name they were given. Hashing them would make
     * every downloaded cover look modified, upload it, receive a third hash,
     * and go round forever.
     */
    QVector<CoverJob> coversToUpload() const;

    /** Books that name a cover this machine does not have a file for. */
    QVector<CoverJob> coversToDownload() const;

    void setCoverHash(int bookId, const QString &hash);

    /**
     * Delete a mirror file that nothing needs any more.
     *
     * Does nothing when another book still points at it. Covers are shared by
     * content, so a file being superseded for one book is routinely still the
     * cover of another; deleting it would blank that one.
     */
    void retireMirror(const QString &path, int exceptBookId);

    /** Point a book at a freshly downloaded file, hash and path together. */
    void setCoverFile(int bookId, const QString &hash, const QString &path);

    /** SHA-256 of a file's contents, hex. Empty when it cannot be read. */
    static QString hashFile(const QString &path);

    /** Where downloaded covers live: <AppDataLocation>/covers. */
    static QString coverDir();

private:
    QJsonArray collectBooks(const QDateTime &since, bool *failed) const;
    QJsonArray collectSessions(const QDateTime &since, bool *failed) const;
    QJsonArray collectTags(const QDateTime &since, bool *failed) const;
    QJsonArray collectQuotes(const QDateTime &since, bool *failed) const;
    QJsonArray collectHighlights(const QDateTime &since, bool *failed) const;
    QJsonArray collectChallenges(const QDateTime &since, bool *failed) const;

    // False when the changes must not be stored; `written` counts the rows.
    struct BookTags {
        QStringList names;
        bool repair = false;   ///< The book was not written, it only lost its tags here.
    };
    // `tags` gets those of each book written, by its uuid.
    bool applyBooks(const QJsonArray &rows, int *written, QHash<QString, BookTags> *tags);
    /**
     * Gives these books exactly these tags, as the server does with ours. Except
     * for the tags `unknownThere`: a list without them says nothing.
     */
    bool applyBookTags(const QHash<QString, BookTags> &tags, const QSet<QString> &unknownThere, int *written);
    bool applySessions(const QJsonArray &rows, int *written);
    /**
     * A tag is its name: one made on both sides takes the uuid of the server.
     * `unknownThere` gets the names of those that live here, but not there yet.
     */
    bool applyTags(const QJsonArray &rows, const QString &serverTime, int *written,
                   QSet<QString> *unknownThere);

    /** The local id for a book UUID, -1 when there is none. False on an error. */
    bool bookIdForUuid(const QString &uuid, int *id) const;

    QSqlDatabase m_db;
};
