#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>
#include "../models/bookmodel.h"

class BookController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(BookModel* model READ model CONSTANT)
    Q_PROPERTY(BookModel* priorityModel READ priorityModel CONSTANT)
    Q_PROPERTY(BookModel* standardModel READ standardModel CONSTANT)
    // Non-priority books split by status, populated only in the default sort so the
    // Library grid can render one labelled section per status. Empty otherwise.
    Q_PROPERTY(BookModel* readingModel READ readingModel CONSTANT)
    Q_PROPERTY(BookModel* plannedModel READ plannedModel CONSTANT)
    Q_PROPERTY(BookModel* readModel READ readModel CONSTANT)
    Q_PROPERTY(BookModel* abandonedModel READ abandonedModel CONSTANT)
    Q_PROPERTY(QString filterStatus READ filterStatus WRITE setFilterStatus NOTIFY filterStatusChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY searchQueryChanged)
    Q_PROPERTY(int filterYear READ filterYear WRITE setFilterYear NOTIFY filterYearChanged)
    Q_PROPERTY(QString filterYearMode READ filterYearMode WRITE setFilterYearMode NOTIFY filterYearModeChanged)
    Q_PROPERTY(QString sortMode READ sortMode WRITE setSortMode NOTIFY sortModeChanged)
    Q_PROPERTY(bool priorityEnabled READ priorityEnabled WRITE setPriorityEnabled NOTIFY priorityEnabledChanged)
    // Extra filters exposed by the Table view. 0 rating / empty tag mean "no filter".
    Q_PROPERTY(int filterMinRating READ filterMinRating WRITE setFilterMinRating NOTIFY filterMinRatingChanged)
    Q_PROPERTY(QString filterTag READ filterTag WRITE setFilterTag NOTIFY filterTagChanged)

public:
    explicit BookController(QObject *parent = nullptr);

    BookModel *model() const;
    BookModel *priorityModel() const;
    BookModel *standardModel() const;
    BookModel *readingModel() const;
    BookModel *plannedModel() const;
    BookModel *readModel() const;
    BookModel *abandonedModel() const;

    Q_INVOKABLE void loadBooks();
    // Read the books again, for when the whole library was replaced. The book that
    // undoDelete() would bring back belonged to the old one, so it is forgotten.
    void reload();
    // Saves what the book form holds. Returns an empty string on success, otherwise a
    // translation key saying why not, which the form shows without closing. There is
    // no errorOccurred: the form has already told the user.
    Q_INVOKABLE QString saveBook(const QVariantMap &bookData, bool isNew);
    // The same for an edit made outside the form; a failure goes to errorOccurred.
    Q_INVOKABLE bool updateBook(const QVariantMap &bookData);
    Q_INVOKABLE bool deleteBook(int id);
    // Restore the most recently deleted book (and its tags, quotes, highlights and
    // reading sessions) from an in-memory snapshot. Returns false if nothing is held.
    Q_INVOKABLE bool undoDelete();
    Q_INVOKABLE QVariantMap getBookDetails(int id);
    // Oldest first: { date (ISO), pageStart, pageEnd, source }.
    Q_INVOKABLE QVariantList getSessionsForBook(int bookId);
    // Sets the current page to an absolute value; it does not add a delta.
    Q_INVOKABLE bool updateReadingProgress(int bookId, int newCurrentPage);

    // Saving what was typed in a form: markAsRead, addQuote, addHighlight, updateSummary,
    // updateReview, updateNotes, addChallenge and updateChallenge answer as saveBook does.
    Q_INVOKABLE QString markAsRead(int bookId, int rating, const QString &review);
    Q_INVOKABLE bool deleteReadingSession(int sessionId);
    // Manual session edit. isoDate is "yyyy-MM-dd". Returns an empty string on
    // success, otherwise a translation key describing why it was rejected — the UI
    // runs the result through Theme.tr() and shows it inline without closing.
    Q_INVOKABLE QString updateReadingSession(int sessionId, const QString &isoDate, int pages);

    Q_INVOKABLE QStringList getAllTags();
    Q_INVOKABLE QVariantList getAllTagsWithColors();
    Q_INVOKABLE bool addTag(const QString &name, const QString &color);
    Q_INVOKABLE bool updateTag(int id, const QString &name, const QString &color);
    Q_INVOKABLE bool deleteTag(int id);
    Q_INVOKABLE QVariantList getAvailableYears();
    Q_INVOKABLE QStringList getAllGenres();
    Q_INVOKABLE QStringList getAllSeries();
    Q_INVOKABLE QStringList getAllAuthors();
    Q_INVOKABLE QStringList getAllPublishers();
    Q_INVOKABLE QStringList getSeriesForAuthor(const QString &author);
    Q_INVOKABLE QStringList getDefaultGenres();

    Q_INVOKABLE QString addQuote(int bookId, const QString &quote, int page);
    Q_INVOKABLE bool removeQuote(int quoteId);
    Q_INVOKABLE QVariantList getQuotesForBook(int bookId);

    Q_INVOKABLE QString addHighlight(int bookId, const QString &title, int page, const QString &note);
    Q_INVOKABLE bool removeHighlight(int highlightId);
    Q_INVOKABLE QVariantList getHighlightsForBook(int bookId);

    Q_INVOKABLE QString updateSummary(int bookId, const QString &summary);
    Q_INVOKABLE QString updateReview(int bookId, const QString &review);
    Q_INVOKABLE QString updateNotes(int bookId, const QString &notes);

    Q_INVOKABLE QVariantMap getTypeDistribution();
    // Books grouped by their series field (books with no series are omitted). Each
    // entry: { name, total, read, books:[{id,title,author,status,rating,endDate,coverImagePath}] }.
    Q_INVOKABLE QVariantList getSeriesList();
    // Every book with the series it is in: {id,title,author,series,coverImagePath}.
    Q_INVOKABLE QVariantList getBooksWithSeries();
    // Makes `bookIds` the books of `name`. Books of `oldName` left out lose their
    // series; an empty `oldName` starts a new one.
    Q_INVOKABLE bool setSeriesBooks(const QString &oldName, const QString &name, const QVariantList &bookIds);

    // Challenges
    Q_INVOKABLE QVariantList getChallenges();
    // metric: "books" | "pages" | "pages_per_day". When periodCount > 0 the deadline
    // is computed as today + periodCount×periodUnit (day/month/year); otherwise the
    // isoDeadline string (an explicit end date) is used and periodUnit is "custom".
    Q_INVOKABLE QString addChallenge(const QString &name, const QString &metric, int targetValue,
                                     const QString &isoDeadline, const QString &periodUnit, int periodCount);
    // Both dates are ISO; the start may be moved, also into the past or the future.
    Q_INVOKABLE QString updateChallenge(int id, const QString &name, const QString &metric, int targetValue,
                                        const QString &isoStart, const QString &isoDeadline);
    Q_INVOKABLE bool deleteChallenge(int id);
    Q_INVOKABLE QVariantList getBooksForChallenge(int challengeId);

    Q_INVOKABLE bool exportToCsv(const QString &filePath);
    Q_INVOKABLE int  importFromCsv(const QString &filePath);
    // Markdown export of quotes/highlights/summary/review/notes.
    // Per book, or the whole library into one file (returns books written, -1 on error).
    Q_INVOKABLE bool exportBookNotesToMarkdown(int bookId, const QString &filePath);
    Q_INVOKABLE int  exportAllNotesToMarkdown(const QString &filePath);
    Q_INVOKABLE bool resetAllData();

    QString filterStatus() const;
    void setFilterStatus(const QString &status);
    QString searchQuery() const;
    void setSearchQuery(const QString &query);
    int filterYear() const;
    void setFilterYear(int year);
    QString filterYearMode() const;
    void setFilterYearMode(const QString &mode);
    QString sortMode() const;
    void setSortMode(const QString &mode);
    bool priorityEnabled() const;
    void setPriorityEnabled(bool enabled);
    int filterMinRating() const;
    void setFilterMinRating(int rating);
    QString filterTag() const;
    void setFilterTag(const QString &tag);

signals:
    void filterStatusChanged();
    void searchQueryChanged();
    void filterYearChanged();
    void filterYearModeChanged();
    void sortModeChanged();
    void priorityEnabledChanged();
    void filterMinRatingChanged();
    void filterTagChanged();
    void booksChanged();
    // `message` is a whole translation key: the window shows it through Theme.tr().
    void errorOccurred(const QString &message);
    // Emitted after a delete so the UI can offer an undo affordance.
    void bookDeletedUndoable(const QString &title);

private:
    void applyFilters();
    void sortBooks(QVector<Book> &books);
    void updateCachedBook(const Book &book);
    // Changes one text of a book, in the database and in m_allBooks.
    QString saveText(int bookId, QString Book::*field, const QString &text);

    BookModel *m_model;
    BookModel *m_priorityModel;
    BookModel *m_standardModel;
    BookModel *m_readingModel;
    BookModel *m_plannedModel;
    BookModel *m_readModel;
    BookModel *m_abandonedModel;
    QVector<Book> m_allBooks;
    QString m_filterStatus;
    QString m_searchQuery;
    int m_filterYear = 0;
    QString m_filterYearMode = QStringLiteral("finish");
    QString m_sortMode = QStringLiteral("default");
    bool m_priorityEnabled = true;
    int m_filterMinRating = 0;
    QString m_filterTag;

    // Snapshot of the last deleted book for a single-level undo. Held in memory only,
    // so it does not survive a restart — matching the transient undo affordance.
    struct DeletedSnapshot {
        bool valid = false;
        Book book;
        QVariantList quotes;      // {quote, page}
        QVariantList highlights;  // {title, page, note}
        QVariantList sessions;    // {date, pageStart, pageEnd, source}
    };
    DeletedSnapshot m_lastDeleted;
};
