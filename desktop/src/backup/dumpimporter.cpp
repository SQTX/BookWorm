#include "dumpimporter.h"
#include "../database/library.h"

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringDecoder>
#include <QTimeZone>
#include <QVariant>

#include <functional>
#include <optional>

namespace Library = BookWorm::Library;

namespace {

const QByteArray END_OF_BLOCK = "\\.";
const QByteArray END_OF_DUMP = "-- PostgreSQL database dump complete";
const QByteArray EMPTY_VALUE = "\\N";

// A COPY statement has no tab, a row of two or more columns always has one.
// A row of a one-column table could read like this; none of ours is one, and
// for any other it is better to refuse the backup than to lose a table.
bool isCopyStatement(const QByteArray &line)
{
    return line.startsWith("COPY ") && line.endsWith("FROM stdin;") && !line.contains('\t');
}

// Where the rows of one table are in the file.
struct Block {
    qint64 offset = 0;
    int line = 0;           // of the COPY statement
    QStringList columns;
};

using Row = QHash<QString, QVariant>;

QString at(const QString &table, int line, const QString &why)
{
    return QStringLiteral("%1, line %2: %3").arg(table).arg(line).arg(why);
}

// The next line without its newline; false when the file cannot be read.
bool readLine(QFile &file, QByteArray &line)
{
    line = file.readLine();
    if (line.isEmpty())
        return false;
    if (line.endsWith('\n'))
        line.chop(1);
    return true;
}

QString unquoted(const QString &name)
{
    return name.size() > 1 && name.startsWith(u'"') && name.endsWith(u'"')
        ? name.mid(1, name.size() - 2) : name;
}

// First pass: where each table's rows are, and that the dump is whole.
bool findBlocks(QFile &file, QHash<QString, Block> &blocks, QString &error)
{
    static const QRegularExpression header(
        QStringLiteral("\\ACOPY (\\S+) \\((.+)\\) FROM stdin;\\z"));
    bool complete = false;
    int number = 0;
    QByteArray line;

    while (!file.atEnd()) {
        if (!readLine(file, line)) {
            error = QStringLiteral("The backup could not be read");
            return false;
        }
        ++number;
        if (line == END_OF_DUMP)
            complete = true;
        if (!isCopyStatement(line))
            continue;

        // Skipping a statement that is not understood would lose its rows.
        const QRegularExpressionMatch match = header.match(QString::fromUtf8(line));
        if (!match.hasMatch()) {
            error = QStringLiteral("line %1: a COPY statement that cannot be read").arg(number);
            return false;
        }
        QString table = match.captured(1);
        if (table.startsWith(QStringLiteral("public.")))
            table = unquoted(table.mid(7));

        Block block;
        block.offset = file.pos();
        block.line = number;
        const QStringList columns = match.captured(2).split(QStringLiteral(", "));
        for (const QString &column : columns)
            block.columns << unquoted(column);

        do {
            // The next statement before the end: rows, or whole tables, are missing.
            if (file.atEnd() || !readLine(file, line) || isCopyStatement(line)) {
                // Any name could stand there, and only ours may reach the user.
                error = at(Library::TABLES.contains(table) ? table : QStringLiteral("another table"),
                           number, QStringLiteral("the data ends early"));
                return false;
            }
            ++number;
        } while (line != END_OF_BLOCK);

        if (!Library::TABLES.contains(table))
            continue;
        if (blocks.contains(table)) {
            error = at(table, block.line, QStringLiteral("the table appears twice"));
            return false;
        }
        blocks.insert(table, block);
    }

    if (!blocks.contains(QStringLiteral("books"))) {
        error = QStringLiteral("The backup has no books table");
        return false;
    }
    if (!complete) {
        error = QStringLiteral("The backup is cut short: the end of the dump is missing");
        return false;
    }
    return true;
}

// The bytes a COPY value stands for; false for an escape pg_dump does not write.
bool unescape(const QByteArray &field, QByteArray &out)
{
    out.clear();
    out.reserve(field.size());
    for (qsizetype i = 0; i < field.size(); ++i) {
        char c = field.at(i);
        if (c == '\\') {
            if (++i == field.size())
                return false;
            switch (field.at(i)) {
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'v': c = '\v'; break;
            case '\\': c = '\\'; break;
            default: return false;
            }
        }
        out.append(c);
    }
    return true;
}

// "2024-03-10 00:30:00.123456+01" in the stored form.
std::optional<QString> instantFrom(const QString &text)
{
    static const QRegularExpression form(QStringLiteral(
        "\\A(\\d{4}-\\d\\d-\\d\\d) (\\d\\d:\\d\\d:\\d\\d)(?:\\.(\\d{1,6}))?"
        "([+-])(\\d\\d)(?::(\\d\\d))?(?::(\\d\\d))?\\z"));
    const QRegularExpressionMatch m = form.match(text);
    if (!m.hasMatch())
        return std::nullopt;

    const QDate date = QDate::fromString(m.captured(1), Qt::ISODate);
    const QTime time = QTime::fromString(m.captured(2), Qt::ISODate);
    if (!date.isValid() || !time.isValid())
        return std::nullopt;

    const int offset = (m.captured(4) == QStringLiteral("-") ? -1 : 1)
        * (m.captured(5).toInt() * 3600 + m.captured(6).toInt() * 60 + m.captured(7).toInt());
    // Rounded to milliseconds as 1.9 read it; addMSecs carries into the next second.
    const int microseconds = m.captured(3).leftJustified(6, u'0').toInt();
    const QDateTime when = QDateTime(date, time, QTimeZone::UTC)
                               .addSecs(-offset)
                               .addMSecs((microseconds + 500) / 1000);
    const QString stored = Library::instant(when);
    if (stored.isEmpty())
        return std::nullopt;
    return stored;
}

bool isText(const QString &type)
{
    return type != QStringLiteral("BOOLEAN") && type != QStringLiteral("INTEGER")
        && type != QStringLiteral("DATE") && type != QStringLiteral("TIMESTAMP");
}

// A value of the dump as the column of declared type `type` stores it.
std::optional<QVariant> convert(const QByteArray &field, const QString &type)
{
    if (field == EMPTY_VALUE)
        return QVariant();

    QByteArray bytes;
    // SQLite counts and compares text only up to a NUL byte.
    if (!unescape(field, bytes) || bytes.contains('\0'))
        return std::nullopt;
    // A damaged character is an error, not a replacement mark.
    QStringDecoder decode(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless
                                                    | QStringDecoder::Flag::ConvertInitialBom);
    const QString text = decode(bytes);
    if (decode.hasError())
        return std::nullopt;
    // Text goes in as its bytes: from a QString, a leading U+FEFF or U+FFFE
    // would be taken for a byte order mark.
    if (isText(type))
        return QVariant(bytes.isEmpty() ? QByteArray("") : bytes);

    if (type == QStringLiteral("BOOLEAN")) {
        if (text == QStringLiteral("t") || text == QStringLiteral("f"))
            return QVariant(text == QStringLiteral("t") ? 1 : 0);
        return std::nullopt;
    }
    if (type == QStringLiteral("INTEGER")) {
        bool ok = false;
        const qlonglong number = text.toLongLong(&ok);
        if (ok)
            return QVariant(number);
        return std::nullopt;
    }
    if (type == QStringLiteral("DATE")) {
        if (text.size() == 10 && QDate::fromString(text, Qt::ISODate).isValid())
            return QVariant(text);
        return std::nullopt;
    }
    if (type == QStringLiteral("TIMESTAMP")) {
        const std::optional<QString> stored = instantFrom(text);
        if (stored)
            return QVariant(*stored);
    }
    return std::nullopt;
}

struct Derived {
    QString column;
    std::function<QVariant(const Row &)> value;
};

// What 1.9 would have filled in on upgrading a library older than the dump's
// columns. Values the dump does hold are never touched, but for one: a book
// without updated_at, which 1.9 repaired at every start.
QList<Derived> derivations(const QString &table, const QStringList &columns)
{
    QList<Derived> derived;
    const auto missing = [&columns](const char *name) {
        return !columns.contains(QLatin1String(name));
    };
    const auto copy = [](const char *from) {
        const QString source = QString::fromLatin1(from);
        return [source](const Row &row) { return row.value(source); };
    };

    if (table == QStringLiteral("books")) {
        const QString now = Library::instant(QDateTime::currentDateTimeUtc());
        derived.append({ QStringLiteral("updated_at"), [now](const Row &row) {
            for (const char *name : { "updated_at", "created_at" }) {
                const QVariant value = row.value(QLatin1String(name));
                if (!value.isNull())
                    return value;
            }
            return QVariant(now);
        } });
        if (missing("client_updated_at"))
            derived.append({ QStringLiteral("client_updated_at"), copy("updated_at") });
        if (missing("read_count")) {
            derived.append({ QStringLiteral("read_count"), [](const Row &row) {
                return QVariant(row.value(QStringLiteral("status")).toString()
                                    == QStringLiteral("read") ? 1 : 0);
            } });
        }
    } else if (!missing("updated_at") && missing("client_updated_at")) {
        derived.append({ QStringLiteral("client_updated_at"), copy("updated_at") });
    }

    if (table == QStringLiteral("challenges") && missing("target_value") && !missing("target_books"))
        derived.append({ QStringLiteral("target_value"), copy("target_books") });
    // Otherwise every old achievement would be announced again.
    if (table == QStringLiteral("achievements_unlocked") && missing("shown_at"))
        derived.append({ QStringLiteral("shown_at"), copy("unlocked_at") });

    return derived;
}

// Second pass, for one table. Messages never quote a row: they reach logs.
bool loadTable(QFile &file, const QString &table, const Block &block,
               QSqlDatabase &target, QString &error)
{
    QHash<QString, QString> types;
    {
        QSqlQuery info(target);
        if (!info.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table))) {
            error = at(table, block.line, info.lastError().databaseText());
            return false;
        }
        while (info.next())
            types.insert(info.value(1).toString(), info.value(2).toString());
    }

    QStringList columns;
    for (const QString &column : block.columns) {
        if (types.contains(column))
            columns << column;
    }
    // Without its number, what belongs to a row could not be told.
    if (types.contains(QStringLiteral("id")) && !columns.contains(QStringLiteral("id"))) {
        error = at(table, block.line, QStringLiteral("there is no id column"));
        return false;
    }

    const QList<Derived> derived = derivations(table, columns);
    for (const Derived &d : derived) {
        if (!columns.contains(d.column))
            columns << d.column;
    }

    QStringList places;
    for (const QString &column : std::as_const(columns))
        places << (isText(types.value(column)) ? QStringLiteral("CAST(? AS TEXT)")
                                               : QStringLiteral("?"));
    QSqlQuery insert(target);
    if (!insert.prepare(QStringLiteral("INSERT INTO %1 (%2) VALUES (%3)")
                            .arg(table, columns.join(QStringLiteral(", ")),
                                 places.join(QStringLiteral(", "))))) {
        error = at(table, block.line, insert.lastError().databaseText());
        return false;
    }

    if (!file.seek(block.offset)) {
        error = at(table, block.line, QStringLiteral("the backup could not be read"));
        return false;
    }

    QByteArray line;
    for (int number = block.line + 1;; ++number) {
        if (!readLine(file, line)) {
            error = at(table, number, QStringLiteral("the backup could not be read"));
            return false;
        }
        if (line == END_OF_BLOCK)
            return true;

        // A tab inside a value is escaped, so every tab separates two values.
        const QList<QByteArray> fields = line.split('\t');
        if (fields.size() != block.columns.size()) {
            error = at(table, number, QStringLiteral("%1 values where %2 were expected")
                                          .arg(fields.size()).arg(block.columns.size()));
            return false;
        }

        Row row;
        for (qsizetype i = 0; i < fields.size(); ++i) {
            const QString &column = block.columns.at(i);
            if (!types.contains(column))
                continue;
            const std::optional<QVariant> value = convert(fields.at(i), types.value(column));
            if (!value) {
                error = at(table, number,
                           QStringLiteral("the value of %1 cannot be read").arg(column));
                return false;
            }
            row.insert(column, *value);
        }
        // SQLite would give a missing id a number of its own.
        if (types.contains(QStringLiteral("id")) && row.value(QStringLiteral("id")).isNull()) {
            error = at(table, number, QStringLiteral("a row without an id"));
            return false;
        }
        for (const Derived &d : derived)
            row.insert(d.column, d.value(row));

        for (qsizetype i = 0; i < columns.size(); ++i)
            insert.bindValue(int(i), row.value(columns.at(i)));
        if (!insert.exec()) {
            error = at(table, number, insert.lastError().databaseText());
            return false;
        }
    }
}

bool load(const QString &sqlPath, QSqlDatabase &target, QString &error)
{
    QFile file(sqlPath);
    if (!file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("The backup could not be opened: %1").arg(file.errorString());
        return false;
    }

    QHash<QString, Block> blocks;
    if (!findBlocks(file, blocks, error))
        return false;

    if (!target.transaction()) {
        error = target.lastError().databaseText();
        return false;
    }
    // In the order of TABLES, whatever the dump's, so that parents come first.
    bool ok = true;
    for (const QString &table : Library::TABLES) {
        if (ok && blocks.contains(table))
            ok = loadTable(file, table, blocks.value(table), target, error);
    }
    if (ok && !target.commit()) {
        error = target.lastError().databaseText();
        ok = false;
    }
    if (!ok)
        target.rollback();
    return ok;
}

} // namespace

bool DumpImporter::import(const QString &sqlPath, QSqlDatabase &target, QString *error)
{
    QString why;
    const bool ok = load(sqlPath, target, why);
    if (error)
        *error = why;
    return ok;
}
