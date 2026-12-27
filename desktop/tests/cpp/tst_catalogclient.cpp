#include <QtTest>
#include <QBuffer>
#include <QCryptographicHash>
#include <QImage>
#include <QJSEngine>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QTcpServer>
#include <QTcpSocket>

#include "catalog/catalogclient.h"
#include "constants.h"

namespace {

QByteArray response(const QByteArray &status, const QByteArray &body,
                    const QByteArray &headers = {})
{
    return "HTTP/1.1 " + status + "\r\nContent-Length: " + QByteArray::number(body.size())
           + "\r\nConnection: close\r\n" + headers + "\r\n" + body;
}

/** Answers each path with prepared bytes; an unknown path is never answered. */
class Server : public QTcpServer
{
public:
    Server()
    {
        setProxy(QNetworkProxy::NoProxy);
        connect(this, &QTcpServer::newConnection, this, [this]() {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                QByteArray head = socket->property("head").toByteArray() + socket->readAll();
                socket->setProperty("head", head);
                if (!head.contains("\r\n\r\n"))
                    return;
                requests << head;
                const QByteArray path = head.split(' ').value(1);
                if (!answers.contains(path))
                    return;
                socket->write(answers.value(path));
                if (!keepOpen.contains(path))
                    socket->disconnectFromHost();
            });
        });
        listen(QHostAddress::LocalHost);
    }

    QString url(const QString &path) const
    {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path);
    }

    QHash<QByteArray, QByteArray> answers;
    QSet<QByteArray> keepOpen;
    QList<QByteArray> requests;
};

/** Sends everything not addressed to this machine into a local trap. */
class Trap : public QNetworkProxyFactory
{
public:
    explicit Trap(quint16 port) : m_port(port) {}
    QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &query) override
    {
        if (query.peerHostName() == QLatin1String("127.0.0.1"))
            return {QNetworkProxy(QNetworkProxy::NoProxy)};
        return {QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), m_port)};
    }
private:
    quint16 m_port;
};

QByteArray picture(const char *format, int side = 40,
                   QImage::Format pixels = QImage::Format_RGB32)
{
    QImage image(side, side, pixels);
    image.fill(0);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return bytes;
}

QString hashName(const QByteArray &bytes, const char *suffix)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex())
           + QLatin1Char('.') + QLatin1String(suffix);
}

/** A client, a server and a JS engine that records every callback. */
struct Fixture
{
    Fixture()
        : coverDir(dir.filePath(QStringLiteral("catalog-covers")))
        , client(coverDir, [this](const QString &path) { return used.contains(path); })
    {
        client.setTestMode(server.serverPort());
        engine.evaluate(QStringLiteral("var calls = []"));
    }

    QJSValue callback()
    {
        return engine.evaluate(QStringLiteral(
            "(function() { calls.push(Array.prototype.slice.call(arguments)) })"));
    }

    int calls() { return engine.evaluate(QStringLiteral("calls.length")).toInt(); }

    QJSValue arg(int call, int index)
    {
        return engine.globalObject().property(QStringLiteral("calls")).property(call).property(index);
    }

    QString cover(const QByteArray &body)
    {
        server.answers["/c"] = response("200 OK", body);
        const int before = calls();
        client.fetchCover(server.url("/c"), callback());
        if (!QTest::qWaitFor([&]() { return calls() > before; }))
            return QStringLiteral("no callback");
        return arg(before, 0).toString();
    }

    QStringList saved() const { return QDir(coverDir).entryList(QDir::Files | QDir::Hidden); }

    QTemporaryDir dir;
    QString coverDir;
    QSet<QString> used;
    Server server;
    QJSEngine engine;
    CatalogClient client;
};

void write(const QString &path)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
}

} // namespace

class TestCatalogClient : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QNetworkProxyFactory::setApplicationProxyFactory(new Trap(m_trap.serverPort()));
    }

    void init() { m_trap.requests.clear(); }

    void timeoutDefaultsToFifteenSeconds() { QCOMPARE(CatalogClient::TIMEOUT_MS, 15000); }

    void getReturnsBody()
    {
        Fixture f;
        f.server.answers["/a"] = response("200 OK", "zażółć");
        const int id = f.client.get(f.server.url("/a"), f.callback());
        QVERIFY(id > 0);
        QCOMPARE(f.calls(), 0);
        QTRY_COMPARE(f.calls(), 1);
        QCOMPARE(f.arg(0, 0).toBool(), true);
        QCOMPARE(f.arg(0, 1).toString(), QStringLiteral("zażółć"));
    }

    void requestsIdentifyNothingElse()
    {
        Fixture f;
        f.server.answers["/a"] = response("200 OK", "", "Set-Cookie: id=1; Path=/\r\n");
        f.client.get(f.server.url("/a"), f.callback());
        QTRY_COMPARE(f.calls(), 1);
        f.client.get(f.server.url("/a"), f.callback());
        QTRY_COMPARE(f.calls(), 2);
        const QByteArray sent = f.server.requests.last().toLower();
        QVERIFY(sent.contains("\r\nuser-agent: bookworm/" + QByteArray(BookWorm::Config::APP_VERSION) + "\r\n"));
        QVERIFY(sent.contains("\r\naccept-language: *\r\n"));
        QVERIFY(!sent.contains("cookie:"));
        QVERIFY(!sent.contains("referer:"));
    }

    void notFoundIsAnEmptyAnswer()
    {
        Fixture f;
        f.server.answers["/a"] = response("404 Not Found", "<html>gone</html>");
        f.client.get(f.server.url("/a"), f.callback());
        QTRY_COMPARE(f.calls(), 1);
        QCOMPARE(f.arg(0, 0).toBool(), true);
        QCOMPARE(f.arg(0, 1).toString(), QString());
    }

    void serverErrorIsNotOk()
    {
        Fixture f;
        f.server.answers["/a"] = response("500 Internal Server Error", "broken");
        f.client.get(f.server.url("/a"), f.callback());
        QTRY_COMPARE(f.calls(), 1);
        QCOMPARE(f.arg(0, 0).toBool(), false);
        QCOMPARE(f.arg(0, 1).toString(), QString());
    }

    void timeoutIsNotOk()
    {
        Fixture f;
        f.client.setTimeout(200);
        f.client.get(f.server.url("/silent"), f.callback());
        QTRY_COMPARE_WITH_TIMEOUT(f.calls(), 1, 3000);
        QCOMPARE(f.arg(0, 0).toBool(), false);
    }

    void textOverTheLimitIsNotOk()
    {
        Fixture f;
        f.server.answers["/a"] = "HTTP/1.1 200 OK\r\n\r\n" + QByteArray(10 * 1024 * 1024 + 1, 'a');
        f.server.keepOpen << "/a";
        f.client.get(f.server.url("/a"), f.callback());
        QTRY_COMPARE_WITH_TIMEOUT(f.calls(), 1, 5000);
        QCOMPARE(f.arg(0, 0).toBool(), false);
        QCOMPARE(f.arg(0, 1).toString(), QString());
    }

    void refusesOtherHosts()
    {
        Fixture f;
        Server other;
        const QStringList urls = {
            QStringLiteral("https://example.com/"),
            QStringLiteral("http://openlibrary.org/"),
            QStringLiteral("https://openlibrary.org.example.com/"),
            QStringLiteral("https://openlibrary.org:8443/"),
            QStringLiteral("file:///etc/hosts"),
            other.url("/a"),
        };
        for (const QString &url : urls)
            f.client.get(url, f.callback());
        QCOMPARE(f.calls(), 0);
        QTRY_COMPARE(f.calls(), urls.size());
        for (int i = 0; i < urls.size(); ++i)
            QCOMPARE(f.arg(i, 0).toBool(), false);
        QTest::qWait(100);
        QVERIFY(m_trap.requests.isEmpty());
        QVERIFY(other.requests.isEmpty());
    }

    void getRedirectElsewhereIsRefused()
    {
        Fixture f;
        Server other;
        other.answers["/b"] = response("200 OK", "other");
        const QStringList targets = {other.url("/b"), QStringLiteral("https://example.com/"),
                                     QStringLiteral("http://openlibrary.org/")};
        for (int i = 0; i < targets.size(); ++i) {
            f.server.answers["/a"] = response("302 Found", "", "Location: " + targets[i].toUtf8() + "\r\n");
            f.client.get(f.server.url("/a"), f.callback());
            QTRY_COMPARE(f.calls(), i + 1);
            QCOMPARE(f.arg(i, 0).toBool(), false);
        }
        QTest::qWait(100);
        QVERIFY(other.requests.isEmpty());
        QVERIFY(m_trap.requests.isEmpty());
    }

    void coverRefusesPlainHttp()
    {
        Fixture f;
        Server other;
        f.server.answers["/a"] = response("302 Found", "", "Location: http://example.com/x.png\r\n");
        f.client.fetchCover(QStringLiteral("http://example.com/x.png"), f.callback());
        f.client.fetchCover(other.url("/x"), f.callback());
        f.client.fetchCover(f.server.url("/a"), f.callback());
        QTRY_COMPARE(f.calls(), 3);
        for (int i = 0; i < 3; ++i)
            QCOMPARE(f.arg(i, 0).toString(), QString());
        QTest::qWait(100);
        QVERIFY(m_trap.requests.isEmpty());
        QVERIFY(other.requests.isEmpty());
    }

    void coverAcceptsAnyHttpsHost()
    {
        Fixture f;
        // The trap never answers, so the deadline ends the request.
        f.client.setTimeout(500);
        f.client.fetchCover(QStringLiteral("https://publisher.invalid/x.png"), f.callback());
        QTRY_COMPARE(f.calls(), 1);
        QCOMPARE(m_trap.requests.size(), 1);
        QVERIFY(m_trap.requests.first().startsWith("CONNECT publisher.invalid:443"));
    }

    void cancelledCallbackIsNeverCalled()
    {
        Fixture f;
        f.server.answers["/a"] = response("200 OK", "a");
        f.server.answers["/c"] = response("200 OK", picture("PNG"));
        f.client.cancel(f.client.get(f.server.url("/a"), f.callback()));
        f.client.cancel(f.client.fetchCover(f.server.url("/c"), f.callback()));
        f.client.cancel(f.client.get(QStringLiteral("https://example.com/"), f.callback()));
        const int inFlight = f.client.get(f.server.url("/silent"), f.callback());
        QTRY_VERIFY(!f.server.requests.isEmpty());
        f.client.cancel(inFlight);
        f.client.cancel(12345);
        QTest::qWait(300);
        QCOMPARE(f.calls(), 0);
        QVERIFY(f.saved().isEmpty());
    }

    void destroyedEngineIsNotCalled()
    {
        QTemporaryDir dir;
        Server server;
        server.answers["/a"] = response("200 OK", "a");
        CatalogClient client(dir.path(), [](const QString &) { return false; });
        client.setTestMode(server.serverPort());
        {
            QJSEngine engine;
            client.get(server.url("/a"), engine.evaluate(QStringLiteral("(function() {})")));
        }
        QTRY_VERIFY(!server.requests.isEmpty());
        QTest::qWait(200);
    }

    void destroyedClientCallsNothing()
    {
        QTemporaryDir dir;
        Server server;
        QJSEngine engine;
        engine.evaluate(QStringLiteral("var called = false"));
        {
            CatalogClient client(dir.path(), [](const QString &) { return false; });
            client.setTestMode(server.serverPort());
            const QJSValue callback = engine.evaluate(QStringLiteral("(function() { called = true })"));
            client.get(server.url("/silent"), callback);
            QTRY_VERIFY(!server.requests.isEmpty());
            client.get(QStringLiteral("https://example.com/"), callback);
        }
        QTest::qWait(100);
        QCOMPARE(engine.evaluate(QStringLiteral("called")).toBool(), false);
    }

    void coverIsSavedUnderItsHash()
    {
        Fixture f;
        const QByteArray png = picture("PNG");
        const QByteArray jpeg = picture("JPG");
        QCOMPARE(f.cover(png), QDir(f.coverDir).filePath(hashName(png, "png")));
        QCOMPARE(f.cover(jpeg), QDir(f.coverDir).filePath(hashName(jpeg, "jpg")));
        QFile saved(QDir(f.coverDir).filePath(hashName(png, "png")));
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), png);
    }

    void sameCoverTwiceIsASuccess()
    {
        Fixture f;
        const QByteArray png = picture("PNG");
        const QString first = f.cover(png);
        QCOMPARE(f.cover(png), first);
        QCOMPARE(f.saved().size(), 1);
    }

    void coverFollowsRedirect()
    {
        Fixture f;
        const QByteArray png = picture("PNG");
        f.server.answers["/real"] = response("200 OK", png);
        f.server.answers["/a"] = response("302 Found", "", "Location: /real\r\n");
        f.client.fetchCover(f.server.url("/a"), f.callback());
        QTRY_COMPARE(f.calls(), 1);
        QCOMPARE(f.arg(0, 0).toString(), QDir(f.coverDir).filePath(hashName(png, "png")));
    }

    void webPageIsNotACover()
    {
        Fixture f;
        QCOMPARE(f.cover("<!DOCTYPE html><html><body>No cover</body></html>"), QString());
        QCOMPARE(f.cover("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"9\" height=\"9\"/>"), QString());
        QCOMPARE(f.cover(""), QString());
        QVERIFY(f.saved().isEmpty());
    }

    void brokenImageIsNotACover()
    {
        Fixture f;
        // A GIF that states its size and stops before any pixel.
        QCOMPARE(f.cover(QByteArray("GIF89a\x28\0\x28\0\0\0\0", 13)), QString());
        QVERIFY(f.saved().isEmpty());
    }

    void hugeImageIsNotACover()
    {
        Fixture f;
        QCOMPARE(f.cover(picture("PNG", 7000, QImage::Format_Mono)), QString());
        QVERIFY(f.saved().isEmpty());
    }

    void missingCoverIsNotACover()
    {
        Fixture f;
        f.server.answers["/a"] = response("404 Not Found", picture("PNG"));
        f.client.fetchCover(f.server.url("/a"), f.callback());
        QTRY_COMPARE(f.calls(), 1);
        QCOMPARE(f.arg(0, 0).toString(), QString());
        QVERIFY(f.saved().isEmpty());
    }

    void coverOverTheLimitIsRefused()
    {
        Fixture f;
        // Valid image bytes first, and no end: only the size can stop it.
        f.server.answers["/a"] = "HTTP/1.1 200 OK\r\nContent-Length: 20000000\r\n\r\n"
                                 + picture("PNG") + QByteArray(10 * 1024 * 1024, '\0');
        f.server.keepOpen << "/a";
        f.client.fetchCover(f.server.url("/a"), f.callback());
        QTRY_COMPARE_WITH_TIMEOUT(f.calls(), 1, 5000);
        QCOMPARE(f.arg(0, 0).toString(), QString());
        QVERIFY(f.saved().isEmpty());
    }

    void discardDeletesAnUnusedCover()
    {
        Fixture f;
        const QString path = f.cover(picture("PNG"));
        f.client.discardCover(path);
        QVERIFY(!QFile::exists(path));
    }

    void discardKeepsACoverInUse()
    {
        Fixture f;
        const QString path = f.cover(picture("PNG"));
        f.used << path;
        f.client.discardCover(path);
        QVERIFY(QFile::exists(path));
    }

    // Another run, or another book, may be counting on it.
    void discardKeepsAFileThatWasThereBefore()
    {
        Fixture f;
        const QByteArray png = picture("PNG");
        const QString path = QDir(f.coverDir).filePath(hashName(png, "png"));
        QVERIFY(QDir().mkpath(f.coverDir));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(png);
        file.close();

        QCOMPARE(f.cover(png), path);
        f.client.discardCover(path);
        QVERIFY(QFile::exists(path));
    }

    void discardDeletesItsOwnCoverFetchedTwice()
    {
        Fixture f;
        const QByteArray png = picture("PNG");
        const QString path = f.cover(png);
        QCOMPARE(f.cover(png), path);
        f.client.discardCover(path);
        QVERIFY(!QFile::exists(path));
    }

    // Once deleted, a file that comes back under the name is somebody else's.
    void discardForgetsWhatItDeleted()
    {
        Fixture f;
        const QString path = f.cover(picture("PNG"));
        f.client.discardCover(path);
        QVERIFY(!QFile::exists(path));
        write(path);
        f.client.discardCover(path);
        QVERIFY(QFile::exists(path));
    }

    void discardIgnoresFilesElsewhere()
    {
        Fixture f;
        // Under the name of a cover of its own, so only the place tells them apart.
        const QString name = QFileInfo(f.cover(picture("PNG"))).fileName();
        QVERIFY(!name.isEmpty());
        const QString outside = f.dir.filePath(name);
        const QString link = f.coverDir + QStringLiteral("/link.png");
        QVERIFY(QDir(f.coverDir).mkdir(QStringLiteral("sub")));
        const QString nested = f.coverDir + QStringLiteral("/sub/") + name;
        write(outside);
        write(nested);
        QVERIFY(QFile::link(outside, link));

        f.client.discardCover(outside);
        f.client.discardCover(f.coverDir + QStringLiteral("/../") + name);
        f.client.discardCover(link);
        f.client.discardCover(nested);
        f.client.discardCover(f.coverDir);
        f.client.discardCover(QString());

        QVERIFY(QFile::exists(outside));
        QVERIFY(QFile::exists(nested));
        QVERIFY(QFile::exists(f.coverDir));
    }

private:
    Server m_trap;
};

QTEST_GUILESS_MAIN(TestCatalogClient)

#include "tst_catalogclient.moc"
