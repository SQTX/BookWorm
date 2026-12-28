import QtQuick
import QtTest
import BookWorm

// Run through tests/run-qml-tests.sh.
TestCase {
    name: "BackupMessage"

    function said(language, message) {
        Theme.language = language;
        return Theme.backupMessage(message);
    }

    function test_covers_data() {
        return [
            { tag: "1",  n: 1,  pl: "1 okładka",   en: "1 cover" },
            { tag: "2",  n: 2,  pl: "2 okładki",   en: "2 covers" },
            { tag: "5",  n: 5,  pl: "5 okładek",   en: "5 covers" },
            { tag: "12", n: 12, pl: "12 okładek",  en: "12 covers" },
            { tag: "22", n: 22, pl: "22 okładki",  en: "22 covers" }
        ];
    }
    function test_covers(d) {
        var message = "Backup saved: " + d.n + " covers";
        compare(said("pl", message), "Zapisano kopię: " + d.pl);
        compare(said("en", message), "Backup saved: " + d.en);
    }

    function test_missing_covers() {
        var message = "Backup saved: 2 covers, 1 missing";
        compare(said("pl", message), "Zapisano kopię: 2 okładki, brakujących: 1");
        compare(said("en", message), "Backup saved: 2 covers, 1 missing");
    }

    function test_paths_are_kept_as_they_are() {
        var path = "/Users/sam/100% $& %1/kopia.zip";
        compare(said("pl", "Could not write to " + path), "Nie udało się zapisać do " + path);
        compare(said("en", "Could not write to " + path), "Could not write to " + path);
        compare(said("pl", "Could not copy the cover " + path), "Nie udało się skopiować okładki " + path);
        compare(said("en", "Could not copy the cover " + path), "Could not copy the cover " + path);
    }

    function test_restored_data() {
        var path = "/Users/sam/100% $& %1/before.zip";
        return [
            { tag: "plain", message: "Restored 5 books",
              pl: "Przywrócono: 5 książek", en: "Restored 5 books" },
            { tag: "with covers", message: "Restored 1 books, 2 covers",
              pl: "Przywrócono: 1 książka, 2 okładki", en: "Restored 1 book, 2 covers" },
            { tag: "everything", message: "Restored 22 books, 1 covers (3 covers could not be restored). Safety backup saved to " + path,
              pl: "Przywrócono: 22 książki, 1 okładka (nieprzywrócone: 3 okładki). Kopia bezpieczeństwa: " + path,
              en: "Restored 22 books, 1 cover (3 covers could not be restored). Safety backup: " + path }
        ];
    }
    function test_restored(d) {
        compare(said("pl", d.message), d.pl);
        compare(said("en", d.message), d.en);
    }

    function test_reasons_of_old_backups_data() {
        return [
            { tag: "cut", reason: "The backup is cut short: the end of the dump is missing",
              pl: "plik jest ucięty, brakuje jego końca" },
            { tag: "place", reason: "books, line 521: the data ends early",
              pl: "books, wiersz 521: dane się urywają" },
            { tag: "other table", reason: "another table, line 7: the data ends early",
              pl: "inna tabela, wiersz 7: dane się urywają" },
            { tag: "line", reason: "line 9: a COPY statement that cannot be read",
              pl: "wiersz 9: nieczytelne polecenie COPY" },
            { tag: "column", reason: "books, line 484: the value of title cannot be read",
              pl: "books, wiersz 484: nieczytelna wartość w kolumnie title" },
            { tag: "two numbers", reason: "tags, line 4: 5 values where 6 were expected",
              pl: "tags, wiersz 4: liczba wartości: 5, a powinno być: 6" },
            { tag: "SQLite", reason: "books, line 484: CHECK constraint failed: rating >= 1 AND rating <= 6",
              pl: "books, wiersz 484: CHECK constraint failed: rating >= 1 AND rating <= 6" }
        ];
    }
    function test_reasons_of_old_backups(d) {
        var message = "Could not read the backup from version 1.9 or earlier. Reason: ";
        compare(said("en", message + d.reason), message + d.reason);
        compare(said("pl", message + d.reason), "Nie udało się odczytać kopii z wersji 1.9 lub starszej. Powód: " + d.pl);
    }

    function test_other_messages_are_translated_whole() {
        compare(said("pl", "Could not copy the library"), "Nie udało się skopiować biblioteki");
        compare(said("en", "Could not copy the library"), "Could not copy the library");
    }
}
