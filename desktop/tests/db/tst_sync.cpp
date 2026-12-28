#include <QtTest>
#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QSettings>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include "achievements/achievementmanager.h"
#include "backup/backupmanager.h"
#include "database/databasemanager.h"
#include "database/library.h"
#include "fakekeychain.h"
#include "sync/apiclient.h"
#include "sync/firststart.h"
#include "sync/syncmanager.h"
#include "sync/syncrepository.h"

namespace Library = BookWorm::Library;

namespace {

const QString EMAIL = QStringLiteral("reader@example.invalid");
const QString OLD_CURSOR = QStringLiteral("2025-06-01T10:00:00.000Z");
/** The server's clock, which is not what the cursor goes by. */
const QString SERVER_TIME = QStringLiteral("2100-01-01T00:00:00.000Z");
const QString OLD_ARCHIVE = QStringLiteral(DESKTOP_DIR "/tests/db/archives/library-1.9.zip");

DatabaseManager &db() { return DatabaseManager::instance(); }

QVariant value(const QString &sql)
{
    QSqlQuery q(db().database());
    if (!q.exec(sql) || !q.next())
        return {};
    return q.value(0);
}

QByteArray json(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

/** An access token that is good until then; the server's signature is not read. */
QString token(const QDateTime &until)
{
    const QByteArray claims = json({ { "exp", until.toSecsSinceEpoch() } });
    return QStringLiteral("a.%1.b").arg(QString::fromLatin1(
        claims.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
}
QString goodToken() { return token(QDateTime::currentDateTimeUtc().addDays(1)); }
QString oldToken() { return token(QDateTime::currentDateTimeUtc().addDays(-1)); }

QJsonObject remoteBook(const QString &title, const QJsonObject &more = {})
{
    QJsonObject book{ { "uuid", "c0000000-0000-4000-8000-000000000001" }, { "title", title }, { "author", "Lem" },
                      { "status", "planned" }, { "tags", QJsonArray{ "sf" } },
                      { "updatedAt", "2025-05-02T10:00:00.500Z" } };
    for (auto it = more.begin(); it != more.end(); ++it)
        book[it.key()] = it.value();
    return book;
}

QByteArray syncAnswer(const QJsonArray &books = {})
{
    return json({ { "serverTime", SERVER_TIME }, { "changes", QJsonObject{ { "books", books } } } });
}

struct Request
{
    QByteArray line;   // "POST /v1/sync"
    QByteArray head;
    QByteArray body;
};

/** Answers by request line; those in `held` wait for release(). */
class Server : public QTcpServer
{
public:
    Server()
    {
        setProxy(QNetworkProxy::NoProxy);
        connect(this, &QTcpServer::newConnection, this, [this] {
            ++connections;
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
        });
        listen(QHostAddress::LocalHost);
    }

    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }

    void release()
    {
        held.clear();
        const auto now = std::exchange(waiting, {});
        for (const auto &[socket, line] : now)
            answer(socket, line);
    }

    QStringList lines() const
    {
        QStringList out;
        for (const Request &request : requests)
            out << QString::fromLatin1(request.line);
        return out;
    }

    QHash<QByteArray, QByteArray> answers;
    QHash<QByteArray, int> statuses;
    QSet<QByteArray> held;
    QList<QPair<QTcpSocket *, QByteArray>> waiting;
    QList<Request> requests;
    int connections = 0;

    /** The refresh tokens that this server was asked to revoke. */
    QStringList revoked() const
    {
        QStringList out;
        for (const Request &request : requests) {
            if (request.line == "POST /v1/auth/logout")
                out << QJsonDocument::fromJson(request.body)["refreshToken"].toString();
        }
        return out;
    }

private:
    void read(QTcpSocket *socket)
    {
        const QByteArray all = socket->property("all").toByteArray() + socket->readAll();
        socket->setProperty("all", all);
        const qsizetype end = all.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        qsizetype length = 0;
        for (const QByteArray &header : all.left(end).split('\n')) {
            if (header.toLower().startsWith("content-length:"))
                length = header.mid(15).trimmed().toLongLong();
        }
        if (all.size() < end + 4 + length)
            return;
        const QByteArray line = all.left(all.indexOf(" HTTP/"));
        requests.append({ line, all.left(end), all.mid(end + 4) });
        if (held.contains(line))
            waiting.append({ socket, line });
        else
            answer(socket, line);
    }

    void answer(QTcpSocket *socket, const QByteArray &line)
    {
        if (statuses.value(line) < 0) {   // Not reached.
            socket->abort();
            return;
        }
        const QByteArray body = answers.value(line);
        socket->write("HTTP/1.1 " + QByteArray::number(statuses.value(line, 200)) + " X\r\nConnection: close\r\nContent-Length: "
                      + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        socket->disconnectFromHost();
    }
};

/** Waits for what has been started to go as far as it can. */
void settle() { QTest::qWait(150); }

/** The timers of the manager, made to fire now rather than in minutes. */
void hurry(SyncManager &sync)
{
    for (QTimer *timer : sync.findChildren<QTimer *>()) {
        if (timer->isSingleShot())
            timer->setInterval(1);
    }
}

QString logged()
{
    QFile file(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/sync.log"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QString cursor() { return QSettings().value(QStringLiteral("sync/cursor")).toString(); }

/** Whether an exchange has been completed, by the clock here. */
bool movedOn()
{
    return cursor() > OLD_CURSOR && cursor() <= Library::instant(QDateTime::currentDateTimeUtc());
}

const QByteArray SYNC = "POST /v1/sync";
const QByteArray PULL = "GET /v1/sync";
const QByteArray LOGIN = "POST /v1/auth/login";
const QByteArray REFRESH = "POST /v1/auth/refresh";
const QByteArray COVERS = "POST /v1/covers";
const QByteArray LOGOUT = "POST /v1/auth/logout";

} // namespace

class TestSync : public QObject
{
    Q_OBJECT

    std::unique_ptr<Server> m_server;

    // What a user of 1.9 has: a server, a cursor, and tokens in the Keychain.
    void connected(const QString &access = goodToken())
    {
        QSettings settings;
        settings.setValue(QStringLiteral("sync/enabled"), true);
        settings.setValue(QStringLiteral("sync/serverUrl"), m_server->url());
        settings.setValue(QStringLiteral("sync/email"), EMAIL);
        settings.setValue(QStringLiteral("sync/cursor"), OLD_CURSOR);
        FakeKeychain::items = { { EMAIL + QStringLiteral(":accessToken"), access },
                                { EMAIL + QStringLiteral(":refreshToken"), QStringLiteral("first") } };
    }

    // One exchange has been made, so that there is a session.
    void withSession(SyncManager &sync)
    {
        hurry(sync);
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        sync.syncOnStart();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(finished.first().at(0).toBool());
        m_server->requests.clear();
        m_server->connections = 0;
        QSettings().setValue(QStringLiteral("sync/cursor"), OLD_CURSOR);
    }

    static void addLocalBook()
    {
        Book book;
        book.title = QStringLiteral("Eden");
        book.author = QStringLiteral("Lem");
        book.status = QStringLiteral("planned");
        QVERIFY(db().insertBook(book) > 0);
    }

    static void everyWay(SyncManager &sync, const QString &url)
    {
        sync.syncOnStart();
        sync.syncNow();
        sync.syncSoon();
        sync.syncIfStale();
        sync.connectToServer(url, EMAIL, QStringLiteral("made up"));
        sync.resolveFirstSync(QStringLiteral("upload"));
        sync.resolveFirstSync(QStringLiteral("download"));
        // The periodic exchange, and the one after an edit made before the pause.
        for (QTimer *timer : sync.findChildren<QTimer *>()) {
            timer->setInterval(1);
            timer->start();
        }
        settle();
        QElapsedTimer clock;
        clock.start();
        sync.syncOnQuit();
        QVERIFY(clock.elapsed() < 500);
        settle();
    }

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(QStringLiteral(".*")));
        QSettings().clear();
        FakeKeychain::items.clear();
        FakeKeychain::reads = 0;
        FakeKeychain::held = false;
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();
        db().disconnect();
        QFile::remove(Library::filePath());
        QVERIFY(db().connect());
        m_server = std::make_unique<Server>();
        m_server->answers = {
            { SYNC, syncAnswer() },
            { PULL, syncAnswer() },
            { LOGIN, json({ { "accessToken", goodToken() }, { "refreshToken", "login" } }) },
            { REFRESH, json({ { "accessToken", goodToken() }, { "refreshToken", "second" } }) },
            { COVERS, json({ { "hash", QString(64, 'a') } }) },
        };
    }

    void nothing_is_sent_while_paused_data()
    {
        QTest::addColumn<bool>("session");
        QTest::newRow("at the first start") << false;
        QTest::newRow("with a session") << true;
    }

    void nothing_is_sent_while_paused()
    {
        QFETCH(bool, session);
        connected();
        SyncManager sync;
        if (session)
            withSession(sync);
        FakeKeychain::reads = 0;
        sync.setPaused(true);

        everyWay(sync, m_server->url());
        QCOMPARE(m_server->connections, 0);
        QCOMPARE(FakeKeychain::reads, 0);
        QCOMPARE(cursor(), OLD_CURSOR);
        QVERIFY(!sync.busy());
    }

    void the_log_says_why_nothing_started()
    {
        {
            SyncManager off;
            off.setPaused(true);
            off.syncOnStart();
        }
        QVERIFY(logged().endsWith(QStringLiteral("  start: sync is off\n")));
        connected();
        SyncManager sync;
        sync.setPaused(true);
        sync.syncOnStart();
        QVERIFY(logged().endsWith(QStringLiteral("  start: paused until a library has been chosen\n")));
    }

    // The push goes by the old cursor, the pull has none and brings everything.
    void a_new_library_gets_everything_and_sends_nothing()
    {
        connected();
        m_server->answers[SYNC] = syncAnswer({ remoteBook(QStringLiteral("Solaris")) });
        SyncManager sync;
        hurry(sync);
        FirstStart first(sync);
        QVERIFY(!first.chosen());
        QVERIFY(sync.paused());
        sync.syncOnStart();
        settle();
        QCOMPARE(m_server->connections, 0);

        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        QSignalSpy applied(&sync, &SyncManager::remoteChangesApplied);
        QVERIFY(first.choose());
        QVERIFY(first.chosen());
        QVERIFY(db().isChosen());
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(finished.first().at(0).toBool());

        QCOMPARE(m_server->lines(), QStringList(QString::fromLatin1(SYNC)));   // no ?since=
        const QJsonObject sent = QJsonDocument::fromJson(m_server->requests.first().body).object();
        QCOMPARE(sent.keys(), QStringList({ "books", "challenges", "favoriteQuotes", "highlights",
                                            "readingSessions", "tags" }));
        for (const QJsonValue &rows : sent)
            QCOMPARE(rows.toArray(), QJsonArray());
        QCOMPARE(value(QStringLiteral("SELECT title FROM books")).toString(), QStringLiteral("Solaris"));
        QCOMPARE(applied.size(), 1);
        QVERIFY(movedOn());
    }

    void a_chosen_library_is_not_paused()
    {
        QVERIFY(db().setChosen());
        SyncManager sync;
        FirstStart first(sync);
        QVERIFY(first.chosen());
        QVERIFY(!sync.paused());
    }

    void a_choice_that_cannot_be_stored_is_none()
    {
        connected();
        SyncManager sync;
        hurry(sync);
        FirstStart first(sync);
        QSignalSpy changed(&first, &FirstStart::chosenChanged);
        QSqlQuery(db().database()).exec(QStringLiteral("PRAGMA query_only = ON"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^setChosen error")));
        const bool stored = first.choose();
        QSqlQuery(db().database()).exec(QStringLiteral("PRAGMA query_only = OFF"));
        QVERIFY(!stored);
        QVERIFY(!first.chosen());
        QVERIFY(sync.paused());
        settle();
        QCOMPARE(m_server->connections, 0);
        QCOMPARE(changed.size(), 0);
        // It can be tried again.
        QVERIFY(first.choose());
        QVERIFY(!sync.paused());
        QCOMPARE(changed.size(), 1);
        QTRY_COMPARE(m_server->requests.size(), 1);
        settle();
    }

    void a_late_reply_changes_nothing()
    {
        connected();
        SyncManager sync;
        withSession(sync);
        QVERIFY(db().addTagWithColor(QStringLiteral("t"), QStringLiteral("#111111")));
        QVERIFY(db().deleteTag(value(QStringLiteral("SELECT id FROM tags")).toInt()));
        m_server->answers[SYNC] = syncAnswer({ remoteBook(QStringLiteral("Solaris")) });
        m_server->held = { SYNC };
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        QSignalSpy applied(&sync, &SyncManager::remoteChangesApplied);
        sync.syncNow();
        QTRY_COMPARE(m_server->waiting.size(), 1);
        QVERIFY(sync.busy());

        sync.setPaused(true);
        QVERIFY(!sync.busy());
        QCOMPARE(sync.status(), QStringLiteral("Connected"));
        QCOMPARE(finished.size(), 1);   // Whoever waited for it need not wait on.
        QVERIFY(!finished.first().at(0).toBool());
        m_server->release();
        settle();
        QCOMPARE(db().totalBooks(), 0);
        QCOMPARE(cursor(), OLD_CURSOR);
        QCOMPARE(sync.pendingDeletions(), 1);
        QCOMPARE(applied.size(), 0);
        QCOMPARE(finished.size(), 1);

        // The next one makes up for it, by itself.
        sync.setPaused(false);
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(m_server->requests.at(0).body, m_server->requests.at(1).body);
        QCOMPARE(db().totalBooks(), 1);
        QVERIFY(movedOn());
        QCOMPARE(sync.pendingDeletions(), 0);
    }

    // Also when the pause is over before the reply arrives, as with a restore.
    void a_reply_after_the_pause_is_late_too()
    {
        connected();
        SyncManager sync;
        withSession(sync);
        for (QTimer *timer : sync.findChildren<QTimer *>())
            timer->setInterval(60000);
        m_server->answers[SYNC] = syncAnswer({ remoteBook(QStringLiteral("Solaris")) });
        m_server->held = { SYNC };
        sync.syncNow();
        QTRY_COMPARE(m_server->waiting.size(), 1);
        sync.setPaused(true);
        sync.setPaused(false);
        m_server->release();
        settle();
        QCOMPARE(db().totalBooks(), 0);
        QCOMPARE(cursor(), OLD_CURSOR);
    }

    void a_late_cover_reply_changes_nothing_data()
    {
        QTest::addColumn<bool>("upload");
        QTest::newRow("upload") << true;
        QTest::newRow("download") << false;
    }

    void a_late_cover_reply_changes_nothing()
    {
        QFETCH(bool, upload);
        connected();
        SyncManager sync;
        withSession(sync);
        QTemporaryDir pictures;
        const QString hash(64, 'a');
        const QByteArray line = upload ? COVERS : "GET /v1/covers/" + hash.toLatin1();
        Book book;
        book.title = QStringLiteral("Solaris");
        book.author = QStringLiteral("Lem");
        book.status = QStringLiteral("planned");
        if (upload) {
            // The smallest PNG that is recognised as one.
            QFile file(pictures.filePath(QStringLiteral("cover.png")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QByteArray::fromHex("89504e470d0a1a0a0000000d4948445200000001000000010802000000907753de"));
            file.close();
            book.coverImagePath = file.fileName();
        }
        const int id = db().insertBook(book);
        QVERIFY(id > 0);
        if (!upload)
            SyncRepository(db().database()).setCoverHash(id, hash);
        m_server->answers["GET /v1/covers/" + hash.toLatin1()] = "picture";
        m_server->held = { line };
        sync.syncNow();
        QTRY_COMPARE(m_server->waiting.size(), 1);
        const QString row = QStringLiteral("SELECT coalesce(cover_hash, '') || cover_image_path || client_updated_at FROM books");
        const QString before = value(row).toString();
        const qsizetype sent = m_server->requests.size();

        sync.setPaused(true);
        m_server->release();
        settle();
        QCOMPARE(value(row).toString(), before);
        QCOMPARE(m_server->requests.size(), sent);
        QVERIFY(!sync.busy());
        QVERIFY(QDir(SyncRepository::coverDir()).isEmpty());
    }

    // The server has retired the old token: whoever loses the new one is signed out.
    void a_rotation_finishes_during_a_pause()
    {
        connected(oldToken());
        m_server->held = { REFRESH };
        SyncManager sync;
        hurry(sync);
        sync.syncOnStart();
        QTRY_COMPARE(m_server->waiting.size(), 1);
        sync.setPaused(true);
        m_server->release();
        settle();
        QCOMPARE(m_server->lines(), QStringList(QString::fromLatin1(REFRESH)));
        QVERIFY(!sync.busy());

        sync.setPaused(false);
        QTRY_VERIFY(movedOn());
        QCOMPARE(m_server->lines(), QStringList({ QString::fromLatin1(REFRESH), QString::fromLatin1(SYNC) }));
        QVERIFY(m_server->requests.last().head.contains(goodToken().left(20).toLatin1()));
        QCOMPARE(FakeKeychain::items.value(EMAIL + QStringLiteral(":refreshToken")), QStringLiteral("second"));
    }

    // A session from the Keychain goes on there: the next launch reads it again.
    void a_restored_session_is_kept_up_to_date()
    {
        connected(oldToken());
        {
            SyncManager sync;
            withSession(sync);
        }
        QCOMPARE(FakeKeychain::items.value(EMAIL + QStringLiteral(":refreshToken")), QStringLiteral("second"));
        QVERIFY(FakeKeychain::items.value(EMAIL + QStringLiteral(":accessToken")) != oldToken());

        // And one that the server has refused does not come back.
        FakeKeychain::items[EMAIL + QStringLiteral(":accessToken")] = oldToken();
        m_server->statuses = { { REFRESH, 401 }, { SYNC, 401 } };
        SyncManager sync;
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        sync.syncOnStart();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(FakeKeychain::items.isEmpty());
    }

    void a_refusal_during_a_pause_asks_for_nothing()
    {
        connected();
        SyncManager sync;
        withSession(sync);
        m_server->statuses[SYNC] = 401;
        m_server->held = { SYNC };
        sync.syncNow();
        QTRY_COMPARE(m_server->waiting.size(), 1);
        sync.setPaused(true);
        m_server->release();
        settle();
        QCOMPARE(m_server->lines(), QStringList(QString::fromLatin1(SYNC)));
    }

    void the_keychain_answers_during_a_pause()
    {
        connected();
        FakeKeychain::held = true;
        SyncManager sync;
        hurry(sync);
        sync.syncOnStart();
        sync.setPaused(true);
        FakeKeychain::release();
        settle();
        QCOMPARE(m_server->connections, 0);
        QVERIFY(!sync.busy());
        sync.setPaused(false);
        QTRY_VERIFY(movedOn());
        settle();
        QCOMPARE(m_server->requests.size(), 1);
    }

    void the_keychain_answers_after_a_pause()
    {
        connected();
        FakeKeychain::held = true;
        SyncManager sync;
        hurry(sync);
        sync.syncOnStart();
        sync.setPaused(true);
        sync.setPaused(false);
        FakeKeychain::release();
        QTRY_VERIFY(movedOn());
        settle();
        QCOMPARE(m_server->requests.size(), 1);
    }

    void quitting_ends_when_a_pause_begins()
    {
        connected();
        SyncManager sync;
        withSession(sync);
        m_server->held = { SYNC };
        QTimer::singleShot(100, &sync, [&sync] { sync.setPaused(true); });
        QElapsedTimer clock;
        clock.start();
        sync.syncOnQuit();
        QVERIFY(clock.elapsed() < 2000);
        QCOMPARE(m_server->requests.size(), 1);
    }

    void quitting_waits_for_a_rotation_data()
    {
        QTest::addColumn<QString>("state");
        QTest::newRow("the question is being asked again") << "undecided";
        QTest::newRow("paused") << "paused";
        QTest::newRow("no answer") << "silent";
        QTest::newRow("refused") << "refused";
    }

    // The new token is kept although nothing may be exchanged, and nothing is.
    void quitting_waits_for_a_rotation()
    {
        QFETCH(QString, state);
        connected(oldToken());
        QSettings().setValue(QStringLiteral("sync/undecided"), state != QLatin1String("paused"));
        addLocalBook();
        if (state == QLatin1String("refused"))
            m_server->statuses[REFRESH] = 401;
        m_server->held = { REFRESH };
        SyncManager sync;
        hurry(sync);
        sync.syncNow();
        QTRY_COMPARE(m_server->waiting.size(), 1);
        if (state == QLatin1String("paused"))
            sync.setPaused(true);
        if (state != QLatin1String("silent"))
            QTimer::singleShot(300, m_server.get(), [this] { m_server->release(); });
        QElapsedTimer clock;
        clock.start();
        sync.syncOnQuit();
        if (state == QLatin1String("silent")) {
            QVERIFY(clock.elapsed() >= 5500 && clock.elapsed() < 7000);
        } else {
            QVERIFY(clock.elapsed() < 2000);
            // At once: the application ends here.
            QCOMPARE(FakeKeychain::items.value(EMAIL + QStringLiteral(":refreshToken")),
                     state == QLatin1String("refused") ? QString() : QStringLiteral("second"));
        }
        settle();
        QCOMPARE(m_server->lines(), QStringList(QString::fromLatin1(REFRESH)));
        QCOMPARE(cursor(), OLD_CURSOR);
        QCOMPARE(sync.undecided(), state != QLatin1String("paused"));
    }

    // Who wins is asked about the library that is there after the pause.
    void the_first_exchange_is_decided_after_a_pause_data()
    {
        QTest::addColumn<QByteArray>("during");
        QTest::newRow("signing in") << LOGIN;
        QTest::newRow("reading the server") << PULL;
    }

    void the_first_exchange_is_decided_after_a_pause()
    {
        QFETCH(QByteArray, during);
        m_server->answers[PULL] = syncAnswer({ remoteBook(QStringLiteral("Solaris")) });
        m_server->held = { during };
        SyncManager sync;
        QSignalSpy question(&sync, &SyncManager::firstSyncDecisionRequired);
        sync.connectToServer(m_server->url(), EMAIL, QStringLiteral("made up"));
        QTRY_COMPARE(m_server->waiting.size(), 1);
        sync.setPaused(true);
        QVERIFY(!sync.busy());
        m_server->release();
        settle();
        QCOMPARE(m_server->lines().last(), QString::fromLatin1(during));
        QCOMPARE(db().totalBooks(), 0);
        QVERIFY(!sync.busy());

        Book book;
        book.title = QStringLiteral("Eden");
        book.author = QStringLiteral("Lem");
        book.status = QStringLiteral("planned");
        QVERIFY(db().insertBook(book) > 0);
        sync.setPaused(false);
        QTRY_COMPARE(question.size(), 1);
        QCOMPARE(question.first().at(0).toInt(), 1);
        QCOMPARE(m_server->lines().last(), QString::fromLatin1(PULL));
        QCOMPARE(db().totalBooks(), 1);
        QVERIFY(!sync.busy());
        QCOMPARE(FakeKeychain::items.value(EMAIL + QStringLiteral(":refreshToken")), QStringLiteral("login"));
    }

    void nothing_is_exchanged_until_the_decision_data()
    {
        QTest::addColumn<QString>("state");
        QTest::newRow("the question is open") << "open";
        QTest::newRow("cancelled") << "cancelled";
        QTest::newRow("cancelled, after a restart") << "restarted";
        QTest::newRow("cancelled, after a restore") << "restored";
        QTest::newRow("quit with the question open") << "quit";
        QTest::newRow("the server could not be read") << "unread";
        QTest::newRow("the download could not be stored") << "unstored";
    }

    // Two different libraries: an exchange would mix them.
    void nothing_is_exchanged_until_the_decision()
    {
        QFETCH(QString, state);
        const QJsonArray remote{ remoteBook(QStringLiteral("Solaris")) };
        m_server->answers[PULL] = m_server->answers[SYNC] = syncAnswer(remote);
        if (state == QLatin1String("unread"))
            m_server->statuses[PULL] = 500;
        addLocalBook();
        auto sync = std::make_unique<SyncManager>();
        {
            QSignalSpy question(sync.get(), &SyncManager::firstSyncDecisionRequired);
            QSignalSpy finished(sync.get(), &SyncManager::syncFinished);
            sync->connectToServer(m_server->url(), EMAIL, QStringLiteral("made up"));
            QTRY_COMPARE(question.size() + finished.size(), 1);
            QCOMPARE(question.size(), state == QLatin1String("unread") ? 0 : 1);
        }
        if (state == QLatin1String("unstored")) {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("readonly")));
            QSqlQuery(db().database()).exec(QStringLiteral("PRAGMA query_only = ON"));
            sync->resolveFirstSync(QStringLiteral("download"));
            QSqlQuery(db().database()).exec(QStringLiteral("PRAGMA query_only = OFF"));
            QCOMPARE(sync->status(), QStringLiteral("The changes from the server could not be saved"));
        } else if (state != QLatin1String("open") && state != QLatin1String("quit")
                   && state != QLatin1String("unread")) {
            sync->resolveFirstSync(QStringLiteral("cancel"));
            QCOMPARE(sync->status(), QStringLiteral("Connected — not synchronised"));
        }
        if (state == QLatin1String("restarted") || state == QLatin1String("quit")) {
            settle();
            sync = std::make_unique<SyncManager>();
        }
        if (state == QLatin1String("restored")) {
            sync->setPaused(true);
            sync->setPaused(false);
        }
        settle();
        m_server->requests.clear();

        QSignalSpy question(sync.get(), &SyncManager::firstSyncDecisionRequired);
        sync->syncOnStart();
        sync->syncSoon();
        sync->syncIfStale();
        for (QTimer *timer : sync->findChildren<QTimer *>()) {
            timer->setInterval(1);
            timer->start();
        }
        settle();
        QElapsedTimer clock;
        clock.start();
        sync->syncOnQuit();
        QVERIFY(clock.elapsed() < 500);
        settle();
        QCOMPARE(m_server->lines(), QStringList());
        QCOMPARE(question.size(), 0);
        QCOMPARE(cursor(), QString());
        QCOMPARE(db().totalBooks(), 1);
        QVERIFY(!sync->busy());
        QVERIFY(sync->status() != QStringLiteral("Connected"));
        QVERIFY(sync->property("undecided").toBool());

        // The question again, and only that.
        m_server->statuses.clear();
        sync->syncNow();
        QTRY_COMPARE(question.size(), 1);
        QCOMPARE(m_server->lines(), QStringList(QString::fromLatin1(PULL)));
        QCOMPARE(db().totalBooks(), 1);

        // Then as ever, after a restart as well.
        QSignalSpy finished(sync.get(), &SyncManager::syncFinished);
        sync->resolveFirstSync(QStringLiteral("download"));
        QCOMPARE(finished.size(), 1);
        QCOMPARE(db().totalBooks(), 2);
        QVERIFY(!sync->property("undecided").toBool());
        QCOMPARE(sync->status(), QStringLiteral("Connected"));
        sync = std::make_unique<SyncManager>();
        QVERIFY(!sync->property("undecided").toBool());
        m_server->requests.clear();
        sync->syncOnStart();
        QTRY_COMPARE(m_server->lines(), QStringList(QString::fromLatin1(SYNC)));
        settle();
    }

    // An upload that did not arrive is tried again by itself: it was decided.
    void a_decided_upload_goes_on()
    {
        m_server->answers[PULL] = syncAnswer({ remoteBook(QStringLiteral("Solaris")) });
        addLocalBook();
        SyncManager sync;
        QSignalSpy question(&sync, &SyncManager::firstSyncDecisionRequired);
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        sync.connectToServer(m_server->url(), EMAIL, QStringLiteral("made up"));
        QTRY_COMPARE(question.size(), 1);
        m_server->statuses[SYNC] = -1;
        sync.resolveFirstSync(QStringLiteral("upload"));
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(!finished.takeFirst().at(0).toBool());
        m_server->statuses.clear();
        hurry(sync);
        sync.syncSoon();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(finished.first().at(0).toBool());
        QCOMPARE(question.size(), 1);
        QVERIFY(movedOn());
    }

    // With books on both sides, as after an update from 1.9.
    void a_library_that_syncs_is_not_asked_about()
    {
        connected();
        addLocalBook();
        m_server->answers[SYNC] = syncAnswer({ remoteBook(QStringLiteral("Solaris")) });
        SyncManager sync;
        QSignalSpy question(&sync, &SyncManager::firstSyncDecisionRequired);
        QCOMPARE(sync.status(), QStringLiteral("Connected"));
        sync.syncOnStart();
        QTRY_VERIFY(movedOn());
        QCOMPARE(m_server->lines(), QStringList(QString::fromLatin1(SYNC)));
        QCOMPARE(db().totalBooks(), 2);
        QCOMPARE(question.size(), 0);
    }

    void a_rotation_of_an_ended_session_data()
    {
        QTest::addColumn<QString>("ended");
        QTest::addColumn<int>("status");
        for (const char *ended : { "signed out", "signed in again", "session adopted" }) {
            for (int status : { 200, 401 })
                QTest::addRow("%s, %d", ended, status) << QString::fromLatin1(ended) << status;
        }
    }

    // Its reply belongs to nobody: not kept, revoked, and no reason to sign out.
    void a_rotation_of_an_ended_session()
    {
        QFETCH(QString, ended);
        QFETCH(int, status);
        m_server->held = { REFRESH };
        m_server->statuses[REFRESH] = status;
        ApiClient api;
        QSignalSpy expired(&api, &ApiClient::sessionExpired);
        api.setBaseUrl(m_server->url());
        api.adoptTokens(EMAIL, oldToken(), QStringLiteral("first"));
        QList<bool> heard;
        api.post(QStringLiteral("/v1/sync"), { { "books", QJsonArray() } },
                 [&](const ApiClient::Response &res) { heard << res.ok; });
        api.getBytes(QStringLiteral("/v1/covers/a"), [&](const QByteArray &bytes) { heard << !bytes.isEmpty(); });
        QTRY_COMPARE(m_server->waiting.size(), 1);

        const QString mine = EMAIL + QStringLiteral(":refreshToken");
        QString now;
        if (ended == QLatin1String("signed in again")) {
            now = QStringLiteral("login");
            api.logIn(EMAIL, QStringLiteral("made up"), nullptr);
            QTRY_COMPARE(FakeKeychain::items.value(mine), now);
        } else if (ended == QLatin1String("session adopted")) {
            now = QStringLiteral("third");
            FakeKeychain::items[mine] = now;
            api.adoptTokens(EMAIL, goodToken(), now);
        } else {
            api.logOut();
            QTRY_COMPARE(m_server->revoked(), QStringList("first"));
        }
        const QStringList before = m_server->revoked();
        m_server->release();
        settle();
        QCOMPARE(heard, QList<bool>({ false, false }));
        QCOMPARE(m_server->revoked(), status == 200 ? before + QStringList("second") : before);
        QCOMPARE(FakeKeychain::items.value(mine), now);
        QCOMPARE(api.hasSession(), !now.isEmpty());
        QCOMPARE(expired.size(), 0);
        // What waited was about the old session.
        QVERIFY(!m_server->lines().contains(QString::fromLatin1(SYNC)));
    }

    // It neither waits for the old rotation nor shares its fate.
    void a_new_session_rotates_for_itself()
    {
        m_server->held = { REFRESH };
        ApiClient api;
        api.setBaseUrl(m_server->url());
        api.adoptTokens(EMAIL, oldToken(), QStringLiteral("first"));
        api.post(QStringLiteral("/v1/sync"), {}, nullptr);
        QTRY_COMPARE(m_server->waiting.size(), 1);
        api.adoptTokens(EMAIL, oldToken(), QStringLiteral("third"));
        bool ok = false;
        api.post(QStringLiteral("/v1/sync"), {}, [&](const ApiClient::Response &res) { ok = res.ok; });
        QTRY_COMPARE(m_server->waiting.size(), 2);
        QVERIFY(m_server->requests.last().body.contains("third"));
        QVERIFY(api.isRefreshing());
        m_server->release();
        QTRY_VERIFY(ok);
        settle();
        QVERIFY(!api.isRefreshing());
        QCOMPARE(m_server->lines().count(QString::fromLatin1(SYNC)), 1);
        QCOMPARE(m_server->revoked().size(), 1);
        QCOMPARE(FakeKeychain::items.value(EMAIL + QStringLiteral(":refreshToken")), QStringLiteral("second"));
    }

    // The old server gets back what it issued, and nothing of the new one's.
    void signing_out_during_a_rotation_data()
    {
        QTest::addColumn<bool>("elsewhere");
        QTest::newRow("and staying out") << false;
        QTest::newRow("and in at another server") << true;
    }

    void signing_out_during_a_rotation()
    {
        QFETCH(bool, elsewhere);
        connected(oldToken());
        m_server->held = { REFRESH };
        Server other;
        const QString otherToken = token(QDateTime::currentDateTimeUtc().addDays(3));
        other.answers = { { PULL, syncAnswer() }, { SYNC, syncAnswer() },
                          { LOGIN, json({ { "accessToken", otherToken }, { "refreshToken", "other" } }) } };
        SyncManager sync;
        hurry(sync);
        sync.syncOnStart();
        QTRY_COMPARE(m_server->waiting.size(), 1);
        sync.disconnectFromServer();
        if (elsewhere) {
            sync.connectToServer(other.url(), EMAIL, QStringLiteral("made up"));
            QTRY_COMPARE(other.lines().size(), 2);
        }
        settle();
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        m_server->release();
        settle();
        QCOMPARE(m_server->revoked(), QStringList({ "first", "second" }));
        QVERIFY(!m_server->requests.last().head.toLower().contains("authorization"));
        QVERIFY(!m_server->lines().contains(QString::fromLatin1(SYNC)));
        QCOMPARE(finished.size(), 0);
        QCOMPARE(sync.status(), elsewhere ? QStringLiteral("Connected") : QString());
        QVERIFY(!sync.busy());
        QCOMPARE(other.revoked(), QStringList());
        if (elsewhere) {
            QCOMPARE(FakeKeychain::items.value(EMAIL + QStringLiteral(":refreshToken")), QStringLiteral("other"));
            sync.syncNow();
            QTRY_COMPARE(finished.size(), 1);
            QVERIFY(finished.first().at(0).toBool());
            QVERIFY(other.requests.last().head.contains(otherToken.toLatin1()));
        } else {
            QVERIFY(FakeKeychain::items.isEmpty());
        }
    }

    // Also the reply to an exchange: its cursor would outlive the session.
    void signing_out_during_an_exchange()
    {
        connected();
        SyncManager sync;
        withSession(sync);
        m_server->answers[SYNC] = syncAnswer({ remoteBook(QStringLiteral("Solaris")) });
        m_server->held = { SYNC };
        sync.syncNow();
        QTRY_COMPARE(m_server->waiting.size(), 1);
        sync.disconnectFromServer();
        m_server->release();
        settle();
        QCOMPARE(db().totalBooks(), 0);
        QCOMPARE(cursor(), QString());
        QCOMPARE(sync.status(), QString());
        QVERIFY(FakeKeychain::items.isEmpty());
    }

    void signing_out_before_the_keychain_answers_data()
    {
        QTest::addColumn<QString>("next");
        QTest::newRow("and staying out") << QString();
        QTest::newRow("and in again") << EMAIL;
        QTest::newRow("and in as somebody else") << QStringLiteral("other@example.invalid");
    }

    void signing_out_before_the_keychain_answers()
    {
        QFETCH(QString, next);
        connected();
        const QString newToken = token(QDateTime::currentDateTimeUtc().addDays(3));
        m_server->answers[LOGIN] = json({ { "accessToken", newToken }, { "refreshToken", "login" } });
        FakeKeychain::held = true;
        SyncManager sync;
        hurry(sync);
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        sync.syncNow();
        sync.syncNow();
        sync.disconnectFromServer();
        if (!next.isEmpty()) {
            sync.connectToServer(m_server->url(), next, QStringLiteral("made up"));
            QTRY_COMPARE(m_server->lines().size(), 2);
            settle();
        }
        finished.clear();
        FakeKeychain::release();
        settle();
        QCOMPARE(finished.size(), 2);   // Both who waited are told no.
        QVERIFY(!finished.at(0).at(0).toBool() && !finished.at(1).at(0).toBool());
        if (next.isEmpty()) {
            QVERIFY(FakeKeychain::items.isEmpty());
            QCOMPARE(m_server->connections, 0);
            QCOMPARE(sync.status(), QString());
            return;
        }
        QCOMPARE(FakeKeychain::items.size(), 2);
        QCOMPARE(FakeKeychain::items.value(next + QStringLiteral(":refreshToken")), QStringLiteral("login"));
        QCOMPARE(sync.status(), QStringLiteral("Connected"));
        sync.syncNow();
        QTRY_COMPARE(finished.size(), 3);
        QVERIFY(m_server->requests.last().head.contains(newToken.toLatin1()));
    }

    // Sign-out while sync has not run yet: nothing was read, and all of it goes.
    void signing_out_without_a_session_empties_the_keychain()
    {
        connected();
        SyncManager sync;
        sync.disconnectFromServer();
        settle();
        QVERIFY(FakeKeychain::items.isEmpty());
        QCOMPARE(m_server->connections, 0);
    }

    void what_the_server_brings_into_an_empty_library_is_no_news_data()
    {
        QTest::addColumn<bool>("signingIn");
        QTest::newRow("a new library") << false;
        QTest::newRow("the first download") << true;
    }

    // Years of reading would come as thirty notifications in a row.
    void what_the_server_brings_into_an_empty_library_is_no_news()
    {
        QFETCH(bool, signingIn);
        QJsonArray books;
        const auto read = [&](int from, int to) {
            for (int n = from; n <= to; ++n)
                books << remoteBook(QStringLiteral("Book %1").arg(n),
                                    { { "uuid", QStringLiteral("c0000000-0000-4000-8000-%1").arg(n, 12, 10, QLatin1Char('0')) },
                                      { "status", "read" }, { "endDate", "2020-05-05" } });
        };
        read(1, 12);
        m_server->answers[signingIn ? PULL : SYNC] = syncAnswer(books);
        if (!signingIn)
            connected();

        SyncManager sync;
        hurry(sync);
        AchievementManager achievements;
        connect(&sync, &SyncManager::firstBooksArrived, &achievements, &AchievementManager::reload);   // As in main.cpp.
        QSignalSpy unlocked(&achievements, &AchievementManager::unlocked);
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        const auto earned = [](const char *key) {
            return value(QStringLiteral("SELECT count(shown_at) FROM achievements_unlocked WHERE key = '%1'")
                             .arg(QLatin1String(key))).toInt() == 1;
        };

        if (signingIn)
            sync.connectToServer(m_server->url(), EMAIL, QStringLiteral("made up"));
        else
            sync.syncOnStart();
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(db().totalBooks(), 12);
        achievements.recheck();   // The next edit, or the next launch.
        QCOMPARE(unlocked.size(), 0);
        QVERIFY(earned("library_10") && earned("read_1") && earned("read_5") && earned("read_10"));
        QVERIFY(!earned("library_25"));

        // From now on it is news, wherever it was read.
        read(13, 25);
        m_server->answers[SYNC] = syncAnswer(books);
        sync.syncNow();
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(db().totalBooks(), 25);
        achievements.recheck();
        QStringList keys;
        for (const auto &one : unlocked)
            keys << one.at(0).toString();
        QVERIFY2(keys.contains(QStringLiteral("library_25")), qPrintable(keys.join(QLatin1Char(' '))));
        QVERIFY(!keys.contains(QStringLiteral("library_10")));
    }

    void edits_are_sent_with_the_next_exchange_data()
    {
        QTest::addColumn<QString>("when");
        QTest::newRow("after an exchange") << "after";
        QTest::newRow("during an exchange") << "during";
        QTest::newRow("during the first look at an empty server") << "empty";
        QTest::newRow("during a first download") << "download";
        QTest::newRow("during a first upload") << "upload";
        QTest::newRow("with a cursor of 1.9 still to come") << "1.9";
        QTest::newRow("with such a cursor, offline at first") << "1.9 offline";
        QTest::newRow("made in 1.9, with such a cursor") << "1.9 before";
        QTest::newRow("after the clock was set back") << "back";
        QTest::newRow("after the clock was set back, offline at first") << "back offline";
    }

    // Whatever the server's clock says: here it is decades ahead.
    void edits_are_sent_with_the_next_exchange()
    {
        QFETCH(QString, when);
        const bool first = when == QLatin1String("empty") || when == QLatin1String("download")
                           || when == QLatin1String("upload");
        const bool old = when.startsWith(QLatin1String("1.9"));
        const bool back = when.startsWith(QLatin1String("back"));
        if (!first)
            connected();
        if (old)
            QSettings().setValue(QStringLiteral("sync/cursor"), SERVER_TIME);
        if (when == QLatin1String("download"))
            m_server->answers[PULL] = syncAnswer({ remoteBook(QStringLiteral("Solaris")) });
        if (when == QLatin1String("upload")) {
            Book book;
            book.title = QStringLiteral("Eden");
            book.author = QStringLiteral("Lem");
            book.status = QStringLiteral("planned");
            QVERIFY(db().insertBook(book) > 0);
        }

        const auto edit = [] { QVERIFY(db().addTagWithColor(QStringLiteral("mine"), QStringLiteral("#111111"))); };
        if (when == QLatin1String("1.9 before"))
            edit();
        QTest::qWait(5);
        SyncManager sync;
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        QTest::qWait(5);   // What follows is later than the start.
        if (back) {        // An exchange was made ten minutes from now.
            QSettings().setValue(QStringLiteral("sync/cursor"),
                                 Library::instant(QDateTime::currentDateTimeUtc().addSecs(600)));
        }
        const auto sent = [this] {
            const QJsonArray tags = QJsonDocument::fromJson(m_server->requests.last().body)["tags"].toArray();
            return m_server->requests.last().line == SYNC
                   && std::any_of(tags.begin(), tags.end(), [](const QJsonValue &tag) { return tag["name"].toString() == QLatin1String("mine"); });
        };
        if (when == QLatin1String("after") || when == QLatin1String("during") || first) {
            const QByteArray line = when == QLatin1String("empty") || when == QLatin1String("download") ? PULL : SYNC;
            if (when != QLatin1String("after"))
                m_server->held = { line };
            if (first)
                sync.connectToServer(m_server->url(), EMAIL, QStringLiteral("made up"));
            else
                sync.syncNow();
            if (when != QLatin1String("after")) {
                QTRY_COMPARE(m_server->waiting.size(), 1);
                edit();
                m_server->release();
            }
            QTRY_COMPARE(finished.size(), 1);
            QVERIFY(finished.takeFirst().at(0).toBool());
            QVERIFY(movedOn());
        }
        if (when == QLatin1String("after") || back || (old && when != QLatin1String("1.9 before")))
            edit();
        QTest::qWait(5);
        if (when.endsWith(QLatin1String("offline"))) {
            m_server->statuses[SYNC] = -1;
            sync.syncNow();
            QTRY_COMPARE(finished.size(), 1);
            QVERIFY(!finished.takeFirst().at(0).toBool());
            m_server->statuses.clear();
        }
        sync.syncNow();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(finished.takeFirst().at(0).toBool());
        QVERIFY(sent());

        // Once.
        QTest::qWait(5);
        sync.syncNow();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(m_server->requests.last().line == SYNC && !sent());
    }

    // Version 1.9 lost them. The view has to hear of it, though no row is new.
    void tags_come_back_with_the_next_exchange()
    {
        connected();
        SyncManager sync;
        withSession(sync);
        QJsonObject bare = remoteBook(QStringLiteral("Solaris"));
        bare.remove(QStringLiteral("tags"));
        QCOMPARE(SyncRepository(db().database()).applyChanges({ { "books", QJsonArray{ bare } } }), 1);
        m_server->answers[SYNC] = syncAnswer({ remoteBook(QStringLiteral("Solaris")) });
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        QSignalSpy applied(&sync, &SyncManager::remoteChangesApplied);
        sync.syncNow();
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(db().fetchTagsForBook(value(QStringLiteral("SELECT id FROM books")).toInt()), QStringList("sf"));
        QCOMPARE(applied.size(), 1);
        sync.syncNow();
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(applied.size(), 1);   // Once is enough.
    }

    void a_library_that_cannot_be_read_may_hold_books()
    {
        SyncManager sync;
        FirstStart first(sync);
        QVERIFY(!first.holdsBooks());
        QVERIFY(QSqlQuery(db().database()).exec(QStringLiteral("ALTER TABLE books RENAME TO lost")));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^bookCount:")));
        QVERIFY(first.holdsBooks());
    }

    void a_first_load_ends_the_pause_data()
    {
        QTest::addColumn<bool>("chosenFirst");
        QTest::newRow("the window hears of the end first") << true;
        QTest::newRow("the window hears of it last") << false;
    }

    // Connections run in the order they were made, which nobody looks at.
    void a_first_load_ends_the_pause()
    {
        QFETCH(bool, chosenFirst);
        connected();
        SyncManager sync;
        hurry(sync);
        FirstStart first(sync);
        BackupManager backup;
        const auto window = [&] {
            connect(&backup, &BackupManager::restoreFinished, this, [&first](bool ok) { QVERIFY(ok && first.choose()); });
        };
        if (chosenFirst)
            window();
        pauseDuringRestores(backup, sync, first);
        if (!chosenFirst)
            window();
        QVERIFY(backup.restoreFrom(OLD_ARCHIVE, false));
        QVERIFY(!sync.paused());
        QTRY_VERIFY(movedOn());
        settle();
    }

    void a_rejected_session_sends_nothing_more_data()
    {
        QTest::addColumn<bool>("cover");
        QTest::addColumn<bool>("early");
        QTest::newRow("a cover waits") << true << true;
        QTest::newRow("no cover") << false << true;
        QTest::newRow("a cover, the token refused later") << true << false;
        QTest::newRow("no cover, the token refused later") << false << false;
    }

    // Least of all the library, without a token.
    void a_rejected_session_sends_nothing_more()
    {
        QFETCH(bool, cover);
        QFETCH(bool, early);
        connected(early ? oldToken() : goodToken());
        QTemporaryDir pictures;
        Book book;
        book.title = QStringLiteral("Solaris");
        book.author = QStringLiteral("Lem");
        book.status = QStringLiteral("planned");
        if (cover) {
            QFile file(pictures.filePath(QStringLiteral("cover.png")));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QByteArray::fromHex("89504e470d0a1a0a0000000d4948445200000001000000010802000000907753de"));
            file.close();
            book.coverImagePath = file.fileName();
        }
        QVERIFY(db().insertBook(book) > 0);
        m_server->statuses = { { REFRESH, 401 }, { SYNC, 401 }, { COVERS, 401 } };
        SyncManager sync;
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        sync.syncNow();
        QTRY_COMPARE(finished.size(), 1);
        settle();
        QCOMPARE(finished.size(), 1);
        QVERIFY(!finished.first().at(0).toBool());
        QCOMPARE(sync.status(), QStringLiteral("Signed out — sign in again"));
        QVERIFY(!sync.busy());
        QCOMPARE(m_server->lines().last(), QString::fromLatin1(REFRESH));
        for (const Request &request : std::as_const(m_server->requests))
            QVERIFY(request.line == REFRESH || request.head.toLower().contains("authorization: bearer a."));

        // Nor does the next one, until there is a session again.
        const qsizetype sent = m_server->requests.size();
        sync.syncNow();
        settle();
        QCOMPARE(m_server->requests.size(), sent);
        QVERIFY(!sync.busy());
        m_server->statuses.clear();
        sync.connectToServer(m_server->url(), EMAIL, QStringLiteral("made up"));
        QTRY_COMPARE(sync.status(), QStringLiteral("Connected"));
        QVERIFY(m_server->lines().contains(QString::fromLatin1(LOGIN)));
    }

    // A refresh token alone, and no way to use it: that is being offline.
    void nothing_goes_out_without_a_token()
    {
        connected(QString());
        m_server->statuses[REFRESH] = -1;
        SyncManager sync;
        QSignalSpy finished(&sync, &SyncManager::syncFinished);
        sync.syncNow();
        QTRY_COMPARE(finished.size(), 1);
        settle();
        QVERIFY(!m_server->lines().contains(QString::fromLatin1(SYNC)));
        QCOMPARE(sync.status(), QStringLiteral("Offline — will retry"));
        QCOMPARE(FakeKeychain::items.value(EMAIL + QStringLiteral(":refreshToken")), QStringLiteral("first"));
    }

    void a_request_without_a_session_is_refused()
    {
        ApiClient api;
        api.setBaseUrl(m_server->url());
        QList<int> heard;
        const auto hear = [&](const ApiClient::Response &res) { heard << (res.ok ? 0 : res.httpStatus); };
        api.get(QStringLiteral("/v1/sync"), hear);
        api.post(QStringLiteral("/v1/sync"), { { "books", QJsonArray() } }, hear);
        api.postFile(QStringLiteral("/v1/covers"), QStringLiteral("a.png"), "a", hear);
        QVERIFY(heard.isEmpty());   // An answer comes later, here too.
        QTRY_COMPARE(heard, QList<int>({ 401, 401, 401 }));
        QCOMPARE(m_server->connections, 0);
    }

    // The button says "Start a new library", but here it only stores the choice.
    void choosing_again_after_a_load_deletes_nothing()
    {
        connected();
        SyncManager sync;
        FirstStart first(sync);
        QVERIFY(!first.holdsBooks());
        BackupManager backup;
        pauseDuringRestores(backup, sync, first);
        QVERIFY(backup.restoreFrom(OLD_ARCHIVE, false));
        const auto held = [] {
            return value(QStringLiteral("SELECT (SELECT group_concat(id || title || client_updated_at) FROM books) || ' ' "
                                        "|| (SELECT count(*) FROM sync_tombstones) || ' ' || (SELECT count(*) FROM book_tags) || ' ' || (SELECT count(*) FROM reading_sessions)"))
                .toString();
        };
        const QString before = held();
        QVERIFY(db().totalBooks() > 0);

        QSqlQuery(db().database()).exec(QStringLiteral("PRAGMA query_only = ON"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^setChosen error")));
        const bool stored = first.choose();
        QSqlQuery(db().database()).exec(QStringLiteral("PRAGMA query_only = OFF"));
        QVERIFY(!stored);
        QVERIFY(sync.paused());
        QVERIFY(first.holdsBooks());

        QVERIFY(first.choose());
        QCOMPARE(held(), before);
    }

    void a_restore_pauses_and_puts_back_data()
    {
        QTest::addColumn<bool>("paused");
        QTest::addColumn<QString>("archive");
        QTest::addColumn<bool>("restored");
        QTest::newRow("from Settings") << false << OLD_ARCHIVE << true;
        QTest::newRow("from Settings, failed") << false << QStringLiteral("/nowhere.zip") << false;
        QTest::newRow("before the choice") << true << OLD_ARCHIVE << true;
        QTest::newRow("before the choice, failed") << true << QStringLiteral("/nowhere.zip") << false;
    }

    void a_restore_pauses_and_puts_back()
    {
        QFETCH(bool, paused);
        QFETCH(QString, archive);
        QFETCH(bool, restored);
        connected();
        if (!paused)
            QVERIFY(db().setChosen());
        SyncManager sync;
        withSession(sync);
        for (QTimer *timer : sync.findChildren<QTimer *>())
            timer->setInterval(60000);
        m_server->answers[SYNC] = syncAnswer({ remoteBook(QStringLiteral("From the server")) });
        m_server->held = { SYNC };
        sync.syncNow();
        QTRY_COMPARE(m_server->waiting.size(), 1);
        FirstStart first(sync);
        QCOMPARE(sync.paused(), paused);
        BackupManager backup;
        pauseDuringRestores(backup, sync, first);

        QList<bool> during;
        connect(&backup, &BackupManager::restoreStarted, this, [&] { during << sync.paused(); });
        connect(&backup, &BackupManager::libraryReplaced, this, [&] { during << sync.paused(); });
        if (!restored)
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*")));
        QCOMPARE(backup.restoreFrom(archive, false), restored);
        QCOMPARE(during, QList<bool>(restored ? 2 : 1, true));
        QCOMPARE(sync.paused(), paused);
        QVERIFY(!sync.busy());

        // The exchange from before is about the library from before.
        m_server->release();
        settle();
        QCOMPARE(value(QStringLiteral("SELECT count(*) FROM books WHERE title = 'From the server'")).toInt(), 0);
        QCOMPARE(cursor(), OLD_CURSOR);
        QCOMPARE(m_server->requests.size(), 1);
    }
};

int main(int argc, char *argv[])
{
    // As in tst_backup: sync writes its log and covers into the application's directory.
    QTemporaryDir home;
    qputenv("HOME", QFile::encodeName(home.path()));
    qputenv("CFFIXED_USER_HOME", QFile::encodeName(home.path()));
    QCoreApplication app(argc, argv);
    if (qEnvironmentVariableIsEmpty("BOOKWORM_DB_FILE"))
        qFatal("Run through tests/run-db-tests.sh");
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QCoreApplication::setOrganizationName(QStringLiteral("sqtx"));
    QCoreApplication::setApplicationName(QStringLiteral("BookWorm-tst_sync"));
    QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);

    const QString data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!home.isValid() || !settings.isValid() || !data.startsWith(home.path() + QLatin1Char('/')))
        qFatal("The application data directory is not a temporary one: %s", qPrintable(data));

    TestSync test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_sync.moc"
