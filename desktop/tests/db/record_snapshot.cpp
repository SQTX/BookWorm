// Run by hand, once: fills a scratch PostgreSQL database with a made-up library
// and writes down what version 1.9 answers about it.
//
//   record_snapshot <out.json>              fill an empty database, then write
//   record_snapshot --snapshot <out.json>   write what the database already holds
//
// --snapshot is not strictly read-only: the managers create their tables, and
// record earned achievements, when those are missing. A loaded fixture has both.
//
// BOOKWORM_DB_NAME must name a bookworm_scratch_ database.

#include <QCoreApplication>
#include <QFile>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "constants.h"
#include "snapshot.h"

namespace {

DatabaseManager &db() { return DatabaseManager::instance(); }

void require(bool ok, const char *what)
{
    if (!ok)
        qFatal("record_snapshot: failed: %s", what);
}

QVariant run(const QString &sql)
{
    QSqlQuery q(db().database());
    if (!q.exec(sql))
        qFatal("record_snapshot: %s\n%s", qPrintable(q.lastError().text()), qPrintable(sql));
    return q.next() ? q.value(0) : QVariant();
}

QDate day(const char *iso)
{
    return iso ? QDate::fromString(QLatin1String(iso), Qt::ISODate) : QDate();
}

QString u(const char *utf8) { return QString::fromUtf8(utf8); }

struct Row {
    const char *title;
    const char *author;
    const char *genre;
    int pages;
    const char *status;
    int rating;
    const char *start;
    const char *end;
    const char *type;
    const char *audio;
    int current;
    const char *series;
};

int add(const Book &book)
{
    const int id = db().insertBook(book);
    require(id > 0, qPrintable(book.title));
    return id;
}

int add(const Row &r)
{
    Book b;
    b.title = u(r.title);
    b.author = u(r.author);
    b.genre = u(r.genre);
    b.pageCount = r.pages;
    b.status = u(r.status);
    b.rating = r.rating;
    b.startDate = day(r.start);
    b.endDate = day(r.end);
    b.itemType = u(r.type);
    b.audioMode = u(r.audio);
    b.currentPage = r.current;
    b.series = u(r.series);
    return add(b);
}

// Text that a dump has to escape, and text that looks like the escapes.
const char *AWKWARD =
    "Tab\there\nSecond line\r\nA backslash \\ and a typed \\t \\n \\N\n"
    "\"Double\" and 'single' quotes, emoji \xF0\x9F\x93\x9A, "
    "Za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87 g\xC4\x99\xC5\x9Bl\xC4\x85 ja\xC5\xBA\xC5\x84\n"
    "\\.\n\n  trailing spaces  ";

void fill()
{
    const char *lotr = "The Lord of the Rings";
    const char *witcher = "Wied\xC5\xBAmin";

    // 2023: pages of the finished books average 346.5, ratings 4.5.
    const int fellowship = add(Row{"The Fellowship of the Ring", "J.R.R. Tolkien", "Fantasy", 423,
        "read", 6, "2022-12-10", "2023-01-01", "book", "none", 423, lotr});
    const int towers = add(Row{"The Two Towers", "J.R.R. Tolkien", "Fantasy", 352,
        "read", 5, "2023-01-05", "2023-02-14", "book", "none", 352, lotr});
    add(Row{"The Return of the King", "J.R.R. Tolkien", "Fantasy", 416,
        "read", 5, "2023-02-15", "2023-03-20", "book", "none", 416, lotr});
    const int solaris = add(Row{"Solaris", "Stanis\xC5\x82""aw Lem", "Science Fiction", 204,
        "read", 4, "2023-05-01", "2023-05-10", "book", "audiobook", 204, ""});
    add(Row{"Eden", "Stanis\xC5\x82""aw Lem", "Science Fiction", 270,
        "read", 4, "2023-06-15", "2023-07-02", "book", "none", 270, ""});
    const int dune = add(Row{"Dune", "Frank Herbert", "Science Fiction", 414,
        "read", 3, "2023-12-01", "2023-12-31", "book", "audiobook_support", 414, ""});

    // 2024: pages average 297.6, ratings 4.6.
    const int pride = add(Row{"Pride and Prejudice", "Jane Austen", "Romance", 279,
        "read", 5, "2024-01-01", "2024-01-15", "book", "none", 279, ""});
    const int emma = add(Row{"Emma", "Jane Austen", "Romance", 474,
        "read", 4, "2024-01-16", "2024-02-02", "book", "none", 474, ""});
    const int orwell = add(Row{"Nineteen Eighty-Four", "George Orwell", "Dystopia, Classics", 328,
        "read", 5, "2024-03-01", "2024-04-04", "book", "none", 328, ""});
    add(Row{"Animal Farm", "George Orwell", "Satire", 112,
        "read", 4, "2024-06-20", "2024-06-30", "book", "audiobook", 112, ""});
    add(Row{"The Cyberiad", "Stanis\xC5\x82""aw Lem", "Science Fiction", 295,
        "read", 5, "2024-08-11", "2024-09-01", "book", "none", 295, ""});

    // 2025.
    add(Row{"Ender's Game", "Orson Scott Card", "Science Fiction", 324,
        "read", 6, "2025-01-01", "2025-01-31", "book", "none", 324, ""});
    const int maus = add(Row{"Maus", "Art Spiegelman", "Graphic Novel", 296,
        "read", 5, "2025-02-20", "2025-03-03", "comic", "none", 296, ""});
    add(Row{"A Study in Scarlet", "Arthur Conan Doyle", "Crime", 123,
        "read", 0, nullptr, "2025-04-10", "book", "audiobook", 123, ""});
    add(Row{"The Hound of the Baskervilles", "Arthur Conan Doyle", "Crime", 256,
        "read", 3, "2025-04-20", "2025-05-05", "book", "none", 256, ""});
    add(Row{"Akira, Vol. 1", "Katsuhiro Otomo", "Cyberpunk", 361,
        "read", 4, "2025-06-01", "2025-06-06", "manga", "none", 361, ""});
    add(Row{"On the Electrodynamics of Moving Bodies", "Albert Einstein", "Physics", 31,
        "read", 6, "2025-07-07", "2025-07-07", "article", "none", 31, ""});
    add(Row{"The Meaning of Relativity", "Albert Einstein", "Physics", 176,
        "read", 5, "2025-07-10", "2025-07-30", "book", "none", 176, ""});
    add(Row{"Research on Radioactive Substances", "Marie Curie", "Chemistry", 142,
        "read", 5, "2025-08-01", "2025-08-08", "thesis", "none", 142, ""});
    add(Row{"National Geographic", "National Geographic Society", "Travel", 130,
        "read", 2, nullptr, "2025-09-09", "magazine", "none", 130, ""});
    add(Row{"The Times", "The Times", "", 48,
        "read", 1, nullptr, "2025-10-10", "newspaper", "none", 48, ""});
    // The seventh author with two books, rated low enough to fall off the list.
    add(Row{"And Then There Were None", "Agatha Christie", "Crime", 272,
        "read", 2, "2025-10-11", "2025-10-20", "book", "none", 272, ""});
    add(Row{"Murder on the Orient Express", "Agatha Christie", "Crime", 256,
        "read", 1, "2025-10-21", "2025-10-30", "book", "none", 256, ""});
    add(Row{"Ostatnie \xC5\xBCyczenie", "Andrzej Sapkowski", "Fantasy", 332,
        "read", 5, "2025-11-01", "2025-11-11", "book", "none", 332, witcher});
    // Finished, but nobody remembers when or how long it was.
    const int iliad = add(Row{"The Iliad", "Homer", "Epic", 0,
        "read", 4, nullptr, nullptr, "book", "none", 0, ""});

    add(Row{"Miecz przeznaczenia", "Andrzej Sapkowski", "Fantasy", 343,
        "planned", 0, nullptr, nullptr, "book", "none", 0, witcher});
    add(Row{"Krew elf\xC3\xB3w", "Andrzej Sapkowski", "Fantasy", 296,
        "abandoned", 0, "2025-11-12", nullptr, "book", "none", 30, witcher});
    add(Row{"Finnegans Wake", "James Joyce", "Classics", 628,
        "abandoned", 2, "2024-08-01", nullptr, "book", "none", 40, ""});
    add(Row{"English Grammar in Use", "Raymond Murphy", "Language", 380,
        "planned", 0, nullptr, nullptr, "workbook", "none", 0, ""});
    add(Row{"The Voynich Manuscript", "Unknown", "", 240,
        "planned", 0, "2023-06-01", nullptr, "other", "none", 0, ""});

    const int war = add(Row{"War and Peace", "Leo Tolstoy", "Classics", 1225,
        "reading", 0, "2024-01-29", nullptr, "book", "none", 300, ""});
    add(Row{"Don Quixote", "Miguel de Cervantes", "Classics", 992,
        "reading", 0, "2025-12-01", nullptr, "book", "audiobook", 50, ""});
    add(Row{"Moby-Dick", "Herman Melville", "Classics", 635,
        "reading", 0, "2025-09-01", nullptr, "book", "none", 635, ""});

    // Every optional field empty.
    Book bare;
    bare.title = u("Beowulf");
    bare.author = u("Anonymous");
    bare.language = QString();
    add(bare);

    // A row as synchronisation can leave it: NULL where the form writes a value.
    Book odyssey = bare;
    odyssey.title = u("The Odyssey");
    odyssey.author = u("Homer");
    odyssey.pageCount = 541;
    const int nulls = add(odyssey);

    // Every text at its limit; the emoji is one character to the database.
    const auto full = [](const QString &start, int limit) {
        return start + QString(limit - start.size() - 1, QLatin1Char('x'))
               + u("\xF0\x9F\x93\x9A");
    };
    Book limits;
    limits.title = full(u("Ulysses "), 512);
    limits.author = full(u("James Joyce "), 512);
    limits.genre = full(u("Modernism "), 128);
    limits.isbn = full(u("978-"), 20);
    limits.publisher = full(u("Shakespeare and Company "), 256);
    limits.series = full(u("Dublin "), 256);
    limits.language = full(u("English "), 64);
    limits.coverImagePath = u("/tmp/covers/") + QString(1024 - 16, QLatin1Char('c')) + u(".jpg");
    limits.publicationYear = 32767;
    limits.publicationDate = day("1922-02-02");
    limits.pageCount = 99999;
    limits.currentPage = 99999;
    limits.rating = 6;
    limits.isNonFiction = true;
    limits.isPriority = true;
    limits.summary = u("Long ").repeated(2000);
    add(limits);

    Book geb;
    geb.title = u("G\xC3\xB6""del, Escher, Bach: \"an Eternal Golden Braid\"");
    geb.author = u("Douglas R. Hofstadter");
    geb.genre = u("Mathematics, Philosophy");
    geb.pageCount = 777;
    geb.status = u("reading");
    geb.startDate = day("2025-03-01");
    geb.currentPage = 120;
    geb.notes = u(AWKWARD);
    geb.summary = u("\\N");
    geb.review = u("Controls \b \f \v and a path C:\\new\\table\nCOPY public.books FROM stdin;");
    geb.isbn = u("978-0-465-02656-2");
    geb.publisher = u("Basic Books");
    geb.publicationYear = 1979;
    geb.publicationDate = day("1979-02-05");
    geb.language = u("Polski");
    geb.coverImagePath = u("/tmp/covers/1.jpg");
    geb.isNonFiction = true;
    geb.isPriority = true;
    const int braid = add(geb);

    // Titles whose order by bytes is not their order in a language.
    const int house = add(Row{"dom z li\xC5\x9B""ci", "Mark Z. Danielewski", "Horror", 709,
        "reading", 0, "2025-07-01", nullptr, "book", "none", 210, ""});
    const int kindly = add(Row{"\xC5\x81""askawe", "Jonathan Littell", "Novel", 1043,
        "reading", 0, "2025-07-02", nullptr, "book", "none", 160, ""});
    add(Row{"\xC4\x86wiczenia stylistyczne", "Raymond Queneau", "Novel", 204,
        "reading", 0, "2025-09-01", nullptr, "book", "none", 20, ""});

    // Added only to be deleted, which leaves a gap in the ids.
    const int gone = add(Row{"Frankenstein", "Mary Shelley", "Gothic", 280,
        "planned", 0, nullptr, nullptr, "book", "none", 0, ""});

    // Rows written by hand, as a reread and a second cover would leave them.
    run(u("UPDATE books SET read_count = 3 WHERE id = %1").arg(fellowship));
    run(u("UPDATE books SET cover_image_path = 'file:///tmp/covers/my%20cover.jpg', "
          "cover_hash = repeat('ab', 32) WHERE id = %1").arg(towers));
    run(u("UPDATE books SET cover_hash = repeat('0123456789abcdef', 4) WHERE id = %1").arg(braid));
    run(u("UPDATE books SET notes = '', review = E'\\\\N' WHERE id = %1").arg(solaris));

    // ─── Tags ──────────────────────────────────────────────────────────────
    require(db().addTagWithColor(u("favourite"), u("#e91e63")), "tag");
    require(db().addTagWithColor(u("po\xC5\xBCyczone"), u("#3f51b5")), "tag");
    require(db().addTagWithColor(u("to reread"), u("#009688")), "tag");
    require(db().addTagWithColor(u("short-lived"), u("#000000")), "tag");
    // Byte order would put these as Zoo, dom, then the Polish initials.
    require(db().addTagWithColor(u("dom"), u("#795548")), "tag");
    require(db().addTagWithColor(u("\xC5\x81\xC3\xB3""d\xC5\xBA"), u("#607d8b")), "tag");
    require(db().addTagWithColor(u("Zoo"), u("#ff9800")), "tag");
    require(db().addTagWithColor(u("\xC4\x87wiczenia"), u("#8bc34a")), "tag");
    require(db().syncTagsForBook(fellowship, {u("to reread"), u("favourite"), u("Zoo"),
        u("\xC5\x81\xC3\xB3""d\xC5\xBA"), u("dom"), u("\xC4\x87wiczenia")}), "tags");
    require(db().syncTagsForBook(solaris, {u("po\xC5\xBCyczone"), u("favourite"), u("short-lived")}), "tags");
    require(db().syncTagsForBook(braid, {u("to reread")}), "tags");
    require(db().syncTagsForBook(gone, {u("favourite")}), "tags");

    // ─── Quotes and highlights ─────────────────────────────────────────────
    require(db().addQuote(braid, u(AWKWARD), 7), "quote");
    require(db().addQuote(braid, u("\\N"), 0), "quote");
    require(db().addQuote(braid, u("\\."), 12), "quote");
    require(db().addQuote(fellowship, u("Not all those who wander are lost."), 0), "quote");
    require(db().addQuote(pride, u("It is a truth universally acknowledged"), 1), "quote");
    require(db().addQuote(orwell, u("Big Brother is watching you"), 3), "quote");
    require(db().addQuote(orwell, u("Deleted later"), 4), "quote");

    // With and without pages in one book: where the pageless ones sort matters.
    require(db().addHighlight(braid, u("Without a page"), 0, QString()), "highlight");
    require(db().addHighlight(braid, u("Later page"), 300, u(AWKWARD)), "highlight");
    require(db().addHighlight(braid, u("Same page, first"), 20, u("\\N")), "highlight");
    require(db().addHighlight(braid, u("Same page, second"), 20, u("a\tb")), "highlight");
    require(db().addHighlight(braid, u("Also without a page"), 0, u("note")), "highlight");
    require(db().addHighlight(dune, u("Litany against fear"), 8, u("Fear is the mind-killer")), "highlight");
    require(db().addHighlight(dune, u("Deleted later"), 9, QString()), "highlight");

    // ─── Reading sessions ──────────────────────────────────────────────────
    const auto read = [](int book, const char *date, int from, int to, const char *source = "manual") {
        require(db().restoreSession(book, day(date), from, to, u(source)), date);
    };
    // Five days running, across the end of a month.
    read(war, "2024-01-29", 0, 40);
    read(war, "2024-01-30", 40, 95);
    read(war, "2024-01-31", 95, 120);
    read(war, "2024-02-01", 120, 180);
    read(war, "2024-02-02", 180, 300);
    // Two sources on one day.
    read(solaris, "2023-05-10", 150, 180);
    read(solaris, "2023-05-10", 180, 204, "completion");
    read(solaris, "2023-05-07", 0, 150);
    read(dune, "2023-12-30", 200, 300);
    read(dune, "2023-12-31", 300, 414, "completion");
    read(pride, "2024-01-01", 0, 60);
    read(emma, "2023-12-31", 0, 25);
    read(braid, "2025-03-01", 0, 45);
    read(braid, "2025-03-04", 45, 120);
    read(braid, "2025-03-09", 120, 133);
    read(maus, "2025-03-03", 0, 296, "completion");
    read(maus, "2025-03-01", 0, 100);
    read(nulls, "2025-04-02", 0, 33);
    read(iliad, "2025-04-03", 0, 21);
    read(gone, "2025-05-05", 0, 50);
    read(war, "2025-06-06", 300, 310);

    // More than the recent list holds, none on days next to each other.
    for (int i = 0; i < 8; ++i) {
        const QDate date = QDate(2025, 7, 2).addDays(i * 6);
        require(db().restoreSession(house, date, i * 25, i * 25 + 20 + i, u("manual")), "session");
        require(db().restoreSession(kindly, date.addDays(3), i * 20, i * 20 + 10 + i, u("manual")), "session");
    }

    // ─── Challenges ────────────────────────────────────────────────────────
    // Their start dates are set below; insertChallenge stamps today.
    const auto challenge = [](const char *name, const char *metric, int target,
                              const char *deadline, const char *unit, int count) {
        require(db().insertChallenge(u(name), u(metric), target, day(deadline), u(unit), count) > 0, name);
    };
    challenge("Zima z Tolkienem", "books", 4, "2023-03-31", "months", 3);
    challenge("Five hundred pages", "pages", 500, "2024-02-29", "custom", 0);
    challenge("Twenty a day", "pages_per_day", 20, "2024-02-04", "days", 7);
    challenge("A book a week", "books", 52, "2025-12-25", "years", 1);
    challenge("Deleted later", "books", 1, "2025-01-31", "days", 30);

    // ─── Loans ─────────────────────────────────────────────────────────────
    LoanManager loans;
    const auto lend = [&loans](int book, const char *direction, const char *who,
                               const char *out, const char *back, const char *note) {
        require(loans.startLoan(book, u(direction), u(who), u(out), u(note)), who);
        if (!back)
            return;
        const int id = run(u("SELECT max(id) FROM book_loans")).toInt();
        require(loans.endLoan(id, u(back)), who);
    };
    lend(solaris, "lent", "Alex", "2024-03-01", "2024-03-15", "Came back\twith a bent corner\n\\N");
    lend(emma, "borrowed", "Sam", "2024-01-10", "2024-02-02", "");
    lend(solaris, "lent", "\xC5\x81ucja", "2025-01-01", "2025-01-01", "Same day");
    lend(pride, "lent", "dom kultury", "2025-02-01", "2025-02-20", "");
    lend(orwell, "lent", "Zenon", "2025-03-01", "2025-03-11", "");
    lend(dune, "lent", "Alex", "2025-10-01", nullptr, "");
    lend(war, "borrowed", "City library", "2025-11-20", nullptr, "Due in spring");
}

// Ids, uuids and instants that do not change between runs.
void pin()
{
    const struct { const char *table; const char *prefix; bool created; } tables[] = {
        {"books", "b0000000", true},           {"tags", "a0000000", false},
        {"challenges", "c0000000", true},      {"favorite_quotes", "f0000000", false},
        {"highlights", "d0000000", true},      {"reading_sessions", "e0000000", true},
    };

    for (const auto &t : tables) {
        const QString table = u(t.table);
        // The trigger would set updated_at to now.
        run(u("ALTER TABLE %1 DISABLE TRIGGER %1_touch_updated_at").arg(table));
        run(u("UPDATE %1 SET uuid = ('%2-0000-4000-8000-' || lpad(id::text, 12, '0'))::uuid, "
              // Not in the order of the ids, so that the order by it shows.
              "updated_at = timestamptz '2025-01-01 10:00:00.123456+00' "
              "+ (id * 37 % 97) * interval '1 day 61.010101 seconds', "
              "client_updated_at = timestamptz '2025-01-01 09:30:00.571789+00' + id * interval '1 day 61.010101 seconds'")
                .arg(table, u(t.prefix)));
        if (t.created)
            run(u("UPDATE %1 SET created_at = timestamptz '2023-01-01 08:00:00.654321+00' "
                  "+ id * interval '1 day 61.010101 seconds'").arg(table));
    }

    // The instant takeSnapshot() asks for changes since, to the millisecond.
    for (const auto &t : tables)
        run(u("UPDATE %1 SET client_updated_at = '2025-01-03 12:00:00.5+00' WHERE id = 3")
                .arg(u(t.table)));

    // A challenge starts on the day of created_at. None is near midnight: 1.9
    // took that day in UTC, later versions take the local one.
    const struct { const char *name; const char *created; } starts[] = {
        {"Zima z Tolkienem", "2023-01-01 12:00:00.123456+00"},
        {"Five hundred pages", "2024-01-01 12:00:00+00"},
        {"Twenty a day", "2024-01-29 06:15:30.5+00"},
        {"A book a week", "2024-12-26 18:45:12.000789+00"},
        {"Deleted later", "2025-01-01 12:00:00+00"},
    };
    for (const auto &s : starts)
        run(u("UPDATE challenges SET created_at = '%2' WHERE name = '%1'").arg(u(s.name), u(s.created)));

    // Rows with NULL where the application normally writes a value.
    run(u("UPDATE books SET item_type = NULL, audio_mode = NULL, current_page = NULL, "
          "language = NULL, is_non_fiction = NULL, is_priority = NULL "
          "WHERE title = 'The Odyssey'"));

    for (const auto &t : tables)
        run(u("ALTER TABLE %1 ENABLE TRIGGER %1_touch_updated_at").arg(u(t.table)));

    run(u("UPDATE book_loans SET created_at = timestamptz '2024-01-01 12:00:00.000001+00' "
          "+ id * interval '1 day'"));
}

// One pending deletion of every kind.
void remove()
{
    const auto id = [](const char *sql) {
        const int found = run(u(sql)).toInt();
        require(found > 0, sql);
        return found;
    };
    require(db().deleteBook(id("SELECT id FROM books WHERE title = 'Frankenstein'")), "book");
    require(db().deleteTag(id("SELECT id FROM tags WHERE name = 'short-lived'")), "tag");
    require(db().removeQuote(id("SELECT id FROM favorite_quotes WHERE quote = 'Deleted later'")), "quote");
    require(db().removeHighlight(id("SELECT id FROM highlights WHERE title = 'Deleted later'")), "highlight");
    require(db().deleteChallenge(id("SELECT id FROM challenges WHERE name = 'Deleted later'")), "challenge");
    require(db().deleteSession(id("SELECT id FROM reading_sessions WHERE session_date = '2025-06-06'")), "session");

    run(u("UPDATE sync_tombstones SET deleted_at = timestamptz '2025-12-01 20:00:00.987654+00' "
          "+ id * interval '1 minute'"));
}

void achieve()
{
    // Records silently whatever the library has already earned.
    AchievementManager achievements;

    run(u("UPDATE achievements_unlocked SET "
          "unlocked_at = timestamptz '2025-02-02 19:20:21.345678+00', "
          "shown_at = timestamptz '2025-02-03 07:00:00.111222+00'"));
    // One earned elsewhere and not announced yet, and one that the library no
    // longer justifies: it stays earned.
    run(u("UPDATE achievements_unlocked SET shown_at = NULL, "
          "unlocked_at = timestamptz '2025-12-31 23:59:59.25+00' WHERE key = 'read_5'"));
    run(u("INSERT INTO achievements_unlocked (key, unlocked_at, shown_at) VALUES "
          "('read_250', '2024-07-07 07:07:07.070707+00', '2024-07-07 07:07:08+00')"));
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(u("bookworm-test"));
    QCoreApplication::setApplicationName(u("record_snapshot"));

    const QStringList args = app.arguments().mid(1);
    const bool readOnly = args.size() == 2 && args.first() == QLatin1String("--snapshot");
    if (!readOnly && args.size() != 1)
        qFatal("usage: record_snapshot [--snapshot] <out.json>");

    // Before anything connects: unset, the name is the live library.
    if (!BookWorm::Config::dbName().startsWith(u("bookworm_scratch_")))
        qFatal("record_snapshot only runs against a bookworm_scratch_ database");

    // initializeSchema() keeps a flag in the settings.
    QTemporaryDir settings;
    require(settings.isValid(), "temporary directory");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QCoreApplication::addLibraryPath(u("/opt/homebrew/share/qt/plugins"));
    require(db().connect(), "connect");

    if (!readOnly) {
        require(db().initializeSchema(), "schema");
        require(run(u("SELECT count(*) FROM books")).toInt() == 0, "the database must be empty");
        fill();
        pin();
        remove();
        achieve();
    }

    QFile out(args.last());
    require(out.open(QIODevice::WriteOnly), "open the output file");
    out.write(QJsonDocument(takeSnapshot()).toJson());
    return 0;
}
