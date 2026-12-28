#include "catalogclient.h"
#include "../constants.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>

namespace {

constexpr qsizetype MAX_BYTES = 10 * 1024 * 1024;

/** A few megabytes of file can claim gigabytes of picture. */
constexpr qint64 MAX_PIXELS = 40'000'000;

} // namespace

CatalogClient::CatalogClient(const QString &coverDir, std::function<bool(const QString &)> inUse,
                             QObject *parent)
    : QObject(parent)
    , m_coverDir(coverDir)
    , m_inUse(std::move(inUse))
{
}

CatalogClient::~CatalogClient()
{
    // Aborting emits finished, which must not reach a half-destroyed client.
    for (const Request &request : std::as_const(m_requests)) {
        if (request.reply) {
            request.reply->disconnect(this);
            request.reply->abort();
        }
    }
}

int CatalogClient::get(const QString &url, const QJSValue &callback)
{
    return start(url, callback, false);
}

int CatalogClient::fetchCover(const QString &url, const QJSValue &callback)
{
    return start(url, callback, true);
}

void CatalogClient::cancel(int id)
{
    const Request request = m_requests.take(id);
    if (request.reply)
        request.reply->abort();
}

bool CatalogClient::allowed(const QUrl &url, bool cover) const
{
    if (m_testPort && url.scheme() == QLatin1String("http")
        && url.host() == QLatin1String("127.0.0.1") && url.port() == m_testPort)
        return true;
    if (!url.isValid() || url.scheme() != QLatin1String("https") || url.host().isEmpty())
        return false;
    if (cover)
        return true;

    const QString host = url.host();
    return url.port(443) == 443
           && (host == QLatin1String("data.bn.org.pl") || host == QLatin1String("openlibrary.org")
               || host == QLatin1String("e-isbn.pl"));
}

int CatalogClient::start(const QString &address, const QJSValue &callback, bool cover)
{
    const int id = ++m_lastId;
    m_requests.insert(id, {callback, nullptr, cover, {}});

    const QUrl url(address);
    if (!allowed(url, cover)) {
        QTimer::singleShot(0, this, [this, id]() { finish(id, false); });
        return id;
    }

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("BookWorm/%1").arg(QLatin1String(BookWorm::Config::APP_VERSION)));
    // Qt would otherwise send the system's languages.
    request.setRawHeader("Accept-Language", "*");
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    // Every hop is checked before it is requested, which no built-in policy does.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::UserVerifiedRedirectPolicy);
    request.setMaximumRedirectsAllowed(10);

    QNetworkReply *reply = m_network.get(request);
    m_requests[id].reply = reply;

    connect(reply, &QNetworkReply::redirected, this, [this, reply, cover](const QUrl &target) {
        if (allowed(reply->url().resolved(target), cover))
            emit reply->redirectAllowed();
        else
            reply->abort();
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, id]() { read(id); });
    connect(reply, &QNetworkReply::finished, this, [this, id, reply]() {
        reply->deleteLater();
        read(id);
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool notFound = status == 404;
        const bool ok = notFound || (reply->error() == QNetworkReply::NoError
                                     && status >= 200 && status < 300);
        if (notFound && m_requests.contains(id))
            m_requests[id].data.clear();
        finish(id, ok);
    });
    QTimer::singleShot(m_timeout, reply, [reply]() { reply->abort(); });

    return id;
}

/** Stops an oversized reply as it arrives, without waiting for its end. */
void CatalogClient::read(int id)
{
    const auto request = m_requests.find(id);
    if (request == m_requests.end() || !request->reply->isOpen())
        return;

    request->data += request->reply->readAll();
    if (request->data.size() > MAX_BYTES) {
        QNetworkReply *reply = request->reply;
        finish(id, false);
        reply->abort();
    }
}

void CatalogClient::finish(int id, bool ok)
{
    if (!m_requests.contains(id))
        return;

    // Taken first: the callback may well start or cancel requests.
    Request request = m_requests.take(id);
    if (!request.callback.isCallable())
        return;

    QJSValueList arguments;
    if (request.cover)
        arguments << QJSValue(ok ? saveCover(request.data) : QString());
    else
        arguments << QJSValue(ok) << QJSValue(ok ? QString::fromUtf8(request.data) : QString());

    const QJSValue result = request.callback.call(arguments);
    if (result.isError())
        qWarning() << "Catalogue callback failed:" << result.toString();
}

/** @returns the saved file, or "" when @p data is not a usable picture. */
QString CatalogClient::saveCover(const QByteArray &data)
{
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setDecideFormatFromContent(true);

    // Named formats only: installed plugins also read SVG and PDF.
    const QByteArray format = reader.format();
    if (format != "jpeg" && format != "png" && format != "webp" && format != "gif")
        return {};
    const QSize size = reader.size();
    if (!size.isValid() || qint64(size.width()) * size.height() > MAX_PIXELS || reader.read().isNull())
        return {};

    const QString suffix = format == "jpeg" ? QStringLiteral("jpg") : QString::fromLatin1(format);
    const QString path = QDir(m_coverDir).filePath(
        QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex())
        + QLatin1Char('.') + suffix);
    // Named by content, so an existing file is this cover already.
    if (QFileInfo::exists(path))
        return path;

    if (!QDir().mkpath(m_coverDir))
        return {};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        return {};
    m_saved.insert(QFileInfo(path).fileName());
    return path;
}

void CatalogClient::discardCover(const QString &path)
{
    // Resolved, so neither ".." nor a link can lead the deletion elsewhere.
    const QFileInfo file(QFileInfo(path).canonicalFilePath());
    if (path.isEmpty() || !file.isFile()
        || file.absolutePath() != QDir(m_coverDir).canonicalPath()
        || !m_saved.contains(file.fileName()))
        return;

    // Asked about the path as fetchCover gave it, which is what a book stores.
    if (!m_inUse(QDir(m_coverDir).filePath(file.fileName())) && QFile::remove(file.filePath()))
        m_saved.remove(file.fileName());
}
