#include <QtTest>
#include <QSettings>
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
