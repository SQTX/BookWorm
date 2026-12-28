#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>

#include <functional>
#include <vector>

#include "apiclient.h"

class SyncRepository;
class QTimer;

/**
 * Orchestrates synchronisation, and is the only sync type QML talks to.
 *
 * Off by default and silent about it (D8). Nothing here runs, connects or warns
 * until the user turns it on in Settings — "not configured" is the normal
 * state, not a fault to report.
 */
class SyncManager : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool enabled READ enabled NOTIFY configChanged)
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY configChanged)
    Q_PROPERTY(QString email READ email NOTIFY configChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(bool undecided READ undecided NOTIFY configChanged)
    Q_PROPERTY(int pendingDeletions READ pendingDeletions NOTIFY statusChanged)

public:
    /** What the first exchange with a server should do with the two libraries. */
    enum class FirstSync {
        Nothing,        ///< Both sides empty.
        Upload,         ///< This machine has books, the server has none.
        Download,       ///< The server has books, this machine has none.
        Ambiguous       ///< Both hold data; only the user can say which wins.
    };
    Q_ENUM(FirstSync)

    explicit SyncManager(QObject *parent = nullptr);
    ~SyncManager() override;

    bool enabled() const { return m_enabled; }
    QString serverUrl() const { return m_serverUrl; }
    QString email() const { return m_email; }
    QString status() const { return m_status; }
    bool busy() const { return m_busy; }
    int pendingDeletions() const;

    /**
     * Whether the library is one that must not be synchronised at the moment:
     * none has been chosen yet, or a restore is replacing it.
     *
     * While it is, nothing is sent and the Keychain is not read, whoever asks.
     * An exchange under way is abandoned: its replies name books by id, and the
     * same id may be another book afterwards. The cursor has not moved, so the
     * exchange that follows the pause makes up for it.
     */
    bool paused() const { return m_paused; }
    void setPaused(bool paused);

    /**
     * Whether it is still open which library the first exchange takes: from
     * signing in until it is settled, also after "cancel" and across restarts.
     *
     * Until then nothing is exchanged by itself. syncNow() asks again.
     */
    bool undecided() const { return m_undecided; }

    /**
     * Log in and, if that works, decide what the first exchange should do.
     *
     * Emits firstSyncDecisionRequired when both sides hold data — the one case
     * a program must not decide alone, because UUIDs are minted per machine and
     * "upload everything" would duplicate a library rather than merge it.
     */
    Q_INVOKABLE void connectToServer(const QString &url, const QString &email,
                                     const QString &password);

    /** Answer to firstSyncDecisionRequired: "upload", "download" or "cancel". */
    Q_INVOKABLE void resolveFirstSync(const QString &choice);

    /** Forget the session. Leaves both libraries alone. */
    Q_INVOKABLE void disconnectFromServer();

    /** Push what changed here, then take what changed there. While undecided(),
     *  read the server and ask instead. */
    Q_INVOKABLE void syncNow();

    /**
     * Exchange shortly after a local edit, coalescing a burst of them.
     *
     * Editing a book is several writes in a row — the row, its tags, a session
     * — and typing in a field can be one per keystroke. A short delay turns all
     * of that into one exchange, while still feeling immediate: the page moved
     * on the desktop is on the phone before the reader has put the book down.
     */
    Q_INVOKABLE void syncSoon();

    /**
     * Exchange unless one just happened. Called when the window is brought to
     * the front — coming back to the application is the moment a person expects
     * to see what another device did, and it costs one request.
     *
     * The quiet period exists because activation fires on every alt-tab, and a
     * request per window focus is a request per accidental click.
     */
    Q_INVOKABLE void syncIfStale();

    /**
     * Exchange on launch.
     *
     * Pushes before pulling rather than only pulling: a pull alone would strand
     * anything edited while the last run was offline, or after it ended without
     * a final exchange. Pushing first cannot harm the server — a row older than
     * the stored copy is rejected by the merge rule, not applied.
     */
    void syncOnStart();

    /**
     * Exchange during shutdown, bounded by a deadline.
     *
     * Quitting must never wait on the network indefinitely. Exceeding the
     * deadline costs nothing: the cursor advances and the deletion queue clears
     * only on success, so the next launch simply sends it again.
     */
    void syncOnQuit();

signals:
    void configChanged();
    void statusChanged();
    void pausedChanged();

    /** Both libraries hold data and cannot be matched automatically. */
    void firstSyncDecisionRequired(int localBooks, int serverBooks);

    void syncFinished(bool ok, const QString &message);

    /** Rows arrived from the server, so the views need rebuilding. */
    void remoteChangesApplied();

    /** Just before it, when the library held no book until now: these are not
     *  news, but what the user has had elsewhere. */
    void firstBooksArrived();

private:
    void loadSettings();

    /**
     * Read the stored tokens on a worker thread, then run @p then.
     *
     * Never on the main thread. SecItemCopyMatching can decide it needs the
     * user's permission and put up a system panel, and until that panel is
     * answered the call does not return — which freezes the interface, or
     * worse, freezes QML construction so no interface ever appears. A stack
     * trace caught exactly that: the whole application parked inside
     * SecItemCopyMatching with SecurityAgent waiting for a click.
     *
     * The panel appears when the item was written by a different binary — after
     * an update, or in testing. Rare, and the cost of getting it wrong is the
     * application never starting, so it is worth a thread.
     */
    void withSession(std::function<void(bool)> then);
    void saveSettings();
    void setStatus(const QString &status, bool busy = false);
    /** What to say when nothing is going on. */
    QString idleStatus() const;
    bool mayExchange() const { return m_enabled && !m_paused && !m_undecided; }
    /** It is settled which library the first exchange takes. */
    void decided();

    void decideFirstSync();
    void performUpload();
    void sendWholeLibrary();
    /** Ends the exchange when the server has rejected the session during it. */
    bool stopSignedOut();
    /** Ends an exchange before anything is sent: a part would pass for all. */
    void stopUnreadable();
    void performDownload();
    /** Stores them, and says so when they are the first books here.
     *  @returns what SyncRepository::applyChanges() does. */
    int applyFromServer(const QJsonObject &changes);
    void performIncremental();
    void pushAndPull();

    /**
     * Send every cover the server does not have, one at a time, then run @p then.
     *
     * Sequential on purpose. Re-encoding an image is CPU-bound and the server
     * has two cores, so a hundred covers fired at once would starve every other
     * request on the box — which is also why the server rate-limits the route.
     * One at a time keeps well under that and finishes a first library in
     * seconds.
     *
     * Runs before the push rather than after, so the hashes it learns travel
     * with the same exchange instead of waiting for the next one.
     *
     * Failure is never fatal. A rejected or unreachable upload leaves the book
     * without a hash, which is exactly the state that makes the next sync try
     * again; @p then runs either way, because a cover must not be able to stop
     * the library itself from syncing.
     */
    void uploadCovers(std::function<void()> then);

    /**
     * Fetch covers this machine is missing, one at a time.
     *
     * Runs after the pull, when the newly arrived rows have named the hashes it
     * needs. Nothing waits on it: an image is worth showing a moment late, and
     * is not worth holding a sync open for.
     */
    void downloadCovers();

    QDateTime cursor() const;
    void setCursor(const QDateTime &collected);

    /**
     * Keep the periodic exchange running exactly while sync is on.
     *
     * Launch and shutdown alone are not enough: between them, a change made on
     * the phone is invisible here and a change made here never leaves the
     * machine, which made the two libraries look broken rather than merely
     * unsynchronised.
     */
    void updateAutoSyncTimer();
    void autoSync();
    void afterLocalEdit();

    ApiClient m_api;
    SyncRepository *m_repo = nullptr;
    QTimer *m_autoSyncTimer = nullptr;
    QTimer *m_afterEditTimer = nullptr;
    QDateTime m_lastExchange;

    bool m_enabled = false;
    QString m_serverUrl;
    QString m_email;
    QString m_status;
    bool m_busy = false;
    bool m_paused = false;
    bool m_undecided = false;
    /** The question is on its way or open, and has to be asked again after a pause. */
    bool m_deciding = false;
    bool m_sessionChecked = false;
    bool m_sessionReading = false;
    std::vector<std::function<void(bool)>> m_sessionWaiters;
};
