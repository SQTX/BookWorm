#include "syncmanager.h"
#include "syncrepository.h"
#include "keychain.h"
#include "../database/databasemanager.h"
#include "../database/library.h"

#include <QFileInfo>
#include <memory>
#include <QDir>
#include <QThread>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>
#include <QSettings>

namespace {

constexpr const char *KEY_ENABLED = "sync/enabled";
constexpr const char *KEY_URL = "sync/serverUrl";
constexpr const char *KEY_EMAIL = "sync/email";
constexpr const char *KEY_CURSOR = "sync/cursor";
constexpr const char *KEY_UNDECIDED = "sync/undecided";

/** Held between the decision prompt and the user's answer. */
QJsonObject g_pendingServerChanges;
QDateTime g_pendingSince;   // When they were asked for.

/**
 * How long shutdown waits for an exchange. Long enough for a slow connection,
 * short enough that nobody wonders why the window will not close.
 */
constexpr int SHUTDOWN_SYNC_TIMEOUT_MS = 6000;

/**
 * How much longer shutdown will wait when a token rotation is still in flight.
 *
 * Abandoning an ordinary exchange costs nothing — the cursor has not moved and
 * the next launch sends it again. Abandoning a *rotation* is different: the
 * server has already retired the old refresh token, and if this process exits
 * before the reply is stored, the only copy left on disk is the retired one.
 * The next launch presents it, and until the server learned to tell a lost
 * reply from a replay that meant every session revoked and a password to
 * retype. The server no longer punishes it, and this side no longer causes it.
 *
 * Bounded, and short: a window that will not close is worse than a sync that
 * did not finish.
 */
constexpr int SHUTDOWN_ROTATION_GRACE_MS = 4000;

/**
 * How often the application exchanges with the server on its own.
 *
 * Two minutes is the compromise: fast enough that a page moved on the phone
 * appears here while the book is still in the reader's hand, slow enough that
 * an always-open window costs the server thirty requests an hour rather than
 * one every few seconds. Nothing is transferred when nothing changed — the
 * cursor sees to that.
 */
constexpr int AUTO_SYNC_INTERVAL_MS = 2 * 60 * 1000;

/**
 * How recent an exchange has to be for window activation to skip its own.
 * Activation fires on every alt-tab, and one request per accidental focus is
 * not a design.
 */
constexpr int ACTIVATION_QUIET_PERIOD_S = 20;

/**
 * How long an edit waits before it is sent.
 *
 * Long enough to swallow the several writes one edit really is — the row, its
 * tags, a reading session — and short enough that the change is on the other
 * device before anyone goes looking for it. Every further edit restarts it, so
 * a long editing session costs one exchange at the end rather than one per
 * field.
 */
constexpr int AFTER_EDIT_DELAY_MS = 3000;

/**
 * Append a line to a log on disk.
 *
 * Launched as a bundle, the application's stderr goes somewhere nobody will
 * look — so a sync that quietly did nothing is indistinguishable from one that
 * worked, which is exactly the question being asked when something is wrong.
 *
 * WriteOnly matters: Append alone says where writes go, not that the device is
 * open for writing, and the open fails. An earlier version of this function got
 * that wrong and dropped every line, which read as "the code never ran" and
 * sent a whole afternoon in the wrong direction.
 */
void logSync(const QString &line)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty())
        return;
    QDir().mkpath(dir);

    QFile f(dir + QStringLiteral("/sync.log"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;

    QTextStream(&f) << QDateTime::currentDateTime().toString(Qt::ISODate) << "  " << line << '\n';
}

} // namespace

SyncManager::SyncManager(QObject *parent)
    : QObject(parent)
{
    loadSettings();

    m_repo = new SyncRepository(DatabaseManager::instance().database());

    QObject::connect(&m_api, &ApiClient::sessionExpired, this, [this]() {
        // Only ever a real rejection now — an unreachable server no longer
        // reaches this. Logged, because "I had to sign in again" is the report
        // that arrives, and until this line existed there was nothing to say
        // when it had happened.
        logSync(QStringLiteral("session rejected by the server; sign-in required"));
        setStatus(tr("Signed out — sign in again"));
    });

    m_autoSyncTimer = new QTimer(this);
    m_autoSyncTimer->setInterval(AUTO_SYNC_INTERVAL_MS);
    QObject::connect(m_autoSyncTimer, &QTimer::timeout, this, &SyncManager::autoSync);

    m_afterEditTimer = new QTimer(this);
    m_afterEditTimer->setSingleShot(true);
    m_afterEditTimer->setInterval(AFTER_EDIT_DELAY_MS);
    QObject::connect(m_afterEditTimer, &QTimer::timeout, this, &SyncManager::afterLocalEdit);
    QObject::connect(this, &SyncManager::configChanged, this, &SyncManager::updateAutoSyncTimer);

    // Only cheap, local state here. Anything that can block — the Keychain
    // especially — waits until the interface exists.
    if (m_enabled && !m_email.isEmpty()) {
        m_api.setBaseUrl(m_serverUrl);
        m_api.setAccount(m_email);
        setStatus(idleStatus());
    } else {
        setStatus(QString());
    }
    updateAutoSyncTimer();
}

SyncManager::~SyncManager()
{
    delete m_repo;
}

void SyncManager::loadSettings()
{
    QSettings s;
    m_enabled = s.value(QString::fromLatin1(KEY_ENABLED), false).toBool();
    m_serverUrl = s.value(QString::fromLatin1(KEY_URL)).toString();
    m_email = s.value(QString::fromLatin1(KEY_EMAIL)).toString();
    // Missing in the settings of 1.9, whose library has been exchanged already.
    m_undecided = s.value(QString::fromLatin1(KEY_UNDECIDED), false).toBool();
}

void SyncManager::saveSettings()
{
    QSettings s;
    s.setValue(QString::fromLatin1(KEY_ENABLED), m_enabled);
    s.setValue(QString::fromLatin1(KEY_URL), m_serverUrl);
    // The address and the login live here; the tokens never do — QSettings on
    // macOS is a plaintext plist.
    s.setValue(QString::fromLatin1(KEY_EMAIL), m_email);
    s.setValue(QString::fromLatin1(KEY_UNDECIDED), m_undecided);
    emit configChanged();
}

QDateTime SyncManager::cursor() const
{
    QSettings s;
    const QString iso = s.value(QString::fromLatin1(KEY_CURSOR)).toString();
    return iso.isEmpty() ? QDateTime::fromSecsSinceEpoch(0)
                         : QDateTime::fromString(iso, Qt::ISODateWithMs);
}

void SyncManager::setCursor(const QDateTime &collected)
{
    // By this machine's clock, never the server's. It is not the cursor of
    // docs/API.md, which a client sends as `since`: nothing is, and every answer
    // brings everything. This one chooses which rows here have been edited since
    // they were last sent, and those carry the time of this clock. When it lies in
    // the future, pushAndPull() does not trust it.
    QSettings s;
    s.setValue(QString::fromLatin1(KEY_CURSOR), BookWorm::Library::instant(collected));
}

void SyncManager::setStatus(const QString &status, bool busy)
{
    m_status = status;
    m_busy = busy;
    emit statusChanged();
}

QString SyncManager::idleStatus() const
{
    if (!m_enabled)
        return QString();
    return m_undecided ? tr("Connected — not synchronised") : tr("Connected");
}

void SyncManager::decided()
{
    m_undecided = false;
    saveSettings();
}

int SyncManager::pendingDeletions() const
{
    return m_repo ? m_repo->pendingTombstones().size() : 0;
}

void SyncManager::setPaused(bool paused)
{
    if (paused == m_paused)
        return;
    m_paused = paused;
    emit pausedChanged();

    if (paused) {
        m_api.abandonRequests();
        if (m_busy) {
            setStatus(idleStatus());
            emit syncFinished(false, tr("Synchronisation is paused"));
        }
        return;
    }

    // What the pause held back or broke off. A session still being read has an
    // exchange waiting for it already.
    if (m_deciding)
        decideFirstSync();
    else if (m_enabled && m_api.hasSession())
        syncSoon();
    else if (m_enabled && !m_sessionReading)
        syncOnStart();
}

void SyncManager::connectToServer(const QString &url, const QString &email,
                                  const QString &password)
{
    if (m_paused) {
        emit syncFinished(false, tr("Synchronisation is paused"));
        return;
    }

    // What is under way is about the server and the account of before.
    m_api.abandonRequests();
    m_serverUrl = url;
    m_email = email;
    m_api.setBaseUrl(url);

    setStatus(tr("Signing in…"), true);

    m_api.logIn(email, password, [this](const ApiClient::Response &res) {
        if (!res.ok) {
            setStatus(res.isNetworkError ? tr("Cannot reach the server")
                                         : tr("Sign-in failed: %1").arg(res.error));
            emit syncFinished(false, m_status);
            return;
        }

        m_enabled = true;
        // Before anything else can start an exchange, and kept if the application
        // quits before there is an answer.
        m_undecided = true;
        saveSettings();
        decideFirstSync();
    });
}

void SyncManager::decideFirstSync()
{
    m_deciding = true;
    if (m_paused) {
        setStatus(idleStatus());   // Asked when the pause ends.
        return;
    }
    setStatus(tr("Checking the server…"), true);

    // A full pull, cursor-free. It answers both "what is there" and "what do we
    // need", so the decision costs no extra request.
    m_api.get(QStringLiteral("/v1/sync"),
              [this, asked = QDateTime::currentDateTimeUtc()](const ApiClient::Response &res) {
        m_deciding = false;
        if (!res.ok) {
            if (stopSignedOut())
                return;
            setStatus(tr("Could not read the server: %1").arg(res.error));
            emit syncFinished(false, m_status);
            return;
        }

        g_pendingServerChanges = res.body.value("changes").toObject();
        g_pendingSince = asked;

        // Live rows only. A pull returns tombstones too — that is the point of
        // them — but a server holding nothing except deletions is empty as far
        // as this decision is concerned. Counting them made a clean server look
        // populated and sent the first connection down the "ask the user" path
        // for no reason.
        int serverBooks = 0;
        for (const QJsonValue &v : g_pendingServerChanges.value("books").toArray()) {
            const QJsonObject b = v.toObject();
            if (b.value("deletedAt").isNull() || !b.contains("deletedAt"))
                ++serverBooks;
        }
        const int localBooks = m_repo->bookCount();
        if (localBooks < 0) {
            stopUnreadable();
            return;
        }

        if (localBooks > 0 && serverBooks == 0) {
            performUpload();
        } else if (localBooks == 0 && serverBooks > 0) {
            performDownload();
        } else if (localBooks == 0 && serverBooks == 0) {
            decided();
            setCursor(g_pendingSince);
            setStatus(tr("Connected"));
            emit syncFinished(true, tr("Connected. Nothing to synchronise yet."));
        } else {
            // Both hold data. Books created on different machines carry
            // different UUIDs, so nothing here can tell whether these are the
            // same library twice or two different ones — and guessing wrong
            // silently doubles it.
            m_deciding = true;
            setStatus(tr("Waiting for a decision"));
            emit firstSyncDecisionRequired(localBooks, serverBooks);
        }
    });
}

void SyncManager::resolveFirstSync(const QString &choice)
{
    // The question is asked again after the pause, about the library of then.
    // While the server is being read there is no question to answer.
    if (m_paused || !m_deciding || m_busy)
        return;
    m_deciding = false;

    if (choice == QLatin1String("upload")) {
        performUpload();
    } else if (choice == QLatin1String("download")) {
        performDownload();
    } else {
        // Cancel leaves both sides exactly as they were, and nothing is exchanged
        // until syncNow() has asked again. The session stays, so the user can
        // decide later without signing in again.
        setStatus(idleStatus());
        emit syncFinished(false, tr("Cancelled. Nothing was changed."));
    }
}

void SyncManager::performUpload()
{
    decided();   // Should it fail, the next exchange sends everything as well.
    setStatus(tr("Uploading your library…"), true);

    // Covers first, and collectAll() only afterwards, so the hashes the upload
    // learns are already on the rows it sends. Gathering the batch first would
    // send every book with a null cover_hash and leave the images stranded
    // until some later edit happened to touch each row.
    uploadCovers([this]() { sendWholeLibrary(); });
}

void SyncManager::stopUnreadable()
{
    logSync(QStringLiteral("the library could not be read; nothing was sent"));
    setStatus(tr("The library could not be read"));
    // Later, as every other end of an exchange: syncOnQuit() waits for the
    // signal only once it has started the exchange.
    QTimer::singleShot(0, this, [this, message = m_status]() { emit syncFinished(false, message); });
}

bool SyncManager::stopSignedOut()
{
    if (m_api.hasSession())
        return false;
    setStatus(tr("Signed out — sign in again"));
    emit syncFinished(false, m_status);
    return true;
}

void SyncManager::sendWholeLibrary()
{
    bool failed = false;
    const QDateTime collected = QDateTime::currentDateTimeUtc();   // Edits from now on go next time.
    const QJsonObject batch = m_repo->collectAll(&failed);
    if (failed) {
        stopUnreadable();
        return;
    }
    const int books = batch.value("books").toArray().size();

    // Same endpoint as an incremental push, on purpose. A separate bootstrap
    // path would run once per installation and therefore never be debugged.
    m_api.post(QStringLiteral("/v1/sync"), batch, [this, books, collected](const ApiClient::Response &res) {
        if (!res.ok) {
            if (stopSignedOut())
                return;
            setStatus(tr("Upload failed: %1").arg(res.error));
            emit syncFinished(false, m_status);
            return;
        }

        setCursor(collected);
        setStatus(tr("Connected"));
        emit syncFinished(true, tr("Sent %n book(s) to the server.", nullptr, books));
    });
}

int SyncManager::applyFromServer(const QJsonObject &changes)
{
    const bool empty = m_repo->bookCount() == 0;
    const int written = m_repo->applyChanges(changes);
    if (empty && written > 0 && m_repo->bookCount() > 0)
        emit firstBooksArrived();
    return written;
}

void SyncManager::performDownload()
{
    setStatus(tr("Downloading…"), true);

    const int written = applyFromServer(g_pendingServerChanges);
    g_pendingServerChanges = {};
    if (written < 0) {
        logSync(QStringLiteral("download: the changes could not be stored"));
        setStatus(tr("The changes from the server could not be saved"));
        emit syncFinished(false, m_status);
        return;
    }
    // Only now: an exchange after a failure would send the library from here.
    decided();
    setCursor(g_pendingSince);

    setStatus(tr("Connected"));
    emit remoteChangesApplied();
    emit syncFinished(true, tr("Received %n row(s) from the server.", nullptr, written));

    // The rows arrived naming their covers; fetch the images those names refer
    // to. Not awaited — a library is usable before its pictures are.
    downloadCovers();
}

void SyncManager::withSession(std::function<void(bool)> then)
{
    if (m_api.hasSession()) { then(true); return; }

    // A read already running: wait for it rather than starting a second one.
    // Launch fires one immediately, and the user can press Sync Now while it is
    // still going — two reads would mean two permission panels.
    if (m_sessionReading) { m_sessionWaiters.push_back(std::move(then)); return; }
    if (m_sessionChecked) { then(false); return; }

    if (!m_enabled || m_email.isEmpty()) { then(false); return; }

    m_sessionReading = true;
    m_api.setBaseUrl(m_serverUrl);
    const QString email = m_email;

    // The shared Keychain worker rather than a thread of its own: it is the one
    // place a permission panel may be raised, and two of them at once — a read
    // here while a token rotation is being written — would stack panels on the
    // user. Nothing waits on it, and the result comes back by hopping to the
    // main thread, where the ApiClient lives.
    BookWorm::Keychain::runSerial([this, email, server = m_serverUrl, session = m_api.session(), then]() {
        const QString access = BookWorm::Keychain::retrieve(email, QStringLiteral("accessToken"));
        const QString refresh = BookWorm::Keychain::retrieve(email, QStringLiteral("refreshToken"));

        QMetaObject::invokeMethod(this, [this, email, server, session, access, refresh, then]() {
            m_sessionReading = false;

            // A permission panel can take minutes. Signed out by now, or in
            // elsewhere: these are the tokens of a session that has ended.
            const bool current = m_enabled && email == m_email && server == m_serverUrl
                                 && session == m_api.session();
            if (current) {
                m_api.adoptTokens(email, access, refresh);
                m_sessionChecked = true;
            }

            const bool ok = current && m_api.hasSession();
            if (current && !ok)
                setStatus(tr("Sign in required"));

            then(ok);
            auto waiters = std::move(m_sessionWaiters);
            m_sessionWaiters.clear();
            for (const auto &waiter : waiters)
                waiter(ok);
        }, Qt::QueuedConnection);
    });
}

void SyncManager::syncOnStart()
{
    if (!m_enabled) {
        logSync(QStringLiteral("start: sync is off"));
        return;
    }
    if (m_paused) {
        logSync(QStringLiteral("start: paused until a library has been chosen"));
        return;
    }
    if (m_undecided) {
        logSync(QStringLiteral("start: waiting for the decision about the first exchange"));
        return;
    }
    // Claimed before the Keychain read, which runs on a worker thread and takes
    // long enough for the window to finish appearing. Activating the window
    // calls syncIfStale(), and without this the launch produced two exchanges
    // in the same second — both with an expired access token, both demanding a
    // rotation. The log recorded exactly that, followed by the sign-out it
    // caused:
    //
    //     14:22:36  activation: exchanging
    //     14:22:36  start: exchanging with https://…
    //     14:22:37  push failed: Unauthorized
    //     14:22:37  push failed: Invalid refresh token
    m_lastExchange = QDateTime::currentDateTime();

    withSession([this](bool ok) {
        if (!ok) {
            logSync(QStringLiteral("start: no session could be restored"));
            return;
        }
        logSync(QStringLiteral("start: exchanging with %1").arg(m_serverUrl));
        performIncremental();
    });
}

void SyncManager::syncOnQuit()
{
    if (!mayExchange() && m_api.isRefreshing()) {
        // Nothing may be exchanged, and what waits for the new token is not sent.
        // The token itself is waited for: the server has retired the old one.
        logSync(QStringLiteral("quit: waiting for a token rotation to finish"));
        m_api.abandonRequests();
        QEventLoop loop;
        QObject::connect(&m_api, &ApiClient::rotationFinished, &loop, &QEventLoop::quit);
        QTimer::singleShot(SHUTDOWN_SYNC_TIMEOUT_MS, &loop, &QEventLoop::quit);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
        logSync(m_api.isRefreshing() ? QStringLiteral("quit: timed out")
                                     : QStringLiteral("quit: the token rotation has finished"));
        return;
    }
    if (!mayExchange() || !m_api.hasSession()) {
        // No blocking read here: shutdown is the worst possible moment for a
        // permission panel. If launch could not restore a session, this one
        // simply does not run.
        logSync(QStringLiteral("quit: nothing to do"));
        return;
    }

    logSync(QStringLiteral("quit: exchanging before exit"));

    // The request is asynchronous and the application is leaving, so the event
    // loop has to be held open for it — briefly. A sync that cannot finish is
    // not a reason to keep a window on screen.
    QEventLoop loop;
    QTimer deadline;
    deadline.setSingleShot(true);

    QObject::connect(this, &SyncManager::syncFinished, &loop, &QEventLoop::quit);

    bool extended = false;
    QObject::connect(&deadline, &QTimer::timeout, &loop, [&]() {
        // One extension, only for a rotation. Everything else the next launch
        // repeats for free; a half-finished rotation is the one thing it
        // cannot, because the token it would repeat with is already retired.
        if (m_api.isRefreshing() && !extended) {
            extended = true;
            logSync(QStringLiteral("quit: waiting for a token rotation to finish"));
            deadline.start(SHUTDOWN_ROTATION_GRACE_MS);
            return;
        }
        logSync(QStringLiteral("quit: timed out; resumes next launch"));
        loop.quit();
    });

    performIncremental();

    deadline.start(SHUTDOWN_SYNC_TIMEOUT_MS);
    loop.exec();
}

void SyncManager::syncNow()
{
    if (!m_enabled) {
        emit syncFinished(false, tr("Not connected"));
        return;
    }
    if (m_paused) {
        emit syncFinished(false, tr("Synchronisation is paused"));
        return;
    }
    withSession([this](bool ok) {
        if (!ok) { emit syncFinished(false, tr("Not connected")); return; }
        if (!m_undecided)
            performIncremental();
        else if (!m_busy)
            decideFirstSync();
    });
}

void SyncManager::syncSoon()
{
    if (!mayExchange())
        return;
    m_afterEditTimer->start();   // restarts it, so a burst of edits is one exchange
}

void SyncManager::afterLocalEdit()
{
    if (!mayExchange() || !m_api.hasSession())
        return;
    if (m_busy) {
        // An exchange is already running and may have read the database before
        // this edit landed. Come back rather than skip: the alternative is an
        // edit that waits two minutes for the timer to notice it.
        m_afterEditTimer->start();
        return;
    }
    logSync(QStringLiteral("edit: exchanging"));
    performIncremental();
}

void SyncManager::syncIfStale()
{
    if (!mayExchange() || m_busy)
        return;
    // A session read in progress means launch is already arranging an exchange;
    // m_busy does not cover it, because the read happens before the exchange
    // starts.
    if (m_sessionReading)
        return;
    if (m_lastExchange.isValid()
        && m_lastExchange.secsTo(QDateTime::currentDateTime()) < ACTIVATION_QUIET_PERIOD_S) {
        return;
    }
    logSync(QStringLiteral("activation: exchanging"));
    syncNow();
}

void SyncManager::autoSync()
{
    // Skipped rather than queued when one is already running: a slow exchange
    // must not accumulate a backlog of identical ones behind it.
    if (!mayExchange() || m_busy || !m_api.hasSession())
        return;
    logSync(QStringLiteral("timer: exchanging"));
    performIncremental();
}

void SyncManager::updateAutoSyncTimer()
{
    if (m_enabled && !m_autoSyncTimer->isActive())
        m_autoSyncTimer->start();
    else if (!m_enabled && m_autoSyncTimer->isActive())
        m_autoSyncTimer->stop();
}

void SyncManager::performIncremental()
{
    // The Keychain answered during a pause.
    if (m_paused) {
        emit syncFinished(false, tr("Synchronisation is paused"));
        return;
    }
    m_lastExchange = QDateTime::currentDateTime();
    setStatus(tr("Synchronising…"), true);
    uploadCovers([this]() { pushAndPull(); });
}

void SyncManager::pushAndPull()
{
    bool batchFailed = false, tombstonesFailed = false;
    const QDateTime collected = QDateTime::currentDateTimeUtc();   // Edits from now on go next time.
    // A cursor still to come would skip edits made before it: this clock has been
    // set back, or 1.9 stored the time of a server ahead. Then everything goes.
    const QDateTime since = cursor() > collected ? QDateTime::fromSecsSinceEpoch(0) : cursor();
    QJsonObject batch = m_repo->collectChangedSince(since, &batchFailed);
    const QJsonArray tombstones = m_repo->pendingTombstones(&tombstonesFailed);
    if (batchFailed || tombstonesFailed) {
        stopUnreadable();
        return;
    }

    // Deletions ride along as tombstoned rows: the server's push handler reads
    // deletedAt on an ordinary row rather than taking a separate list.
    for (const QJsonValue &t : tombstones) {
        const QJsonObject o = t.toObject();
        static const QHash<QString, QString> keyFor = {
            {QStringLiteral("books"), QStringLiteral("books")},
            {QStringLiteral("tags"), QStringLiteral("tags")},
            {QStringLiteral("challenges"), QStringLiteral("challenges")},
            {QStringLiteral("favorite_quotes"), QStringLiteral("favoriteQuotes")},
            {QStringLiteral("highlights"), QStringLiteral("highlights")},
            {QStringLiteral("reading_sessions"), QStringLiteral("readingSessions")},
        };
        const QString key = keyFor.value(o.value("entity").toString());
        if (key.isEmpty())
            continue;

        QJsonObject row;
        row["uuid"] = o.value("uuid").toString();
        row["updatedAt"] = o.value("deletedAt").toString();
        row["deletedAt"] = o.value("deletedAt").toString();

        QJsonArray rows = batch.value(key).toArray();
        rows.append(row);
        batch[key] = rows;
    }

    m_api.post(QStringLiteral("/v1/sync"), batch,
               [this, tombstones, collected](const ApiClient::Response &res) {
        if (!res.ok) {
            // The queue is deliberately not cleared: a failed push must not
            // lose the deletions it was carrying. Offline is a normal state
            // here, not an error worth shouting about.
            logSync(QStringLiteral("push failed: %1").arg(res.error));
            if (stopSignedOut())
                return;
            setStatus(res.isNetworkError ? tr("Offline — will retry")
                                         : tr("Sync failed: %1").arg(res.error));
            emit syncFinished(false, m_status);
            return;
        }

        logSync(QStringLiteral("push ok"));
        m_repo->clearTombstones(tombstones);

        const int written = applyFromServer(res.body.value("changes").toObject());
        if (written < 0) {
            logSync(QStringLiteral("the changes could not be stored; asking again next time"));
            setStatus(tr("The changes from the server could not be saved"));
            emit syncFinished(false, m_status);
            return;
        }
        setCursor(collected);

        setStatus(tr("Connected"));
        if (written > 0)
            emit remoteChangesApplied();
        emit syncFinished(true, tr("Synchronised."));

        // After the rows, because it is the rows that say which covers exist.
        downloadCovers();
    });
}

void SyncManager::disconnectFromServer()
{
    // A late answer would bring books, and the cursor removed below.
    m_api.abandonRequests();
    m_api.logOut();

    m_enabled = false;
    m_deciding = false;
    m_undecided = false;
    saveSettings();

    QSettings s;
    // The cursor goes with the session: a stale one would make the next
    // connection skip everything written in the meantime. A full pull is
    // idempotent, so starting over costs nothing but time.
    s.remove(QString::fromLatin1(KEY_CURSOR));

    setStatus(QString());
    emit syncFinished(true, tr("Disconnected. Your library on this computer is unchanged."));
}

// ── Covers ───────────────────────────────────────────────────────────────────

void SyncManager::uploadCovers(std::function<void()> then)
{
    auto jobs = std::make_shared<QVector<SyncRepository::CoverJob>>(m_repo->coversToUpload());
    if (jobs->isEmpty()) {
        then();
        return;
    }

    logSync(QStringLiteral("covers: %1 to upload").arg(jobs->size()));

    auto index = std::make_shared<int>(0);
    auto sent = std::make_shared<int>(0);

    // std::function holding itself, via a shared_ptr, so each reply can start
    // the next request. A plain loop cannot: these complete asynchronously.
    auto step = std::make_shared<std::function<void()>>();
    *step = [this, jobs, index, sent, then, step]() {
        if (*index >= jobs->size()) {
            if (*sent > 0)
                logSync(QStringLiteral("covers: uploaded %1").arg(*sent));
            then();
            return;
        }

        const SyncRepository::CoverJob job = jobs->at((*index)++);

        QFile file(job.path);
        if (!file.open(QIODevice::ReadOnly)) {
            (*step)();
            return;
        }
        const QByteArray content = file.readAll();

        m_api.postFile(QStringLiteral("/v1/covers"), QFileInfo(job.path).fileName(), content,
                       [this, job, sent, then, step](const ApiClient::Response &res) {
            if (res.ok) {
                // Trust the server's hash over the one computed here. They
                // agree today; if they ever stop, the one that can find the
                // image again is the server's.
                m_repo->setCoverHash(job.bookId, res.body.value("hash").toString());
                ++(*sent);
                (*step)();
                return;
            }

            // What follows the covers is the library itself.
            if (stopSignedOut())
                return;

            if (res.isNetworkError || res.httpStatus == 429) {
                // Offline, or asked to slow down. Both mean stop trying now and
                // leave the rest for the next sync, which will find them again.
                logSync(QStringLiteral("covers: stopping after %1 (%2)")
                            .arg(*sent).arg(res.httpStatus == 429 ? QStringLiteral("rate limited")
                                                                  : res.error));
                then();
                return;
            }

            // A rejection specific to this image — too large, or not an image
            // the server will take. Skipping it is right; retrying it forever
            // would not make it acceptable.
            logSync(QStringLiteral("covers: %1 rejected: %2")
                        .arg(QFileInfo(job.path).fileName(), res.error));
            (*step)();
        });
    };

    (*step)();
}

void SyncManager::downloadCovers()
{
    auto jobs = std::make_shared<QVector<SyncRepository::CoverJob>>(m_repo->coversToDownload());
    if (jobs->isEmpty())
        return;

    if (!QDir().mkpath(SyncRepository::coverDir())) {
        logSync(QStringLiteral("covers: cannot create %1").arg(SyncRepository::coverDir()));
        return;
    }

    logSync(QStringLiteral("covers: %1 to download").arg(jobs->size()));

    auto index = std::make_shared<int>(0);
    auto got = std::make_shared<int>(0);

    auto step = std::make_shared<std::function<void()>>();
    *step = [this, jobs, index, got, step]() {
        if (*index >= jobs->size()) {
            if (*got > 0) {
                logSync(QStringLiteral("covers: downloaded %1").arg(*got));
                emit remoteChangesApplied();   // the grid is showing placeholders
            }
            return;
        }

        const SyncRepository::CoverJob job = jobs->at((*index)++);

        // Already here, under another book. Covers are stored by content hash
        // and the server deduplicates, so two books sharing an edition share
        // one file — the second one needs the pointer, not the download.
        if (QFile::exists(job.path)) {
            m_repo->retireMirror(job.supersedes, job.bookId);
            m_repo->setCoverFile(job.bookId, job.hash, job.path);
            ++(*got);
            (*step)();
            return;
        }

        m_api.getBytes(QStringLiteral("/v1/covers/%1").arg(job.hash),
                       [this, job, got, step](const QByteArray &bytes) {
            if (bytes.isEmpty()) {
                // Gone from the server, or unreachable. Either way the book
                // keeps its hash and the next sync asks again.
                (*step)();
                return;
            }

            // Written whole and then renamed: a half-written file would be a
            // readable path pointing at a broken image, and coversToDownload()
            // decides purely on whether the path exists.
            const QString partial = job.path + QStringLiteral(".part");
            QFile out(partial);
            if (!out.open(QIODevice::WriteOnly)) { (*step)(); return; }
            const bool written = out.write(bytes) == bytes.size();
            out.close();

            // rename() will not replace an existing file, and by the time this
            // reply landed another book's download may have put one there.
            QFile::remove(job.path);
            if (!written || !QFile::rename(partial, job.path)) {
                QFile::remove(partial);
                (*step)();
                return;
            }

            m_repo->retireMirror(job.supersedes, job.bookId);
            m_repo->setCoverFile(job.bookId, job.hash, job.path);
            ++(*got);
            (*step)();
        });
    };

    (*step)();
}
