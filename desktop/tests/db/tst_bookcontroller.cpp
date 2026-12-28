#include <QtTest>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "constants.h"
#include "controllers/bookcontroller.h"
#include "database/databasemanager.h"

class TestBookController : public QObject
{
    Q_OBJECT
    QTemporaryDir m_settings;

private slots:
    void initTestCase()
    {
        // tests/run-db-tests.sh names it; without that this would be the live library.
        if (!BookWorm::Config::dbName().startsWith(QStringLiteral("bookworm_scratch_")))
            qFatal("Run through tests/run-db-tests.sh");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        QCoreApplication::addLibraryPath(QStringLiteral("/opt/homebrew/share/qt/plugins"));
        QVERIFY(DatabaseManager::instance().connect());
        DatabaseManager::instance().initializeSchema();
    }

    void init()
    {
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
        row("coverImagePath", 1024, "The path to the cover is too long (up to 1024 characters)");
    }

    void text_too_long_is_named()
    {
        QFETCH(QString, field);
        QFETCH(int, limit);
        QFETCH(QString, message);
        BookController books;

        // Characters as PostgreSQL counts them: the emoji is one, though QString holds two.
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
        QCOMPARE(books.saveBook(data, true), QStringLiteral("Failed to add book"));
        QCOMPARE(books.saveBook(data, false), QStringLiteral("Failed to update book"));
        QCOMPARE(stored().size(), 1);
        QCOMPARE(stored().first().status, QStringLiteral("planned"));
    }

    void a_book_deleted_meanwhile_is_not_saved()
    {
        BookController books;
        QVariantMap data = added(books);
        QVERIFY(DatabaseManager::instance().deleteBook(data["id"].toInt()));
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
        // Characters as PostgreSQL counts them: the emoji is one.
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
        sql("ALTER TABLE books ADD CONSTRAINT refuse CHECK (title <> 'Solaris') NOT VALID");
        refused();
        sql("ALTER TABLE books DROP CONSTRAINT refuse");
        // It cannot even be read, which does not mean that it is gone.
        sql("ALTER TABLE books RENAME TO books_away");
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
