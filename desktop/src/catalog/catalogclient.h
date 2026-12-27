#pragma once

#include <QHash>
#include <QJSValue>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <functional>

/**
 * Fetches catalogue replies and cover files for QML.
 *
 * It decides nothing about books: what to ask and how to read the answer live
 * in qml/logic/booklookup.js. What it does own is the guard on where requests
 * may go, because a cover address comes out of a catalogue's reply and nothing
 * before this class has checked it.
 *
 * Callbacks are always called later, never from inside the call, so the caller
 * holds the request id by then.
 */
class CatalogClient : public QObject
{
    Q_OBJECT

public:
    /** Whole-request deadline, not an inactivity one: a trickle must end too. */
    static constexpr int TIMEOUT_MS = 15000;

    /** @p inUse tells whether a book refers to a cover, which must then stay. */
    CatalogClient(const QString &coverDir, std::function<bool(const QString &)> inUse,
                  QObject *parent = nullptr);
    ~CatalogClient() override;

    /** For tests: also allow plain HTTP to 127.0.0.1 on @p port. */
    void setTestMode(quint16 port) { m_testPort = port; }
    void setTimeout(int ms) { m_timeout = ms; }

    /**
     * Read text from one of the catalogues; calls @p callback(ok, body).
     * A 404 is an answer with nothing in it, so ok with an empty body.
     */
    Q_INVOKABLE int get(const QString &url, const QJSValue &callback);

    /** Download a cover from any HTTPS address; calls @p callback(path), "" on failure. */
    Q_INVOKABLE int fetchCover(const QString &url, const QJSValue &callback);

    /** The callback of @p id is never called afterwards. */
    Q_INVOKABLE void cancel(int id);

    /** Delete a cover this client has saved, unless a book uses it. */
    Q_INVOKABLE void discardCover(const QString &path);

private:
    struct Request {
        QJSValue callback;
        QNetworkReply *reply = nullptr;
        bool cover = false;
        QByteArray data;
    };

    int start(const QString &url, const QJSValue &callback, bool cover);
    bool allowed(const QUrl &url, bool cover) const;
    void read(int id);
    void finish(int id, bool ok);
    QString saveCover(const QByteArray &data);

    QNetworkAccessManager m_network;
    QHash<int, Request> m_requests;
    QString m_coverDir;
    /** Names of the files written here; any other file may belong to a book. */
    QSet<QString> m_saved;
    std::function<bool(const QString &)> m_inUse;
    int m_lastId = 0;
    int m_timeout = TIMEOUT_MS;
    quint16 m_testPort = 0;
};
