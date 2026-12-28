#pragma once

#include <QSqlDatabase>
#include <QString>

/**
 * Reads the database.sql of a backup made by version 1.9 or earlier, which is
 * what pg_dump wrote, into a library file. No PostgreSQL is involved.
 *
 * Only the COPY blocks are read. It may be the only copy of somebody's library,
 * so anything that cannot be read exactly is an error, never a skipped row.
 */
class DumpImporter
{
public:
    // Fills a new library opened by Library::open(). All or nothing.
    static bool import(const QString &sqlPath, QSqlDatabase &target, QString *error);
};
