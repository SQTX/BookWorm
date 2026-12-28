#pragma once

#include <QDebug>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

namespace BookWorm {

/**
 * Several writes that are stored together or not at all, and written to the
 * disk once. Undone on destruction unless commit() succeeded.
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
