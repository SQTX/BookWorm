#include <QApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QIcon>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QLibraryInfo>
#include <QStandardPaths>
#include <QMessageBox>

#include "constants.h"
#include "database/databasemanager.h"
#include "database/library.h"
#include "database/nameorder.h"
#include "controllers/bookcontroller.h"
#include "statistics/statisticsprovider.h"
#include "achievements/achievementmanager.h"
#include "loans/loanmanager.h"
#include "backup/backupmanager.h"
#include "backup/followrestores.h"
#include "catalog/catalogclient.h"
#include "sync/keychain.h"
#include "sync/firststart.h"
#include "sync/syncmanager.h"

#include <QSocketNotifier>
#include <csignal>
#include <unistd.h>

namespace {

/**
 * SIGTERM and SIGINT, turned into an ordinary Qt quit.
 *
 * Without this the process dies where it stands and the closing exchange never
 * happens. Closing the window is already handled; this covers being told to
 * stop by something else, which is how an application usually ends when a
 * machine shuts down.
 *
 * A signal handler may safely call almost nothing, and nothing in Qt. The
 * standard answer applies: write a byte to a pipe and let the event loop act.
 */
int g_signalPipe[2] = { -1, -1 };
SyncManager *g_shutdownSync = nullptr;
QCoreApplication *g_app = nullptr;

void onTerminationSignal(int)
{
    const char byte = 1;
    ssize_t ignored = ::write(g_signalPipe[1], &byte, 1);
    (void)ignored;
}

/**
 * Exchange, then quit — in that order.
 *
 * Not from aboutToQuit: that signal fires while the event loop is already
 * unwinding, and the exchange needs a live loop to receive its reply.
 */
/**
 * How long shutdown waits for the Keychain queue to drain.
 *
 * A token rotation is durable only once its new refresh token has been written,
 * and that write happens on a worker thread which may be waiting on a system
 * permission panel. Exiting with the queue non-empty is how a session goes
 * missing: the server has retired the old token and this machine never recorded
 * the new one.
 *
 * Bounded, and short. A panel nobody is there to answer must not hold the
 * application open, and the server tolerates a rotation whose reply was lost.
 */
constexpr int KEYCHAIN_FLUSH_TIMEOUT_MS = 2000;

void syncThenQuit()
{
    if (g_shutdownSync)
        g_shutdownSync->syncOnQuit();

    // After the exchange, because the exchange is what may have rotated the
    // tokens that are still queued to be written.
    if (!BookWorm::Keychain::flush(KEYCHAIN_FLUSH_TIMEOUT_MS))
        qWarning() << "Exiting with a Keychain write outstanding";

    if (g_app)
        g_app->quit();
}

void installTerminationHandler(QCoreApplication *app)
{
    if (::pipe(g_signalPipe) != 0) {
        qWarning() << "No termination handler; a shutdown may skip the final sync";
        return;
    }

    auto *notifier = new QSocketNotifier(g_signalPipe[0], QSocketNotifier::Read, app);
    QObject::connect(notifier, &QSocketNotifier::activated, app, [notifier]() {
        notifier->setEnabled(false);
        char byte;
        ssize_t ignored = ::read(g_signalPipe[0], &byte, 1);
        (void)ignored;
        syncThenQuit();
    });

    ::signal(SIGTERM, onTerminationSignal);
    ::signal(SIGINT, onTerminationSignal);
}

} // namespace

int main(int argc, char *argv[])
{
    // Ensure Homebrew Qt plugins and QML modules are found.
    // Resolved at runtime so a Homebrew Qt upgrade does not break plugin discovery.
    // A packaged bundle finds its own through Contents/Resources/qt.conf.
    if constexpr (!BookWorm::Config::PACKAGED) {
        QCoreApplication::addLibraryPath(QLibraryInfo::path(QLibraryInfo::PluginsPath));
        QCoreApplication::addLibraryPath(QStringLiteral("/opt/homebrew/share/qt/plugins"));
    }

    QApplication app(argc, argv);
    app.setApplicationName(BookWorm::Config::appName());
    app.setApplicationVersion(BookWorm::Config::APP_VERSION);
    app.setOrganizationName(BookWorm::Config::APP_ORG);
    app.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/BookWorm/src/img/png/main_icon_radius.png")));

    QQuickStyle::setStyle("Material");
    qputenv("QT_QUICK_CONTROLS_MATERIAL_THEME", "Dark");
    qputenv("QT_QUICK_CONTROLS_MATERIAL_ACCENT", "#BB86FC");

    // From the Dock a failure would only look as if the app did not open. Say what
    // happened and what to do; the console is not where anybody is looking.
    auto &db = DatabaseManager::instance();
    QString reason;
    if (!db.connect(&reason)) {
        const bool polish = BookWorm::interfaceLanguage() == QLatin1String("pl");
        QString message;
        if (db.lastOpenResult() == BookWorm::Library::OpenResult::TooNew) {
            message = polish
                ? QStringLiteral("Tę biblioteczkę zapisała nowsza wersja BookWorm. "
                                 "Zaktualizuj aplikację, aby ją otworzyć.")
                : QStringLiteral("This library was saved by a newer version of BookWorm. "
                                 "Update the application to open it.");
        } else {
            message = (polish ? QStringLiteral("Nie udało się otworzyć biblioteczki.\n\n%1\n\nPowód: %2")
                              : QStringLiteral("The library could not be opened.\n\n%1\n\nReason: %2"))
                          .arg(QDir::toNativeSeparators(BookWorm::Library::filePath()), reason);
        }
        QMessageBox::critical(nullptr, BookWorm::Config::APP_NAME, message);
        return 1;
    }

    // Controllers
    BookController bookController;
    StatisticsProvider statsProvider;
    BackupManager backupManager;
    SyncManager syncManager;
    // Right behind it: until a library has been chosen nothing may be exchanged.
    FirstStart firstStart(syncManager);
    AchievementManager achievementManager;
    LoanManager loanManager;
    CatalogClient catalogClient(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
            + QStringLiteral("/catalog-covers"),
        [&db](const QString &path) { return db.coverInUse(path); });

    bookController.loadBooks();
    statsProvider.refresh();

    // Connect: refresh stats when books change
    QObject::connect(&bookController, &BookController::booksChanged,
                     &statsProvider, &StatisticsProvider::refresh);

    // Achievements are measured from the library, so the library changing is
    // the only thing that can earn one. Including rows that arrived from the
    // server: pages moved on the phone are pages read, and the desktop is
    // where the notification for them is worth showing.
    QObject::connect(&bookController, &BookController::booksChanged,
                     &achievementManager, &AchievementManager::recheck);
    // Except into an empty library: that is years of reading, not one book.
    QObject::connect(&syncManager, &SyncManager::firstBooksArrived,
                     &achievementManager, &AchievementManager::reload);

    // Rows that arrived from the server are in the database but not in the
    // model: the model was filled before the exchange finished, and nothing
    // told it otherwise. Without this the only way to see another device's
    // edit is to restart the application, which is exactly how it behaved.
    //
    // The flag separates "the user changed something" from "the model was
    // rebuilt because the server did". Both emit booksChanged, and only the
    // first is worth an exchange — syncing on the second would answer every
    // pull with a push and never stop.
    static bool applyingRemoteChanges = false;
    QObject::connect(&syncManager, &SyncManager::remoteChangesApplied,
                     &bookController, [&bookController]() {
                         applyingRemoteChanges = true;
                         bookController.loadBooks();
                         applyingRemoteChanges = false;
                     });

    pauseDuringRestores(backupManager, syncManager, firstStart);
    followRestores(backupManager, loanManager, achievementManager, bookController, statsProvider);

    // An edit reaches the server on its own, a few seconds later. Before this,
    // the only way out was the button in Settings or waiting for the timer.
    QObject::connect(&bookController, &BookController::booksChanged,
                     &syncManager, [&syncManager]() {
                         if (!applyingRemoteChanges)
                             syncManager.syncSoon();
                     });

    // QML engine
    QQmlApplicationEngine engine;
    if constexpr (!BookWorm::Config::PACKAGED)
        engine.addImportPath(QStringLiteral("/opt/homebrew/share/qt/qml"));

    engine.rootContext()->setContextProperty("bookController", &bookController);
    engine.rootContext()->setContextProperty("statsProvider", &statsProvider);
    engine.rootContext()->setContextProperty("backupManager", &backupManager);
    engine.rootContext()->setContextProperty("syncManager", &syncManager);
    engine.rootContext()->setContextProperty("firstStart", &firstStart);
    engine.rootContext()->setContextProperty("achievements", &achievementManager);
    engine.rootContext()->setContextProperty("loans", &loanManager);
    engine.rootContext()->setContextProperty("catalog", &catalogClient);

    using namespace Qt::StringLiterals;
    const QUrl url(u"qrc:/qt/qml/BookWorm/qml/Main.qml"_s);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, []() { QCoreApplication::exit(-1); },
                     Qt::QueuedConnection);
    engine.load(url);

    // ── Automatic synchronisation ──
    //
    // Reaches the network only once a server has been connected; with sync off
    // both calls return immediately and nothing is attempted (D8).
    //
    // Neither direction can replace newer data with older. Every row carries
    // the time its user edited it and both sides apply the same rule, so a
    // machine that has been offline for a week cannot roll the server back to
    // what it remembers.
    g_app = &app;
    g_shutdownSync = &syncManager;

    syncManager.syncOnStart();

    // Also measured once at launch, after QML exists to hear the answer. The
    // library can change while this application is closed — pages moved on the
    // phone, an archive restored, a CSV imported — and an achievement earned in
    // the meantime should be announced when the window opens rather than wait
    // for the next unrelated edit. On a first run this finds nothing: the
    // constructor has already recorded what was earned, silently and on
    // purpose, so a long-standing library does not open onto thirty
    // notifications for things done over several years.
    achievementManager.recheck();

    // Closing the last window would otherwise quit immediately, leaving no live
    // event loop for the final exchange.
    app.setQuitOnLastWindowClosed(false);
    QObject::connect(&app, &QGuiApplication::lastWindowClosed, &app, []() { syncThenQuit(); });

    installTerminationHandler(&app);

    return app.exec();
}
