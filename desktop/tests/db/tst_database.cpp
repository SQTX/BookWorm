#include <QtTest>
#include <QProcess>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtEndian>

#include "backup/dumpimporter.h"
#include "database/library.h"
#include "database/nameorder.h"
#include "database/transaction.h"
#include "snapshot.h"

namespace Library = BookWorm::Library;

namespace {

const QString UUID = QStringLiteral("c0000000-0000-4000-8000-00000000000%1");

DatabaseManager &db() { return DatabaseManager::instance(); }

bool run(const QString &sql)
{
    QSqlQuery q(db().database());
    return q.exec(sql);
}

QVariant value(const QString &sql)
{
    QSqlQuery q(db().database());
    if (!q.exec(sql))
        qFatal("%s: %s", qPrintable(q.lastError().text()), qPrintable(sql));
    return q.next() ? q.value(0) : QVariant();
}

int addBook(const QString &title, const QString &author = QStringLiteral("Stanisław Lem"),
            const QString &status = QStringLiteral("planned"))
{
    Book book;
    book.title = title;
    book.author = author;
    book.status = status;
    return db().insertBook(book);
}

void addSession(int bookId, const QDate &day, int pages = 10)
{
    if (!db().restoreSession(bookId, day, 0, pages, QStringLiteral("manual")))
        qFatal("no session");
}

// Grows by one with every commit that wrote something.
quint32 commits()
{
    QFile file(Library::filePath());
    if (!file.open(QIODevice::ReadOnly))
        qFatal("cannot read the library file");
    const QByteArray header = file.read(100);
    return qFromBigEndian<quint32>(header.constData() + 24);
}

// Where two JSON values first differ, with both of them; empty when nowhere.
QString difference(const QJsonValue &actual, const QJsonValue &expected, const QString &path = {})
{
    if (actual == expected)
        return QString();
    if (actual.isObject() && expected.isObject()) {
        const QJsonObject a = actual.toObject(), e = expected.toObject();
        QStringList keys = a.keys() + e.keys();
        keys.sort();
        for (const QString &key : std::as_const(keys)) {
            const QString found = difference(a.value(key), e.value(key), path + QLatin1Char('/') + key);
            if (!found.isEmpty())
                return found;
        }
    }
    if (actual.isArray() && expected.isArray() && actual.toArray().size() == expected.toArray().size()) {
        for (int i = 0; i < actual.toArray().size(); ++i) {
            const QString found = difference(actual.toArray().at(i), expected.toArray().at(i),
                                             path + QStringLiteral("/%1").arg(i));
            if (!found.isEmpty())
                return found;
        }
    }
    const auto text = [](const QJsonValue &v) {
        return QString::fromUtf8(QJsonDocument(QJsonArray{ v }).toJson(QJsonDocument::Compact));
    };
    return QStringLiteral("%1\n  actual:   %2\n  expected: %3").arg(path, text(actual), text(expected));
}

QJsonObject remoteBook(int n, const QString &title, const QString &updatedAt)
{
    return { { "uuid", UUID.arg(n) }, { "title", title }, { "author", "Lem" },
             { "status", "planned" }, { "startDate", "2025-01-02" }, { "updatedAt", updatedAt } };
}

int apply(const QJsonArray &books)
{
    return SyncRepository(db().database()).applyChanges({ { "books", books } });
}

/**
 * What the server does with tags and with the tags of one book: pushTags(),
 * pushBooks(), replaceTags() and the pull in server/src/sync/repository.js.
 *
 * Every exchange has a millisecond of its own, so that nothing depends on how
 * fast the machine is. No test may make a push that the server would fail.
 */
struct TagServer
{
    ~TagServer() { QTest::qVerify(broken.isEmpty(), "broken.isEmpty()", qPrintable(broken), __FILE__, __LINE__); }

    struct Tag { QString name, color, updated, deleted; };
    QMap<QString, Tag> tags;
    QSet<QString> links;      // Tag uuids; a deleted tag keeps its link.
    QJsonObject book;
    qint64 ahead = 0;         // Its clock against ours, in milliseconds.
    QString cursor = QStringLiteral("1970-01-01T00:00:00.000Z");
    QJsonArray sentTags;      // By the last exchange, deletions included.
    QString broken;           // The constraint that failed a whole push.

    /** The time here, later than all before and earlier than all to come. */
    static QString tick()
    {
        const auto next = [] {
            const qint64 before = QDateTime::currentMSecsSinceEpoch();
            while (QDateTime::currentMSecsSinceEpoch() <= before) { }
        };
        next();
        const QString time = Library::instant(QDateTime::currentDateTimeUtc());
        next();
        return time;
    }
    QString now() const { return Library::instant(QDateTime::currentDateTimeUtc().addMSecs(ahead)); }
    QString uuidOf(const QString &name) const
    {
        for (auto it = tags.begin(); it != tags.end(); ++it) {
            if (it->name == name)
                return it.key();
        }
        return {};
    }
    QStringList listed() const
    {
        QStringList names;
        for (const QString &uuid : links) {
            if (tags[uuid].deleted.isEmpty())
                names << tags[uuid].name;
        }
        names.sort();
        return names;
    }

    void push(const QJsonObject &batch)
    {
        for (const QJsonValue &v : batch["tags"].toArray()) {
            const QJsonObject row = v.toObject();
            const QString uuid = row["uuid"].toString(), name = row["name"].toString(), at = row["updatedAt"].toString();
            if (row.contains("deletedAt")) {
                if (tags.contains(uuid))
                    tags[uuid].deleted = tags[uuid].updated = row["deletedAt"].toString();
                continue;
            }
            const QString owner = uuidOf(name);
            if (tags.contains(uuid) && at > tags[uuid].updated) {
                if (!owner.isEmpty() && owner != uuid)
                    broken = QStringLiteral("name ") + name;
                tags[uuid] = { name, row["color"].toString(), at, {} };
            } else if (owner.isEmpty()) {
                if (tags.contains(uuid))
                    broken = QStringLiteral("uuid of ") + name;
                tags[uuid] = { name, row["color"].toString(), at, {} };
            }
        }
        for (const QJsonValue &v : batch["books"].toArray()) {
            const QJsonObject row = v.toObject();
            if (row["updatedAt"].toString() > book["updatedAt"].toString())
                book = row;
            links.clear();
            for (const QJsonValue &name : row["tags"].toArray()) {
                if (uuidOf(name.toString()).isEmpty())
                    tags[QUuid::createUuid().toString(QUuid::WithoutBraces)] = { name.toString(), {}, now(), {} };
                links << uuidOf(name.toString());
            }
        }
    }

    QJsonObject pull() const
    {
        QJsonArray rows;
        for (auto it = tags.begin(); it != tags.end(); ++it) {
            rows << QJsonObject{ { "uuid", it.key() }, { "name", it->name }, { "updatedAt", it->updated },
                                 { "color", it->color.isEmpty() ? QJsonValue() : it->color },
                                 { "deletedAt", it->deleted.isEmpty() ? QJsonValue() : it->deleted } };
        }
        QJsonObject shown = book;
        shown["tags"] = QJsonArray::fromStringList(listed());
        return { { "tags", rows }, { "books", book.isEmpty() ? QJsonArray() : QJsonArray{ shown } } };
    }

    /** One exchange, as SyncManager::pushAndPull() makes it. @returns the rows written here, -2 when it failed. */
    int exchange(const std::function<void()> &meanwhile = {})
    {
        SyncRepository repository(db().database());
        const QString collected = tick();
        QJsonObject batch = repository.collectChangedSince(QDateTime::fromString(cursor, Qt::ISODateWithMs));
        const QJsonArray tombstones = repository.pendingTombstones();
        sentTags = batch["tags"].toArray();
        for (const QJsonValue &t : tombstones) {
            if (t["entity"].toString() == QLatin1String("tags"))
                sentTags << QJsonObject{ { "uuid", t["uuid"] }, { "updatedAt", t["deletedAt"] }, { "deletedAt", t["deletedAt"] } };
        }
        batch["tags"] = sentTags;
        // One transaction there: all of it or nothing.
        const auto before = std::make_tuple(tags, links, book);
        push(batch);
        if (!broken.isEmpty()) {
            std::tie(tags, links, book) = before;
            return -2;
        }
        const QJsonObject changes = pull();
        if (meanwhile)
            meanwhile();
        tick();
        repository.clearTombstones(tombstones);
        const int written = repository.applyChanges(changes);
        cursor = collected;
        tick();
        return written;
    }

    /** A page moved on the phone: a newer book, whose tags the phone leaves alone. */
    void movePage()
    {
        book["currentPage"] = book["currentPage"].toInt() + 1;
        const QString later = Library::instant(QDateTime::currentDateTimeUtc().addSecs(60));
        book["updatedAt"] = std::max(later, Library::instant(
            QDateTime::fromString(book["updatedAt"].toString(), Qt::ISODateWithMs).addMSecs(1)));
    }
};

const QString TAG_ROW = QStringLiteral("SELECT group_concat(uuid || ' ' || name || ' ' || coalesce(color, '')) FROM tags");

int bookId() { return value(QStringLiteral("SELECT id FROM books")).toInt(); }
QStringList linkedTags() { return db().fetchTagsForBook(bookId()); }
int tagId(const QString &name)
{
    return value(QStringLiteral("SELECT id FROM tags WHERE name = '%1'").arg(name)).toInt();
}
/** As the form saves a book. */
bool saveWithTags(const QStringList &tags)
{
    std::optional<Book> book = db().fetchBookById(bookId());
    return book && db().updateBook(*book) && db().syncTagsForBook(bookId(), tags);
}
bool newBook(const QStringList &tags)
{
    Book book;
    book.title = QStringLiteral("Solaris");
    book.author = QStringLiteral("Lem");
    book.status = QStringLiteral("reading");
    const int id = db().insertBook(book);
    return id > 0 && db().syncTagsForBook(id, tags);
}

/**
 * The part of today_is_the_local_day that runs in a zone of its own.
 * 0: stored the local day, which is the UTC one too; 10: which is another; 1: wrong.
 */
int storeToday()
{
    // Around midnight either day is right.
    const QDate before = QDate::currentDate();
    if (!db().connect())
        return 1;
    const int book = addBook(QStringLiteral("Solaris"));
    LoanManager loans;
    if (!db().recordSession(book, 0, 10, QStringLiteral("manual"))
        || !loans.startLoan(book, QStringLiteral("lent"), QStringLiteral("Sam"), QString(), QString())
        || !loans.endLoan(loans.openLoanFor(book).value("id").toInt(), QString())
        || db().insertChallenge(QStringLiteral("A"), QStringLiteral("books"), 1, before.addDays(9),
                                QStringLiteral("custom"), 0) < 0)
        return 1;
    const QStringList stored = {
        value(QStringLiteral("SELECT session_date FROM reading_sessions")).toString(),
        value(QStringLiteral("SELECT loaned_on FROM book_loans")).toString(),
        value(QStringLiteral("SELECT returned_on FROM book_loans")).toString(),
        db().fetchAllChallenges().first().toMap().value("createdAt").toString()
    };
    for (const QString &day : stored) {
        if (day != before.toString(Qt::ISODate) && day != QDate::currentDate().toString(Qt::ISODate)) {
            qCritical() << stored << before;
            return 1;
        }
    }
    return before == QDateTime::currentDateTimeUtc().date() ? 0 : 10;
}

} // namespace

class TestDatabase : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    static void import()
    {
        QString error;
        QSqlDatabase target = db().database();
        QVERIFY2(DumpImporter::import(QStringLiteral(DESKTOP_DIR "/tests/db/fixture-1.9.sql"),
                                      target, &error), qPrintable(error));
        // As after a restart.
        db().disconnect();
        QVERIFY(db().connect());
    }

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(QStringLiteral(".*")));
        QSettings().clear();
        db().disconnect();
        QFile::remove(Library::filePath());
        QVERIFY(db().connect());
        QCOMPARE(db().lastOpenResult(), Library::OpenResult::Ok);
    }

    void answers_like_1_9()
    {
        QCOMPARE(qgetenv("TZ"), QByteArray("Europe/Warsaw"));
        import();
        QFile file(QStringLiteral(DESKTOP_DIR "/tests/db/expected-1.9.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject expected = QJsonDocument::fromJson(file.readAll()).object();
        QVERIFY(!expected.isEmpty());
        // Through text, as the expected one: 3 and 3.0 are the same there.
        const QJsonObject actual = QJsonDocument::fromJson(QJsonDocument(takeSnapshot()).toJson()).object();
        const QString found = difference(actual, expected);
        QVERIFY2(found.isEmpty(), qPrintable(found));
    }

    void today_is_the_local_day()
    {
        bool differed = false;
        for (const char *zone : { "Pacific/Kiritimati", "Pacific/Pago_Pago" }) {
            QProcess process;
            QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
            environment.insert(QStringLiteral("TZ"), QString::fromLatin1(zone));
            environment.insert(QStringLiteral("BOOKWORM_DB_FILE"),
                               m_dir.filePath(QString::fromLatin1(zone).section('/', 1)));
            process.setProcessEnvironment(environment);
            process.setProcessChannelMode(QProcess::MergedChannels);
            process.start(QCoreApplication::applicationFilePath(), { QStringLiteral("--store-today") });
            QVERIFY(process.waitForFinished());
            QCOMPARE(process.exitStatus(), QProcess::NormalExit);
            QVERIFY2(process.exitCode() == 0 || process.exitCode() == 10, process.readAll().constData());
            differed = differed || process.exitCode() == 10;
        }
        QVERIFY(differed);
    }

    void pages_per_day_covers_the_last_days()
    {
        const QDate today = QDate::currentDate();
        const int book = addBook(QStringLiteral("Solaris"));
        for (int ago : { 0, 30, 31 })
            addSession(book, today.addDays(-ago), 10 + ago);
        const QVariantList days = db().pagesPerDay(0, QString(), 30);
        QCOMPARE(days.size(), 2);
        QCOMPARE(days[0].toMap()["date"].toDate(), today.addDays(-30));
        QCOMPARE(days[0].toMap()["pages"].toInt(), 40);
        QCOMPARE(days[1].toMap()["date"].toDate(), today);
    }

    void a_challenge_starts_on_its_local_day()
    {
        const QDate start(2025, 3, 10), end(2025, 6, 10);
        const int id = db().insertChallenge(QStringLiteral("A"), QStringLiteral("books"), 5, end,
                                            QStringLiteral("month"), 3);
        const auto challenge = [] { return db().fetchAllChallenges().first().toMap(); };
        // Moving the start makes it an explicit range.
        QVERIFY(db().updateChallenge(id, QStringLiteral("A"), QStringLiteral("books"), 5, start, end));
        QCOMPARE(challenge()["createdAt"].toString(), QStringLiteral("2025-03-10"));
        QCOMPARE(challenge()["periodUnit"].toString(), QStringLiteral("custom"));

        // Half past midnight in Warsaw is still the 9th in UTC.
        QVERIFY(run(QStringLiteral("UPDATE challenges SET created_at = '2025-03-09T23:30:00.000Z', "
                                   "period_unit = 'month', period_count = 3")));
        QCOMPARE(challenge()["createdAt"].toString(), QStringLiteral("2025-03-10"));
        QVERIFY(db().updateChallenge(id, QStringLiteral("B"), QStringLiteral("books"), 5, start, end));
        QCOMPARE(challenge()["name"].toString(), QStringLiteral("B"));
        QCOMPARE(challenge()["periodUnit"].toString(), QStringLiteral("month"));
        QCOMPARE(challenge()["periodCount"].toInt(), 3);
        QCOMPARE(value(QStringLiteral("SELECT created_at FROM challenges")).toString(),
                 QStringLiteral("2025-03-09T23:30:00.000Z"));
    }

    void a_challenge_counts_its_first_and_last_day()
    {
        Book book;
        book.title = QStringLiteral("Solaris");
        book.author = QStringLiteral("Lem");
        book.status = QStringLiteral("read");
        for (const QDate &day : { QDate(2025, 3, 9), QDate(2025, 3, 10), QDate(2025, 6, 10), QDate(2025, 6, 11) }) {
            book.endDate = day;
            QVERIFY(db().insertBook(book) > 0);
        }
        const int id = db().insertChallenge(QStringLiteral("A"), QStringLiteral("books"), 5,
                                            QDate(2025, 6, 10), QStringLiteral("custom"), 0);
        QVERIFY(db().updateChallenge(id, QStringLiteral("A"), QStringLiteral("books"), 5,
                                     QDate(2025, 3, 10), QDate(2025, 6, 10)));
        QCOMPARE(db().fetchAllChallenges().first().toMap()["currentValue"].toInt(), 2);
        QCOMPARE(db().fetchBooksForChallenge(id).size(), 2);
    }

    void names_sort_by_language_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QStringList>("sorted");
        QTest::newRow("Polish") << "pl" << QStringList{ "Ala", "czas", "ćma", "dom", "Dom", "Łódź", "Zoo" };
        QTest::newRow("English") << "en" << QStringList{ "Ala", "ćma", "czas", "dom", "Dom", "Łódź", "Zoo" };
    }

    void names_sort_by_language()
    {
        QFETCH(QString, language);
        QFETCH(QStringList, sorted);
        QSettings().setValue(QStringLiteral("language"), language);
        const QStringList names = { "Zoo", "Dom", "Łódź", "ćma", "Ala", "dom", "czas" };
        const int book = addBook(QStringLiteral("Solaris"));
        for (const QString &name : names) {
            QVERIFY(db().addTagWithColor(name, QString()));
            // A book can be with only one person, so each gets one.
            QVERIFY(LoanManager().startLoan(addBook(name, QStringLiteral("Lem"), QStringLiteral("reading")),
                                            QStringLiteral("lent"), name, QString(), QString()));
        }
        QVERIFY(run(QStringLiteral("UPDATE books SET page_count = 100")));
        QVERIFY(db().syncTagsForBook(book, names));

        QCOMPARE(db().fetchAllTags(), sorted);
        QCOMPARE(db().fetchTagsForBook(book), sorted);
        QCOMPARE(LoanManager().people(), sorted);
        const auto column = [](const QVariantList &rows, const char *key) {
            QStringList out;
            for (const QVariant &row : rows)
                out.append(row.toMap().value(QLatin1String(key)).toString());
            return out;
        };
        QCOMPARE(column(db().fetchAllTagsWithColors(), "name"), sorted);
        QCOMPARE(column(db().readingProjections(), "title"), sorted);
        for (const Book &each : db().fetchAllBooks()) {
            if (each.id == book)
                QCOMPARE(each.tags, sorted);
        }
    }

    // Seven authors tie for six places. By bytes Łysiak would be the one left out.
    void tied_authors_are_cut_by_name()
    {
        for (const char *author : { "Zola", "Łysiak", "brown", "Eco", "Ćwiek", "Lem", "Adams" }) {
            for (const char *title : { "One", "Two" })
                QVERIFY(addBook(title, QString::fromUtf8(author), QStringLiteral("read")) > 0);
        }
        QStringList authors;
        for (const QVariant &row : db().topAuthors())
            authors.append(row.toMap()["author"].toString());
        QCOMPARE(authors, QStringList({ "Adams", "brown", "Ćwiek", "Eco", "Lem", "Łysiak" }));
    }

    void a_tag_may_contain_a_comma()
    {
        const QString tag = QStringLiteral("sci-fi, klasyka");
        QVERIFY(db().syncTagsForBook(addBook(QStringLiteral("Solaris")), { tag }));
        const QJsonObject all = SyncRepository(db().database()).collectAll();
        QCOMPARE(all["books"].toArray().at(0).toObject()["tags"].toArray(), QJsonArray{ tag });
    }

    // The next edit here sends all tags of the book, and the server drops the rest.
    void a_remote_book_brings_its_tags()
    {
        const QString comma = QStringLiteral("sci-fi, klasyka");
        const auto tag = [](int n, const QString &name, bool gone = false) {
            QJsonObject row{ { "uuid", UUID.arg(n) }, { "name", name }, { "color", "#123456" },
                             { "updatedAt", "2025-01-02T10:00:00.500Z" } };
            if (gone)
                row["deletedAt"] = QStringLiteral("2025-01-03T10:00:00.500Z");
            return row;
        };
        const auto book = [](const QString &updatedAt, const QJsonArray &tags) {
            QJsonObject row = remoteBook(1, QStringLiteral("Solaris"), updatedAt);
            row["tags"] = tags;
            return QJsonArray{ row };
        };
        const auto linked = [] { return db().fetchTagsForBook(value(QStringLiteral("SELECT id FROM books")).toInt()); };
        SyncRepository repository(db().database());

        // Trimmed, and each once. The tag is the server's, not one made for its name.
        QCOMPARE(repository.applyChanges({ { "books", book("2025-01-02T10:00:00.500Z", { comma, " Lem ", "Lem", "", comma }) },
                                           { "tags", QJsonArray{ tag(1, comma), tag(2, "Lem") } } }), 3);
        QCOMPARE(linked(), QStringList({ "Lem", comma }));
        QCOMPARE(value(QStringLiteral("SELECT group_concat(uuid || color, ' ') FROM (SELECT * FROM tags ORDER BY uuid)")).toString(),
                 UUID.arg(1) + QStringLiteral("#123456 ") + UUID.arg(2) + QStringLiteral("#123456"));
        // Nothing of it is news for the server.
        const QDateTime cursor = QDateTime::fromString(QStringLiteral("2025-01-02T10:00:00.501Z"), Qt::ISODateWithMs);
        for (const QJsonValue &rows : repository.collectChangedSince(cursor))
            QCOMPARE(rows.toArray(), QJsonArray());
        QCOMPARE(repository.pendingTombstones(), QJsonArray());

        // An edit here sends them both.
        std::optional<Book> edited = db().fetchBookById(value(QStringLiteral("SELECT id FROM books")).toInt());
        QVERIFY(edited);
        edited->currentPage = 7;
        QVERIFY(db().updateBook(*edited));
        const QJsonArray sent = repository.collectChangedSince(cursor)["books"].toArray();
        QCOMPARE(sent.size(), 1);
        QCOMPARE(sent.at(0).toObject()["tags"].toArray(), QJsonArray({ "Lem", comma }));

        // Older than that edit: the links here stay.
        QCOMPARE(repository.applyChanges({ { "books", book("2025-01-02T10:00:00.600Z", {}) } }), 0);
        QCOMPARE(linked(), QStringList({ "Lem", comma }));

        // Later: the list is the server's, also with a name that came without its row.
        QCOMPARE(repository.applyChanges({ { "books", book("2100-01-01T00:00:00.000Z", { comma, "nowy" }) } }), 1);
        QCOMPARE(linked(), QStringList({ "nowy", comma }));
        QCOMPARE(repository.pendingTombstones(), QJsonArray());

        // Deleted there, the book itself unchanged.
        QCOMPARE(repository.applyChanges({ { "tags", QJsonArray{ tag(1, comma, true) } } }), 1);
        QCOMPARE(linked(), QStringList("nowy"));

        // Without a list there is nothing to go by. An empty one says there are none.
        QCOMPARE(apply({ remoteBook(1, "Eden", "2100-01-02T00:00:00.000Z") }), 1);
        QCOMPARE(linked(), QStringList("nowy"));
        QCOMPARE(repository.applyChanges({ { "books", book("2100-01-03T00:00:00.000Z", {}) } }), 1);
        QCOMPARE(linked(), QStringList());
    }

    // Version 1.9 stored books from the server without their tags.
    void lost_tags_come_back_at_the_same_edit_time()
    {
        const QString time = QStringLiteral("2025-01-02T10:00:00.500Z");
        const auto book = [](int n, const QString &updatedAt, const QJsonArray &tags) {
            QJsonObject row = remoteBook(n, QStringLiteral("Book %1").arg(n), updatedAt);
            row["tags"] = tags;
            return row;
        };
        const auto linked = [](int n) {
            return db().fetchTagsForBook(
                value(QStringLiteral("SELECT id FROM books WHERE uuid = '%1'").arg(UUID.arg(n))).toInt());
        };
        QCOMPARE(apply({ remoteBook(1, "Book 1", time), remoteBook(2, "Book 2", time), remoteBook(3, "Book 3", time),
                         book(4, time, { "mine" }) }), 4);
        const QString times = QStringLiteral("SELECT group_concat(client_updated_at || updated_at) FROM books");
        const QString before = value(times).toString();

        // At another time the row there is not the one that is here.
        const QJsonArray rows{ book(1, time, { "sf", "Lem" }), book(2, "2025-01-02T10:00:00.499Z", { "older" }),
                               book(3, time, {}), book(4, time, { "theirs" }) };
        QCOMPARE(apply(rows), 1);
        QCOMPARE(linked(1), QStringList({ "Lem", "sf" }));
        QCOMPARE(linked(2), QStringList());
        QCOMPARE(linked(3), QStringList());
        QCOMPARE(linked(4), QStringList("mine"));   // What is here at an equal time stays.
        QCOMPARE(value(times).toString(), before);   // No edit.
        QCOMPARE(apply(rows), 0);

        // Taken off here: the edit time has moved, and nothing brings them back.
        std::optional<Book> edited = db().fetchBookById(
            value(QStringLiteral("SELECT id FROM books WHERE uuid = '%1'").arg(UUID.arg(1))).toInt());
        QVERIFY(edited);
        QVERIFY(db().updateBook(*edited) && db().syncTagsForBook(edited->id, {}));
        QCOMPARE(apply(rows), 0);
        QCOMPARE(linked(1), QStringList());
    }

    void a_tag_deleted_and_made_again_lives_data()
    {
        QTest::addColumn<bool>("told");
        QTest::addColumn<int>("ahead");
        QTest::addColumn<bool>("madeThere");
        for (int ahead : { 0, 3600 * 1000, 5000, -3600 * 1000 }) {
            QTest::addRow("in one go, server %d ms ahead", ahead) << false << ahead << false;
            QTest::addRow("the server knew of the deletion, %d ms ahead", ahead) << true << ahead << false;
            QTest::addRow("made by the server, %d ms ahead", ahead) << false << ahead << true;
        }
    }

    // The server keeps the deleted row and its name, and refuses another under it.
    void a_tag_deleted_and_made_again_lives()
    {
        QFETCH(bool, told);
        QFETCH(int, ahead);
        QFETCH(bool, madeThere);
        const QStringList sf{ QStringLiteral("sf") };
        TagServer server;
        server.ahead = ahead;
        if (madeThere)
            server.tags[UUID.arg(1)] = { sf.first(), {}, server.now(), {} };
        QVERIFY(newBook(sf));
        server.exchange();
        server.exchange();
        QCOMPARE(server.listed(), sf);
        const QString uuid = server.uuidOf(sf.first());

        for (int round = 1; round <= 2; ++round) {
            QVERIFY(db().deleteTag(tagId(sf.first())));
            if (told)
                server.exchange();
            QVERIFY(saveWithTags(sf));
            QVERIFY(value(TAG_ROW).toString().left(36) != uuid);
            server.movePage();
            server.exchange();
            QCOMPARE(linkedTags(), sf);
            QCOMPARE(value(TAG_ROW).toString().left(36), uuid);

            // The next exchange tells the server, and the one after has nothing to say.
            server.movePage();
            server.exchange();
            QCOMPARE(server.sentTags.size(), 1);
            QCOMPARE(db().fetchBookById(bookId())->currentPage, 2 * round);
            QCOMPARE(server.listed(), sf);
            QCOMPARE(linkedTags(), sf);
            QCOMPARE(server.exchange(), 0);
            QCOMPARE(server.exchange(), 0);
            if (!madeThere)   // A time still to come is sent until it has.
                QCOMPARE(server.sentTags, QJsonArray());
        }

        // And what an edit here sends.
        QVERIFY(saveWithTags(linkedTags()));
        server.exchange();
        QCOMPARE(server.listed(), sf);
    }

    void a_renamed_tag_keeps_its_name_data()
    {
        QTest::addColumn<int>("ahead");
        QTest::addColumn<int>("theirs");
        for (int ahead : { 0, 5000, 3600 * 1000, -3600 * 1000 }) {
            QTest::addRow("server %d ms ahead, taken over", ahead) << ahead << -24 * 3600 * 1000;
            QTest::addRow("server %d ms ahead, dated later", ahead) << ahead << 7200 * 1000;
        }
    }

    // Its time may come from another clock, and be still to come on this one.
    void a_renamed_tag_keeps_its_name()
    {
        QFETCH(int, ahead);
        QFETCH(int, theirs);
        const QString sf = QStringLiteral("sf"), lem = QStringLiteral("Lem");
        TagServer server;
        server.ahead = ahead;
        server.tags[UUID.arg(1)] = { sf, {}, Library::instant(QDateTime::currentDateTimeUtc().addMSecs(theirs)), {} };
        QVERIFY(newBook({ sf }));
        server.exchange();
        QCOMPARE(value(TAG_ROW).toString().left(36), UUID.arg(1));
        for (const QString &name : { lem, sf, lem }) {
            QVERIFY(db().updateTag(value(QStringLiteral("SELECT id FROM tags")).toInt(), name, QStringLiteral("#333333")));
            server.exchange();
            QCOMPARE(server.listed(), QStringList(name));
            QCOMPARE(server.exchange(), 0);
            QCOMPARE(linkedTags(), QStringList(name));
        }
    }

    void a_tag_made_on_both_sides_is_one_data()
    {
        QTest::addColumn<QString>("theirs");
        QTest::addColumn<QString>("color");
        QTest::newRow("older there") << "2025-01-01T00:00:00.000Z" << "#111111";
        QTest::newRow("newer there") << "2025-03-01T00:00:00.000Z" << "#222222";
    }

    void a_tag_made_on_both_sides_is_one()
    {
        QFETCH(QString, theirs);
        QFETCH(QString, color);
        const QString sf = QStringLiteral("sf");
        TagServer server;
        server.tags[UUID.arg(1)] = { sf, QStringLiteral("#222222"), theirs, {} };
        QVERIFY(db().addTagWithColor(sf, QStringLiteral("#111111")));
        QVERIFY(run(QStringLiteral("UPDATE tags SET client_updated_at = '2025-02-01T00:00:00.000Z'")));
        QVERIFY(newBook({ sf }));
        server.exchange();
        QCOMPARE(value(TAG_ROW).toString(), UUID.arg(1) + QStringLiteral(" sf ") + color);
        QCOMPARE(linkedTags(), QStringList(sf));
        server.exchange();
        QCOMPARE(server.tags[UUID.arg(1)].color, color);
        QCOMPARE(server.exchange(), 0);
        QCOMPARE(server.sentTags, QJsonArray());
        QCOMPARE(server.tags.size(), 1);
    }

    void a_tag_made_on_both_sides_can_be_renamed_and_deleted()
    {
        const QString sf = QStringLiteral("sf"), lem = QStringLiteral("Lem");
        TagServer server;
        server.tags[UUID.arg(1)] = { sf, {}, QStringLiteral("2025-01-01T00:00:00.000Z"), {} };
        QVERIFY(newBook({ sf }));
        server.exchange();
        server.exchange();

        QVERIFY(db().updateTag(tagId(sf), lem, QStringLiteral("#333333")));
        server.exchange();
        QCOMPARE(server.tags.size(), 1);
        QCOMPARE(server.tags[UUID.arg(1)].name, lem);
        QCOMPARE(server.listed(), QStringList(lem));
        QCOMPARE(linkedTags(), QStringList(lem));

        QVERIFY(db().deleteTag(tagId(lem)));
        server.exchange();
        QCOMPARE(server.listed(), QStringList());
        QCOMPARE(server.exchange(), 0);
        QCOMPARE(db().fetchAllTags(), QStringList());
    }

    void a_later_deletion_there_deletes_the_tag_here_data()
    {
        QTest::addColumn<bool>("sameUuid");
        QTest::newRow("its uuid") << true;
        QTest::newRow("its name") << false;
    }

    void a_later_deletion_there_deletes_the_tag_here()
    {
        QFETCH(bool, sameUuid);
        const QString sf = QStringLiteral("sf");
        QVERIFY(newBook({ sf }));
        const QString uuid = sameUuid ? value(TAG_ROW).toString().left(36) : UUID.arg(1);
        const auto gone = [&](const QString &when) {
            return QJsonObject{ { "tags", QJsonArray{ QJsonObject{ { "uuid", uuid }, { "name", sf }, { "updatedAt", when },
                                                                   { "deletedAt", when } } } } };
        };
        SyncRepository repository(db().database());
        // An earlier one does not: the tag is to be sent again, also when it had been before.
        const QString old = QStringLiteral("2025-01-01T00:00:00.000Z");
        QVERIFY(run(QStringLiteral("UPDATE tags SET client_updated_at = '2025-02-01T00:00:00.000Z'")));
        const QString before = TagServer::tick();
        QCOMPARE(repository.applyChanges(gone(old)), sameUuid ? 0 : 1);
        QCOMPARE(linkedTags(), QStringList(sf));
        QCOMPARE(value(QStringLiteral("SELECT uuid FROM tags")).toString(), uuid);
        QVERIFY(value(QStringLiteral("SELECT client_updated_at FROM tags")).toString() > before);
        QCOMPARE(repository.applyChanges(gone(old)), 0);

        QCOMPARE(repository.applyChanges(gone(QStringLiteral("2100-01-02T00:00:00.000Z"))), 1);
        QCOMPARE(db().fetchAllTags(), QStringList());
        QCOMPARE(linkedTags(), QStringList());
        QCOMPARE(repository.applyChanges(gone(QStringLiteral("2100-01-02T00:00:00.000Z"))), 0);
        QCOMPARE(repository.pendingTombstones(), QJsonArray());
    }

    // Without an exchange that lands in between, all of it comes twice.
    void the_same_answer_twice_changes_nothing()
    {
        const QStringList sf{ QStringLiteral("sf") };
        QVERIFY(newBook(sf));
        QJsonObject book = remoteBook(1, QStringLiteral("Solaris"), QStringLiteral("2100-01-01T00:00:00.000Z"));
        book["uuid"] = value(QStringLiteral("SELECT uuid FROM books")).toString();
        book["tags"] = QJsonArray();
        const QString past = QStringLiteral("2025-01-01T00:00:00.000Z");
        const QJsonObject changes{ { "books", QJsonArray{ book } },
                                   { "tags", QJsonArray{ QJsonObject{ { "uuid", UUID.arg(1) }, { "name", "sf" },
                                                                      { "updatedAt", past }, { "deletedAt", past } } } } };
        SyncRepository repository(db().database());
        QCOMPARE(repository.applyChanges(changes), 2);
        const QString after = value(TAG_ROW).toString();
        QCOMPARE(repository.applyChanges(changes), 0);
        QCOMPARE(value(TAG_ROW).toString(), after);
        QCOMPARE(linkedTags(), sf);
        // Later books too, for as long as the server has not heard of the tag.
        book["updatedAt"] = QStringLiteral("2100-01-02T00:00:00.000Z");
        QCOMPARE(repository.applyChanges({ { "books", QJsonArray{ book } }, { "tags", changes["tags"] } }), 1);
        QCOMPARE(linkedTags(), sf);
        // Once it has, its list counts again.
        const QJsonObject alive{ { "uuid", UUID.arg(1) }, { "name", "sf" },
                                 { "updatedAt", value(QStringLiteral("SELECT client_updated_at FROM tags")).toString() } };
        book["updatedAt"] = QStringLiteral("2100-01-03T00:00:00.000Z");
        QCOMPARE(repository.applyChanges({ { "books", QJsonArray{ book } }, { "tags", QJsonArray{ alive } } }), 1);
        QCOMPARE(linkedTags(), QStringList());
    }

    // The name goes from one tag to another there. Whatever the order of the
    // rows, the books here keep the tag that they had.
    void a_renamed_tag_is_not_taken_for_the_new_one()
    {
        QVERIFY(newBook({ QStringLiteral("sf") }));
        const QString mine = value(TAG_ROW).toString().left(36);
        const QString later = QStringLiteral("2100-01-01T00:00:00.000Z");
        const QJsonArray rows{ QJsonObject{ { "uuid", UUID.arg(5) }, { "name", "sf" }, { "updatedAt", later } },
                               QJsonObject{ { "uuid", mine }, { "name", "Lem" }, { "updatedAt", later } } };
        QCOMPARE(SyncRepository(db().database()).applyChanges({ { "tags", rows } }), 2);
        QCOMPARE(linkedTags(), QStringList("Lem"));
        QCOMPARE(db().fetchAllTags(), QStringList({ "Lem", "sf" }));
    }

    void a_tag_deleted_during_an_exchange_stays_deleted_data()
    {
        QTest::addColumn<int>("ahead");
        QTest::newRow("same clock") << 0;
        QTest::newRow("server ahead") << 3600 * 1000;
    }

    // Its answer brings the tag once more, perhaps with a time still to come here.
    void a_tag_deleted_during_an_exchange_stays_deleted()
    {
        QFETCH(int, ahead);
        const QString sf = QStringLiteral("sf");
        TagServer server;
        server.ahead = ahead;
        server.tags[UUID.arg(1)] = { sf, {}, server.now(), {} };
        QVERIFY(newBook({}));
        server.exchange();
        QCOMPARE(db().fetchAllTags(), QStringList(sf));
        server.exchange([&] { QVERIFY(db().deleteTag(tagId(sf))); });
        server.exchange();
        QCOMPARE(db().fetchAllTags(), QStringList());
        QCOMPARE(server.exchange(), 0);
        QVERIFY(!server.tags[UUID.arg(1)].deleted.isEmpty());
    }

    // Made again before the server has heard of the deletion: that is off then.
    void a_tag_made_again_during_an_exchange()
    {
        const QStringList sf{ QStringLiteral("sf") };
        TagServer server;
        QVERIFY(newBook(sf));
        server.exchange();
        server.exchange([&] { QVERIFY(db().deleteTag(tagId(sf.first())) && saveWithTags(sf)); });
        QCOMPARE(SyncRepository(db().database()).pendingTombstones(), QJsonArray());
        QCOMPARE(linkedTags(), sf);
        server.exchange();
        QCOMPARE(server.listed(), sf);
        QCOMPARE(server.tags.size(), 1);
    }

    // Nothing has come back, so nothing has changed: not once per exchange.
    void a_refused_tag_is_no_repair()
    {
        const QString time = QStringLiteral("2025-01-02T10:00:00.500Z");
        QJsonObject remote = remoteBook(1, "Solaris", time);
        QCOMPARE(apply({ remote }), 1);
        remote["tags"] = QJsonArray{ QString(200, 'x') };
        for (int i = 0; i < 2; ++i) {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^applyBookTags:.*CHECK")));
            QCOMPARE(apply({ remote }), 0);
        }
    }

    void a_refused_tag_does_not_cost_the_book()
    {
        QJsonObject remote = remoteBook(1, "Solaris", "2025-01-02T10:00:00.500Z");
        remote["tags"] = QJsonArray{ "a", QString(200, 'x'), "b" };
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^applyBookTags:.*CHECK")));
        QCOMPARE(apply({ remote }), 1);
        QCOMPARE(db().fetchAllTags(), QStringList({ "a", "b" }));
        QCOMPARE(SyncRepository(db().database()).collectAll()["books"].toArray().at(0).toObject()["tags"].toArray(),
                 QJsonArray({ "a", "b" }));
    }

    void an_older_remote_row_changes_nothing()
    {
        QCOMPARE(apply({ remoteBook(1, "Solaris", "2025-01-02T10:00:00.500Z") }), 1);
        const QString title = QStringLiteral("SELECT title FROM books");
        QCOMPARE(apply({ remoteBook(1, "Older", "2025-01-02T10:00:00.499Z") }), 0);
        QCOMPARE(apply({ remoteBook(1, "Same", "2025-01-02T10:00:00.500Z") }), 0);
        // Earlier, though its text comes later in the alphabet.
        QCOMPARE(apply({ remoteBook(1, "Offset", "2025-01-02T11:00:00.000+02:00") }), 0);
        QCOMPARE(value(title).toString(), QStringLiteral("Solaris"));
        QCOMPARE(apply({ remoteBook(1, "Eden", "2025-01-02T10:00:00.501Z") }), 1);
        QCOMPARE(value(title).toString(), QStringLiteral("Eden"));
        QCOMPARE(value(QStringLiteral("SELECT client_updated_at FROM books")).toString(),
                 QStringLiteral("2025-01-02T10:00:00.501Z"));
    }

    // PostgreSQL refused such a row; SQLite would store anything.
    void a_malformed_remote_row_is_refused_data()
    {
        QTest::addColumn<QString>("field");
        QTest::addColumn<QString>("text");
        QTest::newRow("instant") << "updatedAt" << "yesterday";
        QTest::newRow("no instant") << "updatedAt" << "";
        QTest::newRow("date") << "startDate" << "2025-02-30";
        QTest::newRow("uuid") << "uuid" << "one";
        QTest::newRow("status") << "status" << "lost";
    }

    void a_malformed_remote_row_is_refused()
    {
        QFETCH(QString, field);
        QFETCH(QString, text);
        QJsonObject bad = remoteBook(1, "Solaris", "2025-01-02T10:00:00.500Z");
        bad[field] = text;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^applyBooks:")));
        QCOMPARE(apply({ bad, remoteBook(2, "Eden", "2025-01-02T10:00:00.500Z") }), 1);
        QCOMPARE(value(QStringLiteral("SELECT group_concat(title) FROM books")).toString(),
                 QStringLiteral("Eden"));
    }

    void remote_rows_are_written_once()
    {
        QJsonArray books, sessions;
        for (int n = 1; n < 6; ++n) {
            books.append(remoteBook(n, "T", "2025-01-02T10:00:00.500Z"));
            sessions.append(QJsonObject{ { "uuid", UUID.arg(n) }, { "bookUuid", UUID.arg(n) },
                                         { "sessionDate", "2025-01-02" }, { "pageStart", 1 }, { "pageEnd", 9 },
                                         { "source", "manual" }, { "updatedAt", "2025-01-02T10:00:00.500Z" } });
        }
        const QJsonArray tags{ QJsonObject{ { "uuid", UUID.arg(1) }, { "name", "a" }, { "color", "#111111" },
                                            { "updatedAt", "2025-01-02T10:00:00.500Z" } } };
        SyncRepository repository(db().database());
        const quint32 before = commits();
        QCOMPARE(repository.applyChanges({ { "books", books }, { "tags", tags },
                                           { "readingSessions", sessions } }), 11);
        QCOMPARE(commits(), before + 1);
        QCOMPARE(db().totalSessionPages(), 40);
    }

    // Nothing stored must not look like nothing new: the cursor would move on.
    void changes_that_cannot_be_stored_are_an_error()
    {
        QVERIFY(run(QStringLiteral("PRAGMA query_only = ON")));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^BEGIN IMMEDIATE failed")));
        const int written = apply({ remoteBook(1, "Solaris", "2025-01-02T10:00:00.500Z") });
        QVERIFY(run(QStringLiteral("PRAGMA query_only = OFF")));
        QCOMPARE(written, -1);
    }

    // A row the rules refuse is left out; anything else is a library in trouble.
    void an_error_that_is_no_refusal_stops_everything_data()
    {
        QTest::addColumn<QString>("trigger");
        QTest::newRow("book") << "INSERT ON books WHEN NEW.title = 'Two'";
        QTest::newRow("book deleted") << "DELETE ON books";
        QTest::newRow("tag") << "INSERT ON tags WHEN NEW.name = 'two'";
        QTest::newRow("tag deleted") << "DELETE ON tags";
        QTest::newRow("book tag") << "INSERT ON book_tags";
        QTest::newRow("book tag removed") << "DELETE ON book_tags WHEN OLD.book_id = 1";
        QTest::newRow("session") << "INSERT ON reading_sessions WHEN NEW.page_end = 2";
        QTest::newRow("session deleted") << "DELETE ON reading_sessions";
    }

    void an_error_that_is_no_refusal_stops_everything()
    {
        QFETCH(QString, trigger);
        const QString time = QStringLiteral("2025-01-02T10:00:00.500Z");
        const auto tag = [&time](int n, const QString &name) {
            return QJsonObject{ { "uuid", UUID.arg(n) }, { "name", name }, { "updatedAt", time } };
        };
        const auto session = [&time](int n) {
            return QJsonObject{ { "uuid", UUID.arg(n) }, { "bookUuid", UUID.arg(1) },
                                { "sessionDate", QStringLiteral("2025-01-0%1").arg(n) }, { "pageStart", 0 },
                                { "pageEnd", n }, { "source", "manual" }, { "updatedAt", time } };
        };
        const auto gone = [&time](int n) {
            return QJsonObject{ { "uuid", UUID.arg(n) }, { "bookUuid", UUID.arg(1) },
                                { "deletedAt", "2025-01-02T10:00:00.600Z" } };
        };
        const auto tagged = [](QJsonObject book, const QString &name) {
            book["tags"] = QJsonArray{ name };
            return book;
        };
        SyncRepository repository(db().database());
        QCOMPARE(repository.applyChanges({ { "books", QJsonArray{ tagged(remoteBook(1, "One", time), "one"), remoteBook(4, "Four", time) } },
                                           { "tags", QJsonArray{ tag(4, "four") } },
                                           { "readingSessions", QJsonArray{ session(4) } } }), 4);
        const auto all = [&repository] { return repository.collectAll(); };
        const QJsonObject before = all();

        QVERIFY(run(QStringLiteral("CREATE TRIGGER broken BEFORE %1 BEGIN "
                                   "SELECT abs(-9223372036854775807 - 1); END").arg(trigger)));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^apply.*integer overflow")));
        QCOMPARE(repository.applyChanges({ { "books", QJsonArray{ tagged(remoteBook(2, "Two", time), "three"), gone(4), remoteBook(3, "Three", time),
                                                                tagged(remoteBook(1, "One", "2025-01-02T10:00:00.600Z"), "three") } },
                                           { "tags", QJsonArray{ tag(2, "two"), gone(4), tag(3, "three") } },
                                           { "readingSessions", QJsonArray{ session(2), gone(4), session(3) } } }), -1);
        QCOMPARE(all(), before);
    }

    void a_full_disk_stops_the_exchange()
    {
        QJsonObject big = remoteBook(2, "Eden", "2025-01-02T10:00:00.500Z");
        big["summary"] = QString(200000, 'x');
        QVERIFY(run(QStringLiteral("PRAGMA max_page_count = 1")));   // Raised by SQLite to the size it has.
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^applyBooks:.*full")));
        QCOMPARE(apply({ remoteBook(1, "Solaris", "2025-01-02T10:00:00.500Z"), big,
                         remoteBook(3, "Fiasco", "2025-01-02T10:00:00.500Z") }), -1);
        QCOMPARE(db().totalBooks(), 0);
    }

    // Only the COMMIT notices a deferred foreign key.
    void a_failed_commit_stores_nothing()
    {
        QVERIFY(run(QStringLiteral("CREATE TABLE late (book INTEGER REFERENCES books(id) "
                                   "DEFERRABLE INITIALLY DEFERRED)")));
        QVERIFY(run(QStringLiteral("CREATE TRIGGER late_insert AFTER INSERT ON books "
                                   "BEGIN INSERT INTO late VALUES (-1); END")));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^COMMIT failed")));
        QCOMPARE(apply({ remoteBook(1, "Solaris", "2025-01-02T10:00:00.500Z") }), -1);
        QCOMPARE(db().totalBooks(), 0);
        // And the next one works.
        QVERIFY(run(QStringLiteral("DROP TRIGGER late_insert")));
        QCOMPARE(apply({ remoteBook(1, "Solaris", "2025-01-02T10:00:00.500Z") }), 1);
        QCOMPARE(db().totalBooks(), 1);
    }

    void refused_rows_do_not_stop_the_rest()
    {
        const QString time = QStringLiteral("2025-01-02T10:00:00.500Z");
        QVERIFY(db().addTagWithColor(QStringLiteral("a"), QStringLiteral("#111111")));
        const auto tag = [&time](int n, const QString &name) {
            return QJsonObject{ { "uuid", UUID.arg(n) }, { "name", name }, { "color", "#222222" }, { "updatedAt", time } };
        };
        const auto session = [&time](int n, int book) {
            return QJsonObject{ { "uuid", UUID.arg(n) }, { "bookUuid", UUID.arg(book) }, { "sessionDate", "2025-01-02" },
                                { "pageStart", 0 }, { "pageEnd", n }, { "source", "manual" }, { "updatedAt", time } };
        };
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^applyTags:.*CHECK")));
        QCOMPARE(SyncRepository(db().database()).applyChanges(
                     { { "books", QJsonArray{ remoteBook(1, "Solaris", time) } },
                       { "tags", QJsonArray{ tag(1, "a"), tag(3, QString(200, 'x')), tag(2, "b") } },
                       { "readingSessions", QJsonArray{ session(1, 9), session(2, 1) } } }), 4);
        QCOMPARE(db().fetchAllTags(), QStringList({ "a", "b" }));
        QCOMPARE(value(QStringLiteral("SELECT color FROM tags WHERE name = 'a'")).toString(), QStringLiteral("#111111"));
        QCOMPARE(db().totalSessionPages(), 2);
    }

    void a_failed_read_is_not_an_empty_library_data()
    {
        QTest::addColumn<QString>("table");
        QTest::addColumn<int>("warnings");
        QTest::newRow("books") << "books" << 6;
        QTest::newRow("tags") << "tags" << 3;
        QTest::newRow("book_tags") << "book_tags" << 2;
        for (const char *table : { "challenges", "favorite_quotes", "highlights", "reading_sessions", "sync_tombstones" })
            QTest::newRow(table) << table << 1;
    }

    // What sync does not send now it never would: the cursor moves past it.
    void a_failed_read_is_not_an_empty_library()
    {
        QFETCH(QString, table);
        QFETCH(int, warnings);
        QVERIFY(db().syncTagsForBook(addBook(QStringLiteral("Solaris")), { QStringLiteral("a") }));
        SyncRepository repository(db().database());
        bool batchFailed = true, tombstonesFailed = true, booksFailed = true;
        QCOMPARE(repository.collectAll(&batchFailed).value("books").toArray().size(), 1);
        repository.pendingTombstones(&tombstonesFailed);
        QCOMPARE(db().fetchAllBooks(&booksFailed).size(), 1);
        QVERIFY(!batchFailed && !tombstonesFailed && !booksFailed);

        QVERIFY(run(QStringLiteral("ALTER TABLE %1 RENAME TO away").arg(table)));
        for (int i = 0; i < warnings; ++i)
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("no such table|No query|Parameter count")));
        const bool queue = table == QLatin1String("sync_tombstones");
        const bool shown = table == QLatin1String("books") || table.endsWith(QLatin1String("tags"));
        QCOMPARE(repository.collectAll(&batchFailed).isEmpty(), !queue);
        repository.pendingTombstones(&tombstonesFailed);
        QCOMPARE(db().fetchAllBooks(&booksFailed).size(), shown ? 0 : 1);
        QCOMPARE(repository.bookCount(), table == QLatin1String("books") ? -1 : 1);
        QCOMPARE(batchFailed, !queue);
        QCOMPARE(tombstonesFailed, queue);
        QCOMPARE(booksFailed, shown);
    }

    // The first rows come, then the disk gives up.
    void a_read_that_breaks_off_is_a_failed_one()
    {
        for (const char *title : { "Solaris", "Eden" })
            QVERIFY(db().syncTagsForBook(addBook(QString::fromLatin1(title)), { QString::fromLatin1(title) }));
        QVERIFY(run(QStringLiteral("ALTER TABLE tags RENAME TO away")));
        QVERIFY(run(QStringLiteral("CREATE VIEW tags AS SELECT id, name || CASE WHEN id = "
                                   "(SELECT max(id) FROM away) THEN abs(-9223372036854775807 - 1) ELSE '' END "
                                   "AS name FROM away")));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^fetchTagsByBook error:.*overflow")));
        QHash<int, QStringList> tags;
        QVERIFY(!DatabaseManager::fetchTagsByBook(db().database(), &tags));
    }

    void a_deletion_is_remembered_only_when_it_happened()
    {
        const int book = addBook(QStringLiteral("Solaris"));
        const QString tombstones = QStringLiteral("SELECT COUNT(*) FROM sync_tombstones");
        QVERIFY(run(QStringLiteral("CREATE TRIGGER refuse BEFORE DELETE ON books "
                                   "BEGIN SELECT RAISE(ABORT, 'refused'); END")));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^deleteBook error:")));
        QVERIFY(!db().deleteBook(book));
        QCOMPARE(value(tombstones).toInt(), 0);
        QVERIFY(run(QStringLiteral("DROP TRIGGER refuse")));
        QVERIFY(db().deleteBook(book));
        QCOMPARE(value(tombstones).toInt(), 1);
    }

    // Without the news the next pull would bring the row back.
    void what_sync_cannot_be_told_about_is_not_deleted()
    {
        const int book = addBook(QStringLiteral("Solaris"));
        QVERIFY(db().syncTagsForBook(book, { QStringLiteral("a") }));
        QVERIFY(run(QStringLiteral("CREATE TEMP TRIGGER refuse BEFORE INSERT ON sync_tombstones "
                                   "BEGIN SELECT RAISE(ABORT, 'refused'); END")));
        for (int i = 0; i < 2; ++i)
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^recordTombstone")));
        QVERIFY(!db().deleteBook(book));
        QVERIFY(!db().deleteTag(value(QStringLiteral("SELECT id FROM tags")).toInt()));
        QCOMPARE(db().fetchBookById(book)->tags, QStringList(QStringLiteral("a")));
        QVERIFY(run(QStringLiteral("DROP TRIGGER refuse")));
        QVERIFY(db().deleteBook(book));
        QCOMPARE(db().totalBooks(), 0);
    }

    // ROLLBACK is what SQLite does by itself when the disk is full: what follows
    // would be stored on its own.
    void nothing_follows_a_transaction_that_is_gone_data()
    {
        QTest::addColumn<QString>("trigger");
        QTest::newRow("deleting") << "INSERT ON sync_tombstones";
        QTest::newRow("achievements") << "INSERT ON achievements_unlocked WHEN NEW.key = 'read_1'";
        QTest::newRow("tombstones") << "DELETE ON sync_tombstones WHEN OLD.id = 1";
    }

    void nothing_follows_a_transaction_that_is_gone()
    {
        QFETCH(QString, trigger);
        AchievementManager achievements;
        SyncRepository repository(db().database());
        QVERIFY(run(QStringLiteral("INSERT INTO sync_tombstones (id, entity, uuid) VALUES "
                                   "(1, 'books', '%1'), (2, 'books', '%2')").arg(UUID.arg(1), UUID.arg(2))));
        int book = 0;
        for (int i = 0; i < 10; ++i)
            book = addBook(QStringLiteral("T"), QStringLiteral("A"), QStringLiteral("read"));
        const QString state = QStringLiteral(
            "SELECT (SELECT count(*) FROM books) || ' ' || (SELECT count(*) FROM achievements_unlocked)"
            " || ' ' || (SELECT count(*) FROM sync_tombstones)");
        const QString before = value(state).toString();

        QVERIFY(run(QStringLiteral("CREATE TEMP TRIGGER gone BEFORE %1 "
                                   "BEGIN SELECT RAISE(ROLLBACK, 'gone'); END").arg(trigger)));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("gone")));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^ROLLBACK failed")));
        if (trigger.startsWith(QLatin1String("DELETE")))
            repository.clearTombstones(repository.pendingTombstones());
        else if (trigger.contains(QLatin1String("achievements")))
            achievements.recheck();
        else
            QVERIFY(!db().deleteBook(book));
        QCOMPARE(value(state).toString(), before);
    }

    // The marker without the rest would announce years of reading at once.
    void achievements_are_seeded_all_or_not_at_all()
    {
        for (int i = 0; i < 10; ++i)
            addBook(QStringLiteral("T"), QStringLiteral("A"), QStringLiteral("read"));
        QVERIFY(run(QStringLiteral("CREATE TEMP TRIGGER gone BEFORE INSERT ON achievements_unlocked "
                                   "WHEN NEW.key = 'read_1' BEGIN SELECT RAISE(ROLLBACK, 'gone'); END")));
        for (int i = 0; i < 2; ++i) {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("gone")));
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^ROLLBACK failed")));
        }
        AchievementManager achievements;
        QSignalSpy unlocked(&achievements, &AchievementManager::unlocked);
        achievements.recheck();
        QCOMPARE(value(QStringLiteral("SELECT count(*) FROM achievements_unlocked")).toInt(), 0);

        QVERIFY(run(QStringLiteral("DROP TRIGGER gone")));
        achievements.recheck();
        achievements.recheck();
        QCOMPARE(unlocked.count(), 0);
        QVERIFY(achievements.unlockedCount() > 0);
    }

    // The mark of the first start is a row beside them, and none of them.
    void only_achievements_are_counted()
    {
        AchievementManager achievements;
        QCOMPARE(achievements.unlockedCount(), 0);
        addBook(QStringLiteral("T"), QStringLiteral("A"), QStringLiteral("read"));
        QVERIFY(run(QStringLiteral("INSERT INTO achievements_unlocked (key) VALUES ('of_an_older_version')")));
        achievements.recheck();
        int earned = 0;
        for (const QVariant &entry : achievements.entries())
            earned += entry.toMap().value(QStringLiteral("unlocked")).toBool();
        QCOMPARE(earned, 1);
        QCOMPARE(achievements.unlockedCount(), earned);
    }

    void an_inner_transaction_is_undone_alone()
    {
        {
            BookWorm::Transaction outer(db().database());
            QVERIFY(outer);
            QVERIFY(addBook(QStringLiteral("Kept")) > 0);
            {
                BookWorm::Transaction inner(db().database());
                QVERIFY(inner);
                QVERIFY(addBook(QStringLiteral("Undone")) > 0);
            }
            QVERIFY(outer.commit());
        }
        {
            BookWorm::Transaction undone(db().database());
            QVERIFY(addBook(QStringLiteral("Undone too")) > 0);
        }
        QCOMPARE(value(QStringLiteral("SELECT group_concat(title) FROM books")).toString(),
                 QStringLiteral("Kept"));
    }

    void a_book_is_lent_to_one_person()
    {
        LoanManager loans;
        const int book = addBook(QStringLiteral("Solaris"));
        const auto lend = [&](const QString &who, const QString &day) {
            return loans.startLoan(book, QStringLiteral("lent"), who, day, QString());
        };
        const QRegularExpression refusal(QStringLiteral("^loans: cannot open loan"));
        for (const auto &[who, day] : { std::pair<QString, QString>{ QString(257, 'x'), "2025-01-02" },
                                        { "Sam", "2025-02-30" } }) {
            QTest::ignoreMessage(QtWarningMsg, refusal);
            QVERIFY(!lend(who, day));
        }
        QVERIFY(lend(QStringLiteral("Sam"), QStringLiteral("2025-01-02")));
        QTest::ignoreMessage(QtWarningMsg, refusal);
        QVERIFY(!lend(QStringLiteral("Alex"), QStringLiteral("2025-01-03")));
        QCOMPARE(loans.holderOf(book), QStringLiteral("Sam"));

        const int loan = loans.openLoanFor(book)["id"].toInt();
        QCOMPARE(loans.openLoanFor(book)["days"].toInt(), int(QDate(2025, 1, 2).daysTo(QDate::currentDate())));
        QVERIFY(loans.endLoan(loan, QStringLiteral("2025-01-12")));
        QVERIFY(!loans.endLoan(loan, QStringLiteral("2025-01-13")));
        QCOMPARE(loans.history().first().toMap()["days"].toInt(), 10);
        QVERIFY(!loans.isOnLoan(book));
    }

    // The path may come from an archive, and could name any file on this machine.
    void only_pictures_are_uploaded()
    {
        const auto write = [this](const char *name, const QByteArray &bytes) {
            QFile file(m_dir.filePath(QString::fromLatin1(name)));
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
                qFatal("cannot write %s", name);
            return file.fileName();
        };
        const QByteArray png = QByteArray::fromBase64(
            "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==");
        const int picture = addBook(QStringLiteral("Solaris")), text = addBook(QStringLiteral("Eden")),
                  folder = addBook(QStringLiteral("Fiasco"));
        const auto setCover = [](int book, const QString &path) {
            return run(QStringLiteral("UPDATE books SET cover_image_path = '%1' WHERE id = %2").arg(path).arg(book));
        };
        // The contents decide, not the name.
        QVERIFY(setCover(picture, write("picture.txt", png)));
        const QString secret = write("secret.jpg", "a private note\n");
        QVERIFY(setCover(text, secret));
        QVERIFY(setCover(folder, m_dir.path()));

        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(
            QStringLiteral("^coversToUpload: not a picture, left out: book %1$").arg(text)));
        const auto jobs = SyncRepository(db().database()).coversToUpload();
        QCOMPARE(jobs.size(), 1);
        QCOMPARE(jobs.first().bookId, picture);
        QCOMPARE(value(QStringLiteral("SELECT cover_image_path FROM books WHERE id = %1").arg(text)).toString(),
                 secret);
    }

    // It becomes a part of a path and of an address.
    void a_cover_hash_has_to_be_one_data()
    {
        QTest::addColumn<QString>("hash");
        QTest::addColumn<bool>("good");
        QTest::newRow("good") << QString(64, 'a') << true;
        QTest::newRow("a path") << "../../x" << false;
        QTest::newRow("a path of the right length") << "../" + QString(61, 'a') << false;
        QTest::newRow("capitals") << QString(64, 'A') << false;
        QTest::newRow("short") << QString(63, 'a') << false;
        QTest::newRow("a line break") << QString(63, 'a') + "\n" << false;
    }

    void a_cover_hash_has_to_be_one()
    {
        QFETCH(QString, hash);
        QFETCH(bool, good);
        const int book = addBook(QStringLiteral("Solaris"));
        QSqlQuery q(db().database());
        q.prepare(QStringLiteral("UPDATE books SET cover_hash = ? WHERE id = ?"));
        q.addBindValue(hash);
        q.addBindValue(book);
        QVERIFY(q.exec());
        QCOMPARE(SyncRepository(db().database()).coversToDownload().size(), int(good));

        QJsonObject remote = remoteBook(1, QStringLiteral("Eden"), QStringLiteral("2025-01-02T10:00:00.000Z"));
        remote["coverHash"] = hash;
        QCOMPARE(apply({ remote }), 1);
        const QVariant stored = value(QStringLiteral("SELECT cover_hash FROM books WHERE title = 'Eden'"));
        QCOMPARE(stored.isNull(), !good);
        if (good)
            QCOMPARE(stored.toString(), hash);
    }

    void managers_read_their_state_again()
    {
        LoanManager loans;
        AchievementManager achievements;
        const int book = addBook(QStringLiteral("Solaris"));
        QVERIFY(run(QStringLiteral("INSERT INTO book_loans (book_id, direction, counterparty, loaned_on) "
                                   "VALUES (%1, 'lent', 'Sam', '2025-01-02')").arg(book)));
        QVERIFY(run(QStringLiteral("INSERT INTO achievements_unlocked (key, shown_at) "
                                   "VALUES ('library_10', '2025-01-02T10:00:00.000Z')")));
        QSignalSpy loansChanged(&loans, &LoanManager::changed);
        QSignalSpy achievementsChanged(&achievements, &AchievementManager::changed);
        const int before = achievements.unlockedCount();
        loans.reload();
        achievements.reload();
        QCOMPARE(loans.holderOf(book), QStringLiteral("Sam"));
        QCOMPARE(achievements.unlockedCount(), before + 1);
        QCOMPARE(loansChanged.count(), 1);
        QCOMPARE(achievementsChanged.count(), 1);
    }

    // Earned together they carry the same millisecond, or nearly; by key ten
    // books would come before five.
    void achievements_earned_together_are_shown_in_order()
    {
        AchievementManager achievements;
        QSignalSpy unlocked(&achievements, &AchievementManager::unlocked);
        for (int i = 0; i < 10; ++i)
            QVERIFY(addBook(QStringLiteral("T"), QStringLiteral("A"), QStringLiteral("read")) > 0);
        const quint32 before = commits();
        achievements.recheck();
        QCOMPARE(commits(), before + 2);
        QStringList shown;
        for (const QList<QVariant> &signal : unlocked)
            shown.append(signal.first().toString());
        QStringList catalogue;
        for (const auto &definition : BookWorm::Achievements::catalog()) {
            if (shown.contains(definition.key))
                catalogue.append(definition.key);
        }
        QVERIFY(shown.contains(QStringLiteral("read_5")) && shown.contains(QStringLiteral("read_10")));
        QCOMPARE(shown, catalogue);
        achievements.recheck();
        QCOMPARE(unlocked.count(), shown.size());
    }

    void this_year_counts_only_books_finished_in_it()
    {
        AchievementManager achievements;
        Book book;
        book.title = book.author = QStringLiteral("x");
        book.status = QStringLiteral("read");
        for (int yearsAgo : { 0, 1 }) {
            book.endDate = QDate(QDate::currentDate().year() - yearsAgo, 1, 1);
            QVERIFY(db().insertBook(book) > 0);
        }
        for (const QVariant &row : achievements.entries()) {
            if (row.toMap()["family"].toString() == QLatin1String("year"))
                QCOMPARE(row.toMap()["current"].toInt(), 1);
        }
    }

    void a_series_takes_and_loses_books()
    {
        const int a = addBook(QStringLiteral("A")), b = addBook(QStringLiteral("B")), c = addBook(QStringLiteral("C"));
        QVERIFY(db().setSeriesBooks(QString(), QStringLiteral("Łódź"), { a, b }));
        QVERIFY(run(QStringLiteral("UPDATE books SET client_updated_at = '2025-01-02T10:00:00.000Z'")));
        QVERIFY(db().setSeriesBooks(QStringLiteral("Łódź"), QStringLiteral("Łódź"), { b, c }));
        QCOMPARE(db().fetchBookById(a)->series, QString());
        QCOMPARE(db().fetchBookById(b)->series, QStringLiteral("Łódź"));
        QCOMPARE(db().fetchBookById(c)->series, QStringLiteral("Łódź"));
        // Only the two that changed are for sync to send.
        QCOMPARE(value(QStringLiteral("SELECT group_concat(id) FROM books "
                                      "WHERE client_updated_at = '2025-01-02T10:00:00.000Z'")).toInt(), b);
        QVERIFY(db().setSeriesBooks(QStringLiteral("Łódź"), QStringLiteral("X"), {}));
        QCOMPARE(db().fetchBookById(b)->series, QString());
    }

    void a_read_book_was_read_at_least_once()
    {
        const int id = addBook(QStringLiteral("Solaris"), QStringLiteral("Lem"), QStringLiteral("read"));
        QVERIFY(run(QStringLiteral("UPDATE books SET read_count = 0")));
        db().disconnect();
        QVERIFY(db().connect());
        QCOMPARE(db().fetchBookById(id)->readCount, 1);
    }

    void a_library_that_cannot_be_opened_says_why()
    {
        QVERIFY(run(QStringLiteral("PRAGMA user_version = 99")));
        db().disconnect();
        QString error;
        QTest::ignoreMessage(QtCriticalMsg, QRegularExpression(QStringLiteral("^Cannot open the library")));
        QVERIFY(!db().connect(&error));
        QCOMPARE(db().lastOpenResult(), Library::OpenResult::TooNew);
        QVERIFY(!error.isEmpty());

        QFile file(Library::filePath());
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(QByteArray(2000, 'x')) > 0);
        file.close();
        QTest::ignoreMessage(QtCriticalMsg, QRegularExpression(QStringLiteral("^Cannot open the library")));
        QVERIFY(!db().connect(&error));
        QCOMPARE(db().lastOpenResult(), Library::OpenResult::Failed);
    }

    void the_choice_is_remembered()
    {
        QVERIFY(!db().isChosen());
        QVERIFY(db().setChosen());
        QVERIFY(db().setChosen());
        db().disconnect();
        QVERIFY(db().connect());
        QVERIFY(db().isChosen());
        QVERIFY(db().resetAllData());
        QVERIFY(db().isChosen());
    }

    void no_query_stays_open()
    {
        import();
        takeSnapshot();
        QVERIFY(addBook(QStringLiteral("Solaris")) > 0);
        QVERIFY(db().insertChallenge(QStringLiteral("A"), QStringLiteral("books"), 1, QDate(2030, 1, 1),
                                     QStringLiteral("custom"), 0) > 0);
        QSqlQuery q(db().database());
        QVERIFY2(q.exec(QStringLiteral("VACUUM INTO '%1'").arg(m_dir.filePath(QStringLiteral("copy")))),
                 qPrintable(q.lastError().text()));
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    // tests/run-db-tests.sh names it; without that this would be the user's library.
    if (qEnvironmentVariableIsEmpty("BOOKWORM_DB_FILE"))
        qFatal("Run through tests/run-db-tests.sh");
    QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QCoreApplication::setOrganizationName(QStringLiteral("bookworm-test"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_database"));

    if (argc > 1 && qstrcmp(argv[1], "--store-today") == 0)
        return storeToday();

    TestDatabase test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_database.moc"
