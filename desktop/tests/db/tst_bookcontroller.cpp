#include <QtTest>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtEndian>

#include "controllers/bookcontroller.h"
#include "database/databasemanager.h"
#include "database/library.h"

class TestBookController : public QObject
{
    Q_OBJECT
    QTemporaryDir m_settings;

private slots:
    void initTestCase()
    {
        // tests/run-db-tests.sh names it; without that this would be the user's library.
        if (qEnvironmentVariableIsEmpty("BOOKWORM_DB_FILE"))
            qFatal("Run through tests/run-db-tests.sh");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        QCoreApplication::setOrganizationName(QStringLiteral("bookworm-test"));
        QVERIFY(DatabaseManager::instance().connect());
    }

    void init()
    {
        QTest::failOnWarning(QRegularExpression(QStringLiteral(".*")));
        QVERIFY(DatabaseManager::instance().resetAllData());
    }

    void a_new_book_is_saved()
    {
        BookController books;
        QSignalSpy changed(&books, &BookController::booksChanged);
        QCOMPARE(books.saveBook(book(), true), QString());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(stored().size(), 1);
        QCOMPARE(stored().first().title, QStringLiteral("Solaris"));
        QCOMPARE(stored().first().tags, QStringList({ "a", "b" }));
    }

    void an_edit_is_saved()
    {
        BookController books;
        QVariantMap data = added(books);
        data["title"] = "Eden";
        QSignalSpy changed(&books, &BookController::booksChanged);
        QCOMPARE(books.saveBook(data, false), QString());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(stored().size(), 1);
        QCOMPARE(stored().first().title, QStringLiteral("Eden"));
    }

    void text_too_long_is_named_data()
    {
        QTest::addColumn<QString>("field");
        QTest::addColumn<int>("limit");
        QTest::addColumn<QString>("message");
        const auto row = [](const char *field, int limit, const char *message) {
            QTest::newRow(field) << QString(field) << limit << QString(message);
        };
        row("title", 512, "The title is too long (up to 512 characters)");
        row("author", 512, "The author is too long (up to 512 characters)");
        row("genre", 128, "The genres are too long (up to 128 characters together)");
        row("isbn", 20, "The ISBN is too long (up to 20 characters)");
        row("publisher", 256, "The publisher is too long (up to 256 characters)");
        row("series", 256, "The series name is too long (up to 256 characters)");
        row("tags", 128, "A tag is too long (up to 128 characters)");
        row("coverImagePath", 1024, "The path to the cover is too long (up to 1024 characters)");
    }

    void text_too_long_is_named()
    {
        QFETCH(QString, field);
        QFETCH(int, limit);
        QFETCH(QString, message);
        BookController books;

        // Characters as the database counts them: the emoji is one, though QString holds two.
        QVariantMap data = book();
        data[field] = QString(limit - 1, 'x') + QStringLiteral("\U0001F600");
        QCOMPARE(books.saveBook(data, true), QString());

        QSignalSpy errors(&books, &BookController::errorOccurred);
        QSignalSpy changed(&books, &BookController::booksChanged);
        data[field] = QString(limit + 1, 'x');
        QCOMPARE(books.saveBook(data, true), message);
        QVariantMap edited = books.getBookDetails(stored().first().id);
        edited[field] = QString(limit + 1, 'x');
        QCOMPARE(books.saveBook(edited, false), message);

        // The form shows the reason itself, so nobody else is told.
        QCOMPARE(errors.count(), 0);
        QCOMPARE(changed.count(), 0);
        QCOMPARE(stored().size(), 1);
    }

    void a_refusal_by_the_database_is_reported()
    {
        BookController books;
        QVariantMap data = added(books);
        data["status"] = "lost";
        expectWarnings("insertBook error:");
        expectWarnings("updateBook error:");
        QCOMPARE(books.saveBook(data, true), QStringLiteral("Failed to add book"));
        QCOMPARE(books.saveBook(data, false), QStringLiteral("Failed to update book"));
        QCOMPARE(stored().size(), 1);
        QCOMPARE(stored().first().status, QStringLiteral("planned"));
    }

    void a_tag_named_twice_is_stored_once()
    {
        BookController books;
        QVariantMap data = book();
        data["tags"] = "b, a,b , a, A";
        QCOMPARE(books.saveBook(data, true), QString());
        QCOMPARE(stored().first().tags, QStringList({ "a", "A", "b" }));
        data = books.getBookDetails(stored().first().id);
        data["tags"] = "c, c";
        QCOMPARE(books.saveBook(data, false), QString());
        QCOMPARE(stored().first().tags, QStringList("c"));
        QCOMPARE(books.model()->data(books.model()->index(0), BookModel::TagsRole).toStringList(),
                 QStringList("c"));
    }

    void a_book_is_not_saved_without_its_tags()
    {
        BookController books;
        QVariantMap data = added(books);
        QSignalSpy changed(&books, &BookController::booksChanged);
        data["title"] = "Eden";
        data["tags"] = "c";
        {
            Refusal refusal("book_tags");
            expectWarnings("syncTagsForBook error:", 2);
            QCOMPARE(books.saveBook(data, true), QStringLiteral("Failed to add book"));
            QCOMPARE(books.saveBook(data, false), QStringLiteral("Failed to update book"));
        }
        QCOMPARE(changed.count(), 0);
        QCOMPARE(stored().size(), 1);
        QCOMPARE(stored().first().title, QStringLiteral("Solaris"));
        QCOMPARE(stored().first().tags, QStringList({ "a", "b" }));
    }

    // Only the COMMIT notices a deferred foreign key.
    void a_failed_commit_is_reported()
    {
        BookController books;
        QVariantMap data = added(books);
        sql("CREATE TABLE late (book INTEGER REFERENCES books(id) DEFERRABLE INITIALLY DEFERRED)");
        sql("CREATE TRIGGER late_insert AFTER INSERT ON books BEGIN INSERT INTO late VALUES (-1); END");
        sql("CREATE TRIGGER late_update AFTER UPDATE ON books BEGIN INSERT INTO late VALUES (-1); END");
        const auto cleanUp = qScopeGuard([] {
            sql("DROP TRIGGER late_insert");
            sql("DROP TRIGGER late_update");
            sql("DROP TABLE late");
        });
        data["title"] = "Eden";
        expectWarnings("COMMIT failed:", 2);
        QCOMPARE(books.saveBook(data, true), QStringLiteral("Failed to add book"));
        QCOMPARE(books.saveBook(data, false), QStringLiteral("Failed to update book"));
        QCOMPARE(stored().size(), 1);
        QCOMPARE(stored().first().title, QStringLiteral("Solaris"));
    }

    void a_book_deleted_meanwhile_is_not_saved()
    {
        BookController books;
        QVariantMap data = added(books);
        QVERIFY(DatabaseManager::instance().deleteBook(data["id"].toInt()));
        expectWarnings("updateBook: no book", 2);
        QCOMPARE(books.saveBook(data, false), QStringLiteral("Book not found"));
        QCOMPARE(books.saveBook(QVariantMap{ { "title", "T" }, { "author", "A" } }, false),
                 QStringLiteral("Book not found"));
        QCOMPARE(stored().size(), 0);
    }

    void text_written_about_a_book_is_saved()
    {
        BookController books;
        const int id = added(books)["id"].toInt();
        QSignalSpy errors(&books, &BookController::errorOccurred);
        QCOMPARE(books.addQuote(id, "q", 3), QString());
        // Characters as the database counts them: the emoji is one.
        const QString longest = QString(255, 'x') + QStringLiteral("\U0001F600");
        QCOMPARE(books.addHighlight(id, " " + longest + " ", 4, "n"), QString());
        QCOMPARE(books.updateSummary(id, " s "), QString());
        QCOMPARE(books.updateReview(id, " r "), QString());
        QSignalSpy changed(&books, &BookController::booksChanged);
        QCOMPARE(books.updateNotes(id, " n "), QString());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(books.getQuotesForBook(id).first().toMap()["quote"].toString(), QStringLiteral("q"));
        QCOMPARE(books.getHighlightsForBook(id).first().toMap()["title"].toString(), longest);
        const Book book = stored().first();
        QCOMPARE(book.summary, QStringLiteral("s"));
        QCOMPARE(book.review, QStringLiteral("r"));
        QCOMPARE(book.notes, QStringLiteral("n"));
        QCOMPARE(book.title, QStringLiteral("Solaris"));
        QCOMPARE(book.tags, QStringList({ "a", "b" }));
        QCOMPARE(errors.count(), 0);
    }

    void finishing_a_book_is_saved()
    {
        BookController books;
        const int id = added(books)["id"].toInt();
        QCOMPARE(books.markAsRead(id, 5, " good "), QString());
        const Book book = stored().first();
        QCOMPARE(book.status, QStringLiteral("read"));
        QCOMPARE(book.rating, 5);
        QCOMPARE(book.review, QStringLiteral("good"));
        QCOMPARE(book.readCount, 1);
    }

    void a_highlight_title_too_long_is_named()
    {
        BookController books;
        const int id = added(books)["id"].toInt();
        QCOMPARE(books.addHighlight(id, QString(257, 'x'), 1, "n"),
                 QStringLiteral("The highlight title is too long (up to 256 characters)"));
        QCOMPARE(books.addHighlight(id, " ", 1, "n"), QStringLiteral("Highlight title is required"));
        QCOMPARE(books.getHighlightsForBook(id).size(), 0);
    }

    // The forms show the reason themselves, so there is no signal.
    void text_the_database_refuses_is_reported()
    {
        BookController books;
        const int id = added(books)["id"].toInt();
        QSignalSpy errors(&books, &BookController::errorOccurred);
        QSignalSpy changed(&books, &BookController::booksChanged);
        const QString book = QStringLiteral("Failed to update book");
        const auto refused = [&] {
            QCOMPARE(books.updateSummary(id, "s"), book);
            QCOMPARE(books.updateReview(id, "r"), book);
            QCOMPARE(books.updateNotes(id, "n"), book);
            QCOMPARE(books.markAsRead(id, 5, "r"), book);
        };
        // The book can be read but not written.
        sql("CREATE TRIGGER refuse BEFORE UPDATE ON books BEGIN SELECT RAISE(ABORT, 'refused'); END");
        expectWarnings("updateBook error:", 4);
        refused();
        sql("DROP TRIGGER refuse");
        // It cannot even be read, which does not mean that it is gone.
        sql("ALTER TABLE books RENAME TO books_away");
        expectWarnings("fetchBookById error:", 4);
        refused();
        sql("ALTER TABLE books_away RENAME TO books");
        QCOMPARE(errors.count(), 0);
        QCOMPARE(changed.count(), 0);
        QCOMPARE(stored().first().status, QStringLiteral("planned"));
        QCOMPARE(books.getBookDetails(id)["summary"].toString(), QString());
    }

    void writing_about_a_deleted_book_is_reported()
    {
        BookController books;
        const int id = added(books)["id"].toInt();
        QVERIFY(DatabaseManager::instance().deleteBook(id));
        QSignalSpy errors(&books, &BookController::errorOccurred);
        const QString gone = QStringLiteral("Book not found");
        expectWarnings("fetchBookById: no book", 4);
        expectWarnings("addQuote error:");
        expectWarnings("addHighlight error:");
        QCOMPARE(books.updateSummary(id, "s"), gone);
        QCOMPARE(books.updateReview(id, "r"), gone);
        QCOMPARE(books.updateNotes(id, "n"), gone);
        QCOMPARE(books.markAsRead(id, 5, "r"), gone);
        QCOMPARE(books.addQuote(id, "q", 1), QStringLiteral("Failed to add quote"));
        QCOMPARE(books.addHighlight(id, "h", 1, ""), QStringLiteral("Failed to add highlight"));
        QCOMPARE(errors.count(), 0);
    }

    void a_challenge_is_saved()
    {
        BookController books;
        const QString longest(256, 'x');
        QCOMPARE(books.addChallenge(longest, "books", 5, "", "month", 3), QString());
        const QVariantMap made = books.getChallenges().first().toMap();
        QCOMPARE(made["name"].toString(), longest);
        QCOMPARE(books.updateChallenge(made["id"].toInt(), "B", "pages", 7, "2026-01-01", "2026-02-01"),
                 QString());
        QCOMPARE(books.getChallenges().first().toMap()["name"].toString(), QStringLiteral("B"));
    }

    void a_challenge_that_cannot_be_saved_is_explained()
    {
        BookController books;
        QSignalSpy errors(&books, &BookController::errorOccurred);
        QCOMPARE(books.addChallenge("A", "books", 5, "", "month", 3), QString());
        const int id = books.getChallenges().first().toMap()["id"].toInt();
        const auto add = [&](const QString &name, int target) {
            return books.addChallenge(name, "books", target, "", "month", 3);
        };
        const auto update = [&](int which, const QString &name, int target) {
            return books.updateChallenge(which, name, "books", target, "2026-01-01", "2026-02-01");
        };
        const QString tooLong = QStringLiteral("The challenge name is too long (up to 256 characters)");
        QCOMPARE(add(QString(257, 'x'), 5), tooLong);
        QCOMPARE(update(id, QString(257, 'x'), 5), tooLong);
        QCOMPARE(add("A", 0), QStringLiteral("Invalid challenge data"));
        QCOMPARE(update(id, "A", 0), QStringLiteral("Invalid challenge data"));
        QCOMPARE(update(id + 1, "A", 5), QStringLiteral("Challenge not found"));
        sql("ALTER TABLE challenges RENAME TO challenges_away");
        expectWarnings("insertChallenge error:");
        expectWarnings("updateChallenge error:");
        const QString added = add("A", 5), updated = update(id, "A", 5);
        sql("ALTER TABLE challenges_away RENAME TO challenges");
        QCOMPARE(added, QStringLiteral("Failed to add challenge"));
        QCOMPARE(updated, QStringLiteral("Failed to update challenge"));
        QCOMPARE(errors.count(), 0);
        QCOMPARE(books.getChallenges().size(), 1);
    }

    // The rest of the application has no form to write in; it hears a signal.
    void an_edit_outside_the_form_signals_its_failure()
    {
        BookController books;
        QSignalSpy errors(&books, &BookController::errorOccurred);
        QVariantMap data = added(books);
        QVERIFY(books.updateBook(data));
        QCOMPARE(errors.count(), 0);
        data["isbn"] = QString(21, '9');
        QVERIFY(!books.updateBook(data));
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.first().first().toString(),
                 QStringLiteral("The ISBN is too long (up to 20 characters)"));
    }

    // Looked up in translations.js, so it cannot carry the path.
    void file_errors_are_whole_messages()
    {
        BookController books;
        QSignalSpy errors(&books, &BookController::errorOccurred);
        const QString nowhere = m_settings.path() + QStringLiteral("/missing/file");
        QVERIFY(!books.exportToCsv(nowhere));
        QCOMPARE(books.exportAllNotesToMarkdown(nowhere), -1);
        QCOMPARE(books.importFromCsv(nowhere), -1);
        QCOMPARE(errors.count(), 3);
        QCOMPARE(errors[0][0].toString(), QStringLiteral("Export failed: cannot write to the chosen file"));
        QCOMPARE(errors[1][0].toString(), QStringLiteral("Export failed: cannot write to the chosen file"));
        QCOMPARE(errors[2][0].toString(), QStringLiteral("Import failed: cannot read the chosen file"));
    }

    void a_tag_name_already_used_is_refused()
    {
        BookController books;
        QVERIFY(books.addTag("a", "#111111"));
        QVERIFY(books.addTag("b", "#222222"));
        // Adding it again is no error, and leaves the colour.
        QVERIFY(books.addTag("a", "#333333"));
        const QVariantMap a = books.getAllTagsWithColors().first().toMap();
        QCOMPARE(a["color"].toString(), QStringLiteral("#111111"));
        expectWarnings("updateTag error:");
        QVERIFY(!books.updateTag(a["id"].toInt(), "b", "#111111"));
        QCOMPARE(books.getAllTags(), QStringList({ "a", "b" }));
    }

    void a_session_day_already_used_is_refused()
    {
        BookController books;
        const int id = added(books)["id"].toInt();
        DatabaseManager &db = DatabaseManager::instance();
        QVERIFY(db.restoreSession(id, QDate(2025, 1, 2), 0, 10, "manual"));
        QVERIFY(db.restoreSession(id, QDate(2025, 1, 3), 10, 20, "manual"));
        const int later = db.recentSessions().first().toMap()["id"].toInt();
        QCOMPARE(books.updateReadingSession(later, "2025-01-02", 5),
                 QStringLiteral("A session for that day already exists"));
        QCOMPARE(books.updateReadingSession(later, "2025-01-03", 5), QString());
        QCOMPARE(db.totalSessionPages(), 15);
    }

    void reading_twice_in_a_day_is_one_session()
    {
        BookController books;
        const int id = added(books)["id"].toInt();
        QVERIFY(books.updateReadingProgress(id, 10));
        QVERIFY(books.updateReadingProgress(id, 25));
        const QVariantList sessions = books.getSessionsForBook(id);
        QCOMPARE(sessions.size(), 1);
        QCOMPARE(sessions.first().toMap()["pageStart"].toInt(), 0);
        QCOMPARE(sessions.first().toMap()["pageEnd"].toInt(), 25);
        QCOMPARE(stored().first().currentPage, 25);
    }

    void a_deleted_book_comes_back_whole()
    {
        BookController books;
        const int id = added(books)["id"].toInt();
        QCOMPARE(books.addQuote(id, "q", 3), QString());
        QCOMPARE(books.addHighlight(id, "h", 0, "n"), QString());
        QVERIFY(books.updateReadingProgress(id, 10));
        const quint32 before = commits();
        QVERIFY(books.deleteBook(id));
        QVERIFY(books.undoDelete());
        QCOMPARE(commits(), before + 2);
        const int back = stored().first().id;
        QCOMPARE(stored().first().tags, QStringList({ "a", "b" }));
        QCOMPARE(books.getQuotesForBook(back).size(), 1);
        QCOMPARE(books.getHighlightsForBook(back).size(), 1);
        QCOMPARE(books.getSessionsForBook(back).size(), 1);
    }

    void an_undo_that_fails_can_be_tried_again_data()
    {
        QTest::addColumn<QByteArray>("table");
        for (const char *table : { "books", "book_tags", "favorite_quotes", "highlights", "reading_sessions" })
            QTest::newRow(table) << QByteArray(table);
    }

    void an_undo_that_fails_can_be_tried_again()
    {
        QFETCH(QByteArray, table);
        BookController books;
        const int id = added(books)["id"].toInt();
        QCOMPARE(books.addQuote(id, "q", 3), QString());
        QCOMPARE(books.addHighlight(id, "h", 0, "n"), QString());
        QVERIFY(books.updateReadingProgress(id, 10));
        QVERIFY(books.deleteBook(id));

        QSignalSpy errors(&books, &BookController::errorOccurred);
        {
            Refusal refusal(table);
            expectWarnings("[a-zA-Z]+ error:");
            QVERIFY(!books.undoDelete());
        }
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.first().first().toString(), QStringLiteral("Failed to restore book"));
        QCOMPARE(stored().size(), 0);

        QVERIFY(books.undoDelete());
        QCOMPARE(stored().size(), 1);
        const int back = stored().first().id;
        QCOMPARE(stored().first().tags, QStringList({ "a", "b" }));
        QCOMPARE(books.getQuotesForBook(back).size(), 1);
        QCOMPARE(books.getHighlightsForBook(back).size(), 1);
        QCOMPARE(books.getSessionsForBook(back).size(), 1);
        QVERIFY(!books.undoDelete());
    }

    void a_csv_file_is_imported_at_once()
    {
        const QString path = m_settings.filePath("books.csv");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("header\n");
        const auto row = [&file](const QByteArray &title, const QByteArray &year,
                                 const QByteArray &tags = "a, b") {
            file.write(title + ",Lem,,1,,,0,planned,,,," + year + ",,book,false,none,0,\"" + tags + "\",false\n");
        };
        row("Solaris", "1961");
        // PostgreSQL had no room for such a year, and neither has the server.
        row("Never", "99999");
        row(QByteArray(513, 'x'), "1961");
        row("Tagged", "1961", "c, " + QByteArray(129, 'x'));
        row("Eden", "1959", "b, a, b");
        file.close();

        BookController books;
        expectWarnings("insertBook error:", 2);
        expectWarnings("syncTagsForBook error:");
        const quint32 before = commits();
        QCOMPARE(books.importFromCsv(path), 2);
        QCOMPARE(commits(), before + 1);
        QCOMPARE(stored().size(), 2);
        for (const Book &book : stored())
            QCOMPARE(book.tags, QStringList({ "a", "b" }));
        QCOMPARE(books.getAllTags(), QStringList({ "a", "b" }));
    }

    void a_full_disk_stops_the_import()
    {
        const QString path = m_settings.filePath("full.csv");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("header\n");
        for (const QByteArray &notes : { QByteArray(), QByteArray(200000, 'x'), QByteArray() })
            file.write("Solaris,Lem,,1,,,0,planned," + notes + ",,,1961,,book,false,none,0,,false\n");
        file.close();

        BookController books;
        QSignalSpy errors(&books, &BookController::errorOccurred);
        sql("VACUUM");
        sql("PRAGMA max_page_count = 1");   // Raised by SQLite to the size it has.
        const auto cleanUp = qScopeGuard([] { sql("PRAGMA max_page_count = 1073741823"); });
        expectWarnings("insertBook error:.*full");
        // SQLite has undone everything itself by then, and nothing may follow.
        for (const char *undo : { "ROLLBACK TO nested", "RELEASE nested", "ROLLBACK" })
            expectWarnings(undo);
        QCOMPARE(books.importFromCsv(path), -1);
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.first().first().toString(),
                 QStringLiteral("Import failed: the library cannot be written"));
        QCOMPARE(stored().size(), 0);
    }

    // Books without their tags would lose them with the next edit.
    void a_failed_read_changes_nothing()
    {
        BookController books;
        const int id = added(books)["id"].toInt();
        const QString path = m_settings.filePath("export.csv");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("before");
        file.close();
        QSignalSpy errors(&books, &BookController::errorOccurred);
        {
            sql("ALTER TABLE book_tags RENAME TO away");
            const auto cleanUp = qScopeGuard([] { sql("ALTER TABLE away RENAME TO book_tags"); });
            expectWarnings("fetchTagsByBook error:", 3);
            expectWarnings("fetchTagsForBook error:");
            books.loadBooks();
            QCOMPARE(books.model()->rowCount(), 1);
            QCOMPARE(books.getBookDetails(id), QVariantMap());
            QVERIFY(!books.exportToCsv(path));
            QCOMPARE(books.exportAllNotesToMarkdown(path), -1);
        }
        QCOMPARE(errors.count(), 2);
        for (const QList<QVariant> &error : errors)
            QCOMPARE(error.first().toString(), QStringLiteral("Export failed: the library cannot be read"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("before"));
    }

    void names_are_listed_by_language()
    {
        BookController books;
        const QStringList sorted = { "Ala", "dom", "Łódź", "Zoo" };
        for (const char *name : { "Zoo", "Łódź", "Ala", "dom" }) {
            QVariantMap data = book();
            for (const char *field : { "title", "author", "publisher", "genre", "series" })
                data[field] = QString::fromUtf8(name);
            QCOMPARE(books.saveBook(data, true), QString());
        }
        QCOMPARE(books.getAllAuthors(), sorted);
        QCOMPARE(books.getAllPublishers(), sorted);
        QCOMPARE(books.getAllGenres(), sorted);
        QCOMPARE(books.getAllSeries(), sorted);
        const auto titles = [&books] {
            QStringList out;
            for (int row = 0; row < books.model()->rowCount(); ++row)
                out.append(books.model()->data(books.model()->index(row), BookModel::TitleRole).toString());
            return out;
        };
        for (const char *mode : { "title_asc", "author_asc" }) {
            books.setSortMode(mode);
            QCOMPARE(titles(), sorted);
        }
        for (const char *mode : { "title_desc", "author_desc" }) {
            books.setSortMode(mode);
            QCOMPARE(titles(), QStringList(sorted.rbegin(), sorted.rend()));
        }
    }

    // Every message the controller can give has a Polish entry.
    void messages_are_translated()
    {
        QFile source(QStringLiteral(DESKTOP_DIR "/src/controllers/bookcontroller.cpp"));
        QFile entries(QStringLiteral(DESKTOP_DIR "/qml/theme/translations.js"));
        QVERIFY(source.open(QIODevice::ReadOnly) && entries.open(QIODevice::ReadOnly));
        const QString code = source.readAll();
        const QString polish = entries.readAll();
        const QRegularExpression message(QStringLiteral(
            "(?:errorOccurred\\(|return QStringLiteral\\(|\\d, )\"([^\"]+)\""));
        int found = 0;
        for (auto it = message.globalMatch(code); it.hasNext(); ++found) {
            const QString key = it.next().captured(1);
            QVERIFY2(polish.contains(QStringLiteral("\"%1\":").arg(key)), qPrintable(key));
        }
        QVERIFY(found > 15);
    }

private:
    // Lets no row into a table for as long as it lives.
    struct Refusal
    {
        explicit Refusal(const QByteArray &table)
        {
            sql("CREATE TRIGGER refuse BEFORE INSERT ON " + table
                + " BEGIN SELECT RAISE(ABORT, 'refused'); END");
        }
        ~Refusal() { sql("DROP TRIGGER refuse"); }
    };
    static void expectWarnings(const char *start, int times = 1)
    {
        for (int i = 0; i < times; ++i)
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^%1").arg(start)));
    }
    // Grows by one with every commit that wrote something.
    static quint32 commits()
    {
        QFile file(BookWorm::Library::filePath());
        if (!file.open(QIODevice::ReadOnly))
            qFatal("cannot read the library file");
        const QByteArray header = file.read(100);
        return qFromBigEndian<quint32>(header.constData() + 24);
    }
    static void sql(const char *statement)
    {
        QSqlQuery query;
        QVERIFY2(query.exec(statement), qPrintable(query.lastError().text()));
    }
    static QVariantMap book()
    {
        return { { "id", -1 }, { "title", "Solaris" }, { "author", "Lem" },
                 { "status", "planned" }, { "tags", "a, b" } };
    }
    static QVector<Book> stored() { return DatabaseManager::instance().fetchAllBooks(); }
    static QVariantMap added(BookController &books)
    {
        books.saveBook(book(), true);
        return books.getBookDetails(stored().first().id);
    }
};

QTEST_GUILESS_MAIN(TestBookController)
#include "tst_bookcontroller.moc"
