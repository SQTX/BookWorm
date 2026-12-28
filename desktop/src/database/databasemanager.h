#pragma once

#include <QSqlDatabase>
#include <QVector>
#include <QVariantList>
#include <QHash>
#include <QPair>
#include <QDate>
#include <optional>

#include "library.h"
#include "../models/book.h"

class DatabaseManager
{
public:
    static DatabaseManager &instance();

    // Opens the library file, setting up its schema. On failure `error` says why
    // and lastOpenResult() whether a newer version wrote it.
    bool connect(QString *error = nullptr);
    BookWorm::Library::OpenResult lastOpenResult() const { return m_lastOpenResult; }
    void disconnect();
    bool isConnected() const;

    // Whether the user has said which library this file is to hold: a new one or
    // one from a backup. False as well when that cannot be read.
    bool isChosen() const;
    bool setChosen();

    // For callers that run their own queries (e.g. BackupManager). Do not open a
    // second connection to the live file: it would wait for this one's locks, and
    // closing it can drop them.
    QSqlDatabase database() const { return m_db; }

    // Book CRUD
    // `failed` tells a query that did not run from books that are not there.
    // A book whose tags cannot be read counts: saving it would erase them.
    QVector<Book> fetchAllBooks(bool *failed = nullptr);
    std::optional<Book> fetchBookById(int id, bool *failed = nullptr);
    // True also when the question fails: the caller deletes on "no".
    bool coverInUse(const QString &path) const;
    // -1 on any error; `refused` is set when it was only this row's (isRefusal).
    int  insertBook(const Book &book, bool *refused = nullptr);
    // False also when there is no such book, which `found` then says.
    bool updateBook(const Book &book, bool *found = nullptr);
    bool deleteBook(int id);

    /** Record a pending deletion for sync. Must run before the row is removed,
     *  which it may not be when this fails. */
    bool recordTombstone(const QString &entity, int id);

    // Tags
    QStringList fetchTagsForBook(int bookId, bool *failed = nullptr);
    // The tag names of every book that has any, in the order they are shown.
    // False when the question failed, which is not the same as having none.
    static bool fetchTagsByBook(const QSqlDatabase &db, QHash<int, QStringList> *tags);
    QStringList fetchAllTags();
    QVariantList fetchAllTagsWithColors();
    bool addTagWithColor(const QString &name, const QString &color);
    bool updateTag(int id, const QString &name, const QString &color);
    bool deleteTag(int id);
    // All of them or, on any error, none; a name given twice counts once.
    bool syncTagsForBook(int bookId, const QStringList &tags, bool *refused = nullptr);

    // Quotes
    QVariantList fetchQuotesForBook(int bookId);
    bool addQuote(int bookId, const QString &quote, int page);
    bool removeQuote(int quoteId);

    // Highlights
    QVariantList fetchHighlightsForBook(int bookId);
    bool addHighlight(int bookId, const QString &title, int page, const QString &note);
    bool removeHighlight(int highlightId);

    // Series
    bool setSeriesBooks(const QString &oldName, const QString &name, const QList<int> &bookIds);

    // Challenges
    QVariantList fetchAllChallenges();
    int insertChallenge(const QString &name, const QString &metric, int targetValue,
                        const QDate &deadline, const QString &periodUnit, int periodCount);
    bool updateChallenge(int id, const QString &name, const QString &metric, int targetValue,
                         const QDate &start, const QDate &deadline, bool *found = nullptr);
    bool deleteChallenge(int id);
    QVariantList fetchBooksForChallenge(int challengeId);

    // Reading sessions
    // Returns false both when the page did not advance (nothing to record) and when
    // the write fails. Callers treat it as fire-and-forget; do not build error
    // reporting on the return value without splitting those two cases first.
    bool recordSession(int bookId, int pageStart, int pageEnd, const QString &source);
    bool deleteSession(int sessionId);
    // Manual edit of a single session. page_start is kept fixed and page_end is
    // recomputed as page_start + newPages, so the caller only supplies the page
    // count shown in the UI. Returns false on any failure (including newPages < 1).
    bool updateSession(int sessionId, const QDate &newDate, int newPages);
    // True when another session of the same book+source already occupies newDate —
    // moving this session there would violate UNIQUE (book_id, session_date, source).
    bool sessionDateTaken(int sessionId, const QDate &newDate);

    // Reading session statistics.
    // year = 0 means all years; an empty audioMode means any mode. The mode is matched
    // against the book's current audio_mode, not a value stored on the session.
    QVariantList sessionDates(int year = 0, const QString &audioMode = QString());
    QVariantList pagesPerDay(int year = 0, const QString &audioMode = QString(), int lastNDays = 30);
    QVariantList pagesByWeekday(int year = 0, const QString &audioMode = QString());
    QVariantList recentSessions(int year = 0, const QString &audioMode = QString(), int limit = 30);
    int totalSessionPages(int year = 0, const QString &audioMode = QString());
    int readingDayCount(int year = 0, const QString &audioMode = QString());

    // Completion projection for every currently-reading book: pace is derived from
    // that book's own manual sessions (pages read / distinct reading days). Books
    // with no pace yet are still returned with hasEstimate = false.
    QVariantList readingProjections();

    // Raw session rows for one book ({date, pageStart, pageEnd, source}) and a plain
    // re-insert with an explicit date — together they let a deleted book (whose
    // sessions vanish via ON DELETE CASCADE) be restored exactly on undo.
    QVariantList fetchSessionsForBookRaw(int bookId);
    bool restoreSession(int bookId, const QDate &date, int pageStart, int pageEnd, const QString &source);

    // Reset
    bool resetAllData();

    // Statistics (year=0 means all years)
    int totalBooksRead(int year = 0);
    int totalPagesRead(int year = 0);
    double averageRating(int year = 0);
    QVariantList genreDistribution(int year = 0);
    QVariantList booksPerMonth();

    // Statistics (extended)
    int totalBooks(int year = 0);
    double averagePagesPerBook(int year = 0);
    QVariantList topAuthors(int year = 0);
    QVariantList ratingDistribution(int year = 0);
    QVariantList booksPerYear();
    QVariantList booksPerMonthForYear(int year);
    QVariantMap statusDistribution(int year = 0);
    QVariantList getAvailableYears();

private:
    // Deletes a row of a synced table and queues the news of it, both or neither.
    bool deleteRow(const QString &table, int id, const char *caller);

    DatabaseManager() = default;
    ~DatabaseManager();
    DatabaseManager(const DatabaseManager &) = delete;
    DatabaseManager &operator=(const DatabaseManager &) = delete;

    QSqlDatabase m_db;
    BookWorm::Library::OpenResult m_lastOpenResult = BookWorm::Library::OpenResult::Failed;
};
