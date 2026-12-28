#pragma once

#include <QByteArray>
#include <QString>

namespace BookWorm::Config {
    inline constexpr auto APP_NAME    = "BookWorm";
    inline constexpr auto APP_VERSION = "2.1.0-beta.1";
    inline constexpr auto APP_ORG     = "sqtx";

    /**
     * True in the self-contained bundle made by tools/package-app.sh.
     *
     * Such a bundle must take every plugin from inside itself. A plugin found
     * anywhere else links to Homebrew's Qt, and loading it would put a second
     * copy of Qt in the process.
     */
#ifdef BOOKWORM_PACKAGED
    inline constexpr bool PACKAGED = true;
#else
    inline constexpr bool PACKAGED = false;
#endif

    inline QString envOr(const char *name, const QString &fallback)
    {
        const QByteArray value = qgetenv(name);
        return value.isEmpty() ? fallback : QString::fromLocal8Bit(value);
    }

    /**
     * The name settings and application data are filed under.
     *
     * BOOKWORM_PROFILE=Check gives a run its own of both, so it can be tried
     * without touching the user's: the library is in the application data, and
     * sync is off in a fresh profile, so neither the Keychain nor the server is
     * reached. BOOKWORM_DB_FILE names another library file; see Library::filePath().
     */
    inline QString appName()
    {
        const QString profile = envOr("BOOKWORM_PROFILE", QString());
        return profile.isEmpty() ? QString::fromLatin1(APP_NAME)
                                 : QStringLiteral("%1-%2").arg(QLatin1String(APP_NAME), profile);
    }
}
