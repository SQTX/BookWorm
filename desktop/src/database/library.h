#pragma once

#include <QDateTime>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>

/**
 * The library file: where it is, how it is opened, and what is in it.
 */
namespace BookWorm::Library {

inline constexpr int SCHEMA_VERSION = 1;

/** The current instant in SQL, in the form every instant is stored in. */
extern const char *const NOW_SQL;

/** The tables that hold the library, parents before children. */
extern const QStringList TABLES;

enum class OpenResult { Ok, Failed, TooNew };

/** BOOKWORM_DB_FILE, else library.sqlite in the application data directory. */
QString filePath();

/**
 * Opens `path` on `db`, a QSQLITE connection, creating or upgrading the schema.
 * A file written by a newer version is left exactly as it was. Unless the result
 * is Ok, the connection is closed again.
 */
OpenResult open(QSqlDatabase &db, const QString &path, QString *error = nullptr);

/** The stored form of an instant: UTC, with milliseconds. Compared as text. */
QString instant(const QDateTime &when);

} // namespace BookWorm::Library
