#include "loanmanager.h"

#include "../database/databasemanager.h"
#include "../database/nameorder.h"

#include <QDate>
#include <QDebug>
#include <QSqlError>
#include <QSqlQuery>

#include <algorithm>

namespace {

/** Everything a row needs to render, including the book it belongs to. */
const char *SELECT_COLUMNS =
    "SELECT l.id, l.book_id, l.direction, l.counterparty,"
    "       l.loaned_on, l.returned_on, COALESCE(l.note, '') AS note,"
    "       b.title, b.author, COALESCE(b.cover_image_path, '') AS cover"
    "  FROM book_loans l JOIN books b ON b.id = l.book_id";

/** The day named, or today for none; invalid when the text is not a day. */
QDate dayOrToday(const QString &isoDate)
{
    return isoDate.isEmpty() ? QDate::currentDate() : QDate::fromString(isoDate, Qt::ISODate);
}

} // namespace

LoanManager::LoanManager(QObject *parent)
    : QObject(parent)
{
    refreshOpen();
}

void LoanManager::reload()
{
    refreshOpen();
    emit changed();
}

void LoanManager::refreshOpen()
{
    m_open.clear();

    QSqlQuery q(DatabaseManager::instance().database());
    if (!q.exec(QStringLiteral(
            "SELECT book_id, counterparty, direction FROM book_loans "
            " WHERE returned_on IS NULL"))) {
        qWarning() << "loans: cannot read open loans:" << q.lastError().text();
        return;
    }

    while (q.next())
        m_open.insert(q.value(0).toInt(), { q.value(1).toString(), q.value(2).toString() });
}

int LoanManager::lentOutCount() const
{
    int n = 0;
    for (const Open &loan : m_open) {
        if (loan.direction == QLatin1String("lent"))
            ++n;
    }
    return n;
}

int LoanManager::borrowedCount() const
{
    return m_open.size() - lentOutCount();
}

QString LoanManager::holderOf(int bookId) const
{
    return m_open.value(bookId).counterparty;
}

bool LoanManager::startLoan(int bookId, const QString &direction,
                            const QString &counterparty, const QString &isoDate,
                            const QString &note)
{
    const QString who = counterparty.trimmed();
    if (bookId <= 0 || who.isEmpty())
        return false;
    if (direction != QLatin1String("lent") && direction != QLatin1String("borrowed"))
        return false;

    QSqlQuery q(DatabaseManager::instance().database());
    q.prepare(QStringLiteral(
        "INSERT INTO book_loans (book_id, direction, counterparty, loaned_on, note) "
        "VALUES (:book, :direction, :who, :day, NULLIF(:note, ''))"));
    q.bindValue(QStringLiteral(":book"), bookId);
    q.bindValue(QStringLiteral(":direction"), direction);
    q.bindValue(QStringLiteral(":who"), who);
    // An invalid day is bound as NULL, which the column refuses.
    q.bindValue(QStringLiteral(":day"), dayOrToday(isoDate));
    q.bindValue(QStringLiteral(":note"), note.trimmed());

    if (!q.exec()) {
        // The likely failure is the partial unique index: this book is already
        // out. That is a refusal the caller can explain, not a fault.
        qWarning() << "loans: cannot open loan:" << q.lastError().text();
        return false;
    }

    refreshOpen();
    emit changed();
    return true;
}

bool LoanManager::endLoan(int loanId, const QString &isoDate)
{
    // Bound as NULL it would leave the loan open and still count as done.
    const QDate day = dayOrToday(isoDate);
    if (!day.isValid()) {
        qWarning() << "loans: cannot close loan: not a day:" << isoDate;
        return false;
    }

    QSqlQuery q(DatabaseManager::instance().database());
    q.prepare(QStringLiteral(
        "UPDATE book_loans SET returned_on = :day "
        // Only an open one. Closing a closed loan would silently move a date
        // the user already recorded.
        " WHERE id = :id AND returned_on IS NULL"));
    q.bindValue(QStringLiteral(":id"), loanId);
    q.bindValue(QStringLiteral(":day"), day);

    if (!q.exec()) {
        qWarning() << "loans: cannot close loan:" << q.lastError().text();
        return false;
    }
    if (q.numRowsAffected() == 0)
        return false;

    refreshOpen();
    emit changed();
    return true;
}

bool LoanManager::deleteLoan(int loanId)
{
    QSqlQuery q(DatabaseManager::instance().database());
    q.prepare(QStringLiteral("DELETE FROM book_loans WHERE id = :id"));
    q.bindValue(QStringLiteral(":id"), loanId);

    if (!q.exec()) {
        qWarning() << "loans: cannot delete loan:" << q.lastError().text();
        return false;
    }

    refreshOpen();
    emit changed();
    return true;
}

QVariantList LoanManager::query(const QString &where, const QString &order,
                                const QVariantList &binds) const
{
    QSqlQuery q(DatabaseManager::instance().database());
    q.prepare(QString::fromLatin1(SELECT_COLUMNS) + QStringLiteral(" WHERE ") + where
              + QStringLiteral(" ORDER BY ") + order);
    for (int i = 0; i < binds.size(); ++i)
        q.bindValue(i, binds.at(i));

    if (!q.exec()) {
        qWarning() << "loans: query failed:" << q.lastError().text();
        return {};
    }

    const QDate today = QDate::currentDate();
    QVariantList out;
    while (q.next()) {
        const QDate returnedOn = q.value(5).toDate();
        QVariantMap row;
        row[QStringLiteral("id")] = q.value(0).toInt();
        row[QStringLiteral("bookId")] = q.value(1).toInt();
        row[QStringLiteral("direction")] = q.value(2).toString();
        row[QStringLiteral("counterparty")] = q.value(3).toString();
        row[QStringLiteral("loanedOn")] = q.value(4).toString();
        row[QStringLiteral("returnedOn")] = q.value(5).toString();
        row[QStringLiteral("note")] = q.value(6).toString();
        // Against the return date once it is back, so a closed loan reports how
        // long it was out rather than how long ago it happened.
        row[QStringLiteral("days")] =
            int(q.value(4).toDate().daysTo(returnedOn.isValid() ? returnedOn : today));
        row[QStringLiteral("title")] = q.value(7).toString();
        row[QStringLiteral("author")] = q.value(8).toString();
        row[QStringLiteral("coverImagePath")] = q.value(9).toString();
        row[QStringLiteral("open")] = q.value(5).toString().isEmpty();
        out.append(row);
    }
    return out;
}

QVariantList LoanManager::openLoans() const
{
    // Longest out first: the one most likely to have been forgotten is the one
    // worth putting at the top.
    return query(QStringLiteral("l.returned_on IS NULL"),
                 QStringLiteral("l.loaned_on ASC, l.id ASC"));
}

QVariantList LoanManager::history() const
{
    return query(QStringLiteral("l.returned_on IS NOT NULL"),
                 QStringLiteral("l.returned_on DESC, l.id DESC"));
}

QVariantList LoanManager::forBook(int bookId) const
{
    return query(QStringLiteral("l.book_id = ?"),
                 QStringLiteral("l.loaned_on DESC, l.id DESC"), { bookId });
}

QVariantMap LoanManager::openLoanFor(int bookId) const
{
    const QVariantList rows = query(
        QStringLiteral("l.book_id = ? AND l.returned_on IS NULL"),
        QStringLiteral("l.id DESC"), { bookId });
    return rows.isEmpty() ? QVariantMap() : rows.first().toMap();
}

QStringList LoanManager::people() const
{
    QSqlQuery q(DatabaseManager::instance().database());
    if (!q.exec(QStringLiteral("SELECT DISTINCT counterparty FROM book_loans"))) {
        qWarning() << "loans: cannot read names:" << q.lastError().text();
        return {};
    }

    QStringList out;
    while (q.next())
        out.append(q.value(0).toString());
    std::sort(out.begin(), out.end(), BookWorm::NameOrder());
    return out;
}
