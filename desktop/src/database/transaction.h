#pragma once

#include <QDebug>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

namespace BookWorm {

/**
 * Whether the rules of the schema refused this one row, so that the next may
 * still be stored. Any other error, such as a full disk, is the library's: it
 * may even have undone the whole transaction already.
 */
inline bool isRefusal(const QSqlError &error)
{
    // SQLITE_CONSTRAINT; the extended codes keep the primary one in the low byte.
    return (error.nativeErrorCode().toInt() & 0xff) == 19;
}

/**
 * Several writes that are stored together or not at all, and written to the
 * disk once. Undone on destruction unless commit() succeeded.
 *
 * Stop at the first error that isRefusal() does not explain: SQLite may have
 * rolled back by itself, and what follows would then be stored on its own.
 *
 * One inside another is a savepoint: undoing it leaves the outer one going.
 * Only for the application's one connection, which the nesting is counted for.
 */
class Transaction
{
public:
    explicit Transaction(const QSqlDatabase &db)
        : m_db(db)
        , m_outermost(s_depth == 0)
        // The write lock at once: waiting for it later can fail half way.
        , m_open(run(m_outermost ? "BEGIN IMMEDIATE" : "SAVEPOINT nested"))
    {
        if (m_open)
            ++s_depth;
    }

    ~Transaction()
    {
        if (!m_open)
            return;
        close();
        if (m_outermost) {
            run("ROLLBACK");
        } else {
            run("ROLLBACK TO nested");
            run("RELEASE nested");
        }
    }

    Transaction(const Transaction &) = delete;
    Transaction &operator=(const Transaction &) = delete;

    /** False when it could not begin; nothing may be written then. */
    explicit operator bool() const { return m_open; }

    bool commit()
    {
        if (!m_open || !run(m_outermost ? "COMMIT" : "RELEASE nested"))
            return false;
        close();
        return true;
    }

private:
    void close()
    {
        m_open = false;
        --s_depth;
    }

    bool run(const char *sql)
    {
        QSqlQuery q(m_db);
        if (q.exec(QString::fromLatin1(sql)))
            return true;
        qWarning() << sql << "failed:" << q.lastError().text();
        return false;
    }

    inline static int s_depth = 0;

    QSqlDatabase m_db;
    const bool m_outermost;
    bool m_open;
};

} // namespace BookWorm
