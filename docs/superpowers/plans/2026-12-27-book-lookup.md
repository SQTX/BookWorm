# Book Lookup Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Fill in the book form from open catalogues, by ISBN or by title and author.

**Architecture:** `booklookup.js` decides what to ask and reads the replies, with no I/O. `CatalogClient` (C++) only fetches text and cover files. `BookLookupBar.qml` joins the two and offers editions; `BookForm.qml` applies the chosen one.

**Tech Stack:** Qt 6.12, QML/JS, QNetworkAccessManager, `qmltestrunner`, Qt Test.

**Spec:** `docs/superpowers/specs/2026-12-27-book-lookup-design.md`

## Global Constraints

- No schema or sync changes. No version number changes.
- Fill empty fields only; never save by itself; send nothing before Search is clicked.
- Requests go to `data.bn.org.pl`, `openlibrary.org` and `e-isbn.pl` over HTTPS. Covers may come from any HTTPS address a catalogue names (e-ISBN links to publishers' hosts, which redirect).
- Timeout 15 s per request. A cover is at most 10 MB and must decode as an image.
- Tests never reach the network, the live `wormbook` database, the user's settings, Keychain or server.
- Test data uses well-known books, never titles read from the user's library.
- UI text goes through `Theme.tr()` with a Polish entry in `translations.js`. Fields and sections stay on the form's equal columns.
- Run QML test files in parallel, at most four at a time.

## Findings (2026-12-27)

- The National Library matches ISBNs literally: no dashes, and books from before 2007 only by the 10-digit number. Of 32 Polish ISBNs, 16 were found by 13 digits and 27 by either.
- It needs Polish letters ("pulapki myslenia" finds nothing), ignores sorting, and takes 3–8 s for a title.
- `title=Solaris&author=Stanisław Lem` works in either name order.
- Open Library answers `api/books` with `{}` when it has nothing, and covers with 404 given `?default=false`.
- e-ISBN answers ONIX 3.0 XML, without a `<Product>` when it has nothing. 10 of 24 recent books had a cover; the three tried all downloaded, 270–810 KB.
- The packaged application already carries the TLS and image plugins.

## Review Focus

- **One catalogue is down and the others have nothing.** Say that not all of them answered, not "nothing found". (Task 3)
- **The form is closed, or another search started, while a reply is on its way.** The late reply must change nothing. (Tasks 2, 3)
- **The user types into a field while a search or cover is loading.** That field stays theirs, and Undo does not clear it. (Task 4)
- **A title that is a number or contains a comma**: "1984", "Hobbit, czyli tam i z powrotem". Both are titles. (Task 1)
- **A cover address that returns a web page.** It must not become the book's cover. (Task 2)

## Files

| File | Responsibility |
|---|---|
| `desktop/qml/logic/booklookup.js` | Reading the query, request addresses, parsing, ordering, merging |
| `desktop/src/catalog/catalogclient.h/.cpp` | Fetching text and covers, cancelling, deleting unused covers |
| `desktop/qml/components/BookLookupBar.qml` | Search field, progress, editions, messages |
| `desktop/qml/components/BookForm.qml` | Hosting the bar, filling and undoing |
| `desktop/src/main.cpp`, `desktop/CMakeLists.txt` | Context property `catalog`, new files |
| `desktop/src/database/databasemanager.h/.cpp` | `coverInUse()` |
| `desktop/qml/theme/translations.js` | Polish text |
| `desktop/tests/qml/tst_booklookup.qml`, `tst_booklookupbar.qml`, `tst_bookform.qml` | QML tests |
| `desktop/tests/qml/catalog/` | Recorded replies |
| `desktop/tests/cpp/CMakeLists.txt`, `tst_catalogclient.cpp`, `desktop/tests/run-cpp-tests.sh` | Test of the client against a local server |

---

### Task 1: Queries and replies

**Files:** create `desktop/qml/logic/booklookup.js`, `desktop/tests/qml/tst_booklookup.qml`, `desktop/tests/qml/catalog/*`; modify `desktop/CMakeLists.txt`, `desktop/tests/run-qml-tests.sh`.

**Interfaces — produces:**

- `parseQuery(text)` → `{kind: "empty"}`, `{kind: "badIsbn"}`, `{kind: "isbn", isbn13, isbn10}` (`isbn10` is `""` for 979 numbers) or `{kind: "title", attempts: [{title, author}]}`
- `requests(query)` → `[{source, url}]`, in the order to try; `source` is `"bn"`, `"openlibrary"` or `"eisbn"`
- `parse(source, body, isbn)` → array of editions, `[]` when there are none, `null` when the reply cannot be read; an empty body means none, `[]`. `isbn` is the 13-digit number searched for, or `""`
- edition: `{source, title, author, publisher, year, pages, language, isbn, genre, coverUrl}`; unknown text is `""`, unknown numbers `0`; `language` uses the form's names ("Polish")
- `order(editions, language)` → a new array, that language first, then newest, unknown years last
- `pages(text)` → number of pages, `0` when unknown
- `coverRequest(isbn)` → the e-ISBN address; `openLibraryCover(isbn)` → the cover address
- `fill(current, edition)` → `{field: value}` for fields empty in `current`, among `title, author, publisher, publicationYear, pageCount, language, isbn`

- [ ] **Step 1: Record replies** in `tests/qml/catalog/` with `curl`, trimmed to two or three records: `bn-isbn.json` (9788375797381), `bn-title.json` (Solaris, Lem), `bn-none.json`, `ol-isbn.json` (9780441172719), `ol-none.json`, `ol-title.json`, `eisbn.xml` (one with a cover, contact details of people removed), `eisbn-none.xml`. Tests read them through `XMLHttpRequest`; add `QML_XHR_ALLOW_FILE_READ=1` to `run-qml-tests.sh`.

- [ ] **Step 2: Write the failing tests**

```js
function test_query_data() { return [
    { tag: "13",       text: "978-83-7579-738-1", kind: "isbn", isbn13: "9788375797381", isbn10: "8375797383" },
    { tag: "10",       text: "83-204-1693-0",     kind: "isbn", isbn13: "9788320416930", isbn10: "8320416930" },
    { tag: "X",        text: "837298106x",        kind: "isbn", isbn13: "9788372981066", isbn10: "837298106X" },
    { tag: "979",      text: "9791032305690",     kind: "isbn", isbn13: "9791032305690", isbn10: "" },
    { tag: "mistyped", text: "9788375797382",     kind: "badIsbn" },
    { tag: "too short", text: "978837579738",     kind: "badIsbn" },
    { tag: "blank",    text: "   ",               kind: "empty" },
    { tag: "number title", text: "1984",          kind: "title" }
]; }

function test_title_and_author_split_at_the_last_comma() {
    compare(Lookup.parseQuery("Solaris, Stanisław Lem").attempts,
            [{ title: "Solaris", author: "Stanisław Lem" },
             { title: "Solaris, Stanisław Lem", author: "" }]);
    compare(Lookup.parseQuery("Solaris").attempts, [{ title: "Solaris", author: "" }]);
}

function test_isbn_requests() {
    var r = Lookup.requests(Lookup.parseQuery("83-204-1693-0"));
    compare(r.map(x => x.source), ["bn", "bn", "openlibrary", "eisbn"]);
    verify(r[0].url.indexOf("isbnIssn=9788320416930") > 0);
    verify(r[1].url.indexOf("isbnIssn=8320416930") > 0);
}
function test_title_requests() {      // each attempt at bn, then Open Library once
    var r = Lookup.requests(Lookup.parseQuery("Solaris, Lem"));
    compare(r.map(x => x.source), ["bn", "bn", "openlibrary"]);
}

function test_bn_edition() {
    var e = Lookup.parse("bn", read("bn-isbn.json"), "9788375797381")[0];
    compare(e.title, "Atomowe nawyki. drobne zmiany, niezwykłe efekty");
    compare(e.author, "James Clear");          // not the translator
    compare(e.publisher, "Galaktyka");
    compare(e.year, 2019); compare(e.pages, 284);
    compare(e.language, "Polish"); compare(e.isbn, "9788375797381");
    compare(e.genre, "Poradnik");
}

function test_pages_data() { return [
    { text: "284, [3] strony :", pages: 284 },
    { text: "CXXVIII, 649 s. ;", pages: 649 },
    { text: "2 t. w 1 wol. (615 s.) :", pages: 615 },
    { text: "[176] stron :", pages: 176 },
    { text: "517, [3] strony, [8] stron tablic :", pages: 517 },
    { text: "2 t. ;", pages: 0 }
]; }                                            // compare(Lookup.pages(text), pages)
```

Also: `test_open_library_edition` (Dune, Frank Herbert, 896 pages, a cover address), `test_eisbn_edition` (title, author from `PersonNameInverted` whether or not it has a comma, `coverUrl`), `test_nothing_found` (each `*-none` gives `[]`), `test_unreadable_reply` (`"<html>"` gives `null` for all three), `test_order`, and:

```js
function test_fill_leaves_what_is_there() {
    compare(Lookup.fill({ title: "Mine", author: " ", pageCount: 0, language: "" }, edition),
            { author: "James Clear", publisher: "Galaktyka", publicationYear: 2019,
              pageCount: 284, language: "Polish", isbn: "9788375797381" });
}
```

- [ ] **Step 3: Run** `desktop/tests/run-qml-tests.sh "$PWD/desktop/tests/qml/tst_booklookup.qml"`. Expected: fails, `booklookup.js` missing.

- [ ] **Step 4: Implement `booklookup.js`** (`.pragma library`, listed in CMake like the other logic files).
  - Text counts as an ISBN when it has nothing but digits, spaces, dashes and a final X, and at least 9 digits. The check digit decides between `isbn` and `badIsbn`.
  - National Library: `/api/institutions/bibs.json` with `kind=książka`, `limit=50` for titles. Read `marc.fields`: author `100$a` plus `700$a` where `$e` starts with "Autor" or "Współaut"; title `245$a`, `$n`, `$p`, `$b`, joined with ". " after trimming trailing ` / : ; = , .`; publisher `264$b` or `260$b` without quotes; pages `300$a`; year `publicationYear`; "Lem, Stanisław" becomes "Stanisław Lem". Records with no `245$a` are dropped.
  - `isbn`: the number searched for, else the record's first 13-digit one, else its first.
  - Pages: the largest number outside square brackets, else the first inside them; 0 unless the text says `s.` or `str`.
  - Open Library titles: `search.json` with `fields=title,author_name,cover_i,language,editions,editions.*`; offer the listed edition, not the work.
  - ONIX has no parser in QML. Read the few elements with regular expressions inside the first `<Product>`, and decode XML entities.

- [ ] **Step 5: Run the file again.** Expected: all pass. **Commit** `feat(desktop): read editions from open catalogues`.

---

### Task 2: Fetching

**Files:** create `desktop/src/catalog/catalogclient.h`, `.cpp`, `desktop/tests/cpp/CMakeLists.txt`, `desktop/tests/cpp/tst_catalogclient.cpp`, `desktop/tests/run-cpp-tests.sh`; modify `desktop/CMakeLists.txt`, `desktop/src/main.cpp`, `desktop/src/database/databasemanager.h/.cpp`.

**Interfaces — produces**, as context property `catalog`:

- `Q_INVOKABLE int get(const QString &url, const QJSValue &callback)`; calls `callback(ok, body)`; a 404 is `ok` with an empty body
- `Q_INVOKABLE int fetchCover(const QString &url, const QJSValue &callback)`; calls `callback(path)`, `""` on failure
- `Q_INVOKABLE void cancel(int id)`; the callback is never called afterwards
- `Q_INVOKABLE void discardCover(const QString &path)`; deletes only files inside `catalog-covers` that no book uses
- C++ only: `CatalogClient(const QString &coverDir, std::function<bool(const QString &)> inUse, QObject *parent)`, `setTestMode(quint16 port)` (allows plain HTTP to `127.0.0.1` on that port), `static constexpr int TIMEOUT_MS = 15000`, `setTimeout(int ms)`
- `bool DatabaseManager::coverInUse(const QString &path) const`; matches the plain path and its `file://` form

- [ ] **Step 1: Write the failing tests** against a `QTcpServer` on `127.0.0.1`, covers in a `QTemporaryDir`: `getReturnsBody`, `notFoundIsAnEmptyAnswer`, `serverErrorIsNotOk`, `timeoutIsNotOk` (timeout 200 ms), `refusesOtherHosts` (`https://example.com`, and plain `http://openlibrary.org`; no request is made), `cancelledCallbackIsNeverCalled`, `coverIsSavedUnderItsHash` (name is the SHA-256 plus the detected format's suffix), `coverFollowsRedirect`, `webPageIsNotACover`, `coverOverTheLimitIsRefused`, `discardKeepsACoverInUse`, `discardIgnoresFilesElsewhere` (including `../`).
- [ ] **Step 2: Write `run-cpp-tests.sh`**: configure and build `tests/cpp` in a temporary directory with the same Qt paths as the build command, run with `QT_QPA_PLATFORM=offscreen`. Run it. Expected: does not compile, `catalogclient.h` missing.
- [ ] **Step 3: Implement.** User-Agent `BookWorm/<version>`, nothing else identifying. `NoLessSafeRedirectPolicy`. Stop a cover as soon as it passes 10 MB, without waiting for its end. Write through `QSaveFile`. Recognise images with `QImageReader`; keep the original bytes.
- [ ] **Step 4: Run `run-cpp-tests.sh`.** Expected: all pass.
- [ ] **Step 5: Register** `catalog` in `main.cpp` with `<AppDataLocation>/catalog-covers` and `coverInUse`; reconfigure and build. Expected: builds without warnings from the new files. **Commit** `feat(desktop): fetch catalogue replies and covers`.

---

### Task 3: The search bar

**Files:** create `desktop/qml/components/BookLookupBar.qml`, `desktop/tests/qml/tst_booklookupbar.qml`; modify `desktop/CMakeLists.txt`, `translations.js`.

**Interfaces**
- Consumes: Task 1 functions; `catalog.get`, `catalog.cancel`.
- Produces: `property string text`, `property string language`, `readonly property bool busy`, `property string message`, `signal chosen(var edition)`, `function search()`, `function reset(text)` (cancels, clears, sets the text). Object names: `lookupText`, `lookupSearch`, `lookupCancel`, `lookupMessage`, `lookupResults`.
- `catalog` is used only inside `search()` and when something is pending, so existing tests that host `BookForm` need no stub.

- [ ] **Step 1: Write the failing tests** with a stub `catalog` that records addresses and holds callbacks: `test_nothing_is_sent_before_search`, `test_stops_at_the_first_catalogue_with_results`, `test_asks_the_next_when_empty`, `test_one_isbn_result_is_chosen_at_once`, `test_several_results_are_listed`, `test_one_title_result_is_still_listed`, `test_mistyped_isbn_sends_nothing`, `test_nothing_found`, `test_no_connection` (all failed), `test_some_did_not_answer` (one failed, the rest empty), `test_cancel`, `test_late_reply_after_reset_is_ignored`, `test_enter_searches`.
- [ ] **Step 2: Run the file.** Expected: fails, `BookLookupBar` is not a type.
- [ ] **Step 3: Implement.** Field and button in one row at `controlHeight`; while busy the button reads "Cancel" and a small `BusyIndicator` shows. Editions in a list of at most 220 px with `WheelScroll` and `PageScrollBar`: title and author, then publisher, year, pages and language, leaving out what is unknown. Rows are equal in height, and the whole row is clickable. An unreadable reply counts as no answer.

| English key | Polish |
|---|---|
| ISBN, or title, author | ISBN albo tytuł, autor |
| Search | Szukaj |
| This ISBN has a typo | W tym numerze ISBN jest błąd |
| Nothing found. Check the spelling, including Polish letters. | Nic nie znaleziono. Sprawdź pisownię, także polskie znaki. |
| No connection to the catalogues | Brak połączenia z katalogami |
| Not every catalogue answered. Try again later. | Nie wszystkie katalogi odpowiedziały. Spróbuj później. |

- [ ] **Step 4: Run the file.** Expected: all pass. **Commit** `feat(desktop): search bar for open catalogues`.

---

### Task 4: Filling in the form

**Files:** modify `desktop/qml/components/BookForm.qml`, `desktop/tests/qml/tst_bookform.qml`, `translations.js`.

**Interfaces — consumes:** `BookLookupBar`; `Lookup.fill`, `Lookup.openLibraryCover`, `Lookup.coverRequest`, `Lookup.parse`; `catalog.fetchCover`, `catalog.get`, `catalog.cancel`, `catalog.discardCover`.

- [ ] **Step 1: Write the failing tests**
  - `test_choosing_fills_empty_fields_only`: with a title typed, it stays, and author, publisher, year, pages and ISBN are filled.
  - `test_language_of_a_new_book`: an untouched default is replaced; one the user picked is not; an existing book's never is.
  - `test_undo_restores_only_what_was_filled`: a filled field edited since keeps the edit.
  - `test_edit_starts_with_title_and_author`: the bar holds "Solaris, Stanisław Lem" and nothing was requested.
  - `test_genre_is_only_a_hint`: `saved.genre` is unchanged and the hint shows the catalogue's name.
  - `test_cover_is_fetched_when_missing`: Open Library first; on `""` e-ISBN's `coverUrl`.
  - `test_cover_of_the_book_is_kept`: with a cover, nothing is fetched.
  - `test_cover_chosen_by_hand_meanwhile_wins`: the late download is discarded.
  - `test_unused_cover_is_discarded`: on Cancel and on Undo; not after Save.
  - `test_closing_cancels_requests`.
  - `test_saving_untouched_changes_nothing` still passes as it is.
- [ ] **Step 2: Run the file.** Expected: the new tests fail, the old pass.
- [ ] **Step 3: Implement.** The bar is the first item of `content`, above the cover, at full width. Under it one line: "Filled in from <catalogue>: author, pages" with a ghost Undo button, and "Genre in the catalogue: …" when there is one. Names: "Biblioteka Narodowa", "Open Library", "e-ISBN". Add mode still starts with the cursor in the title field.
- [ ] **Step 4: Run every QML test file**, four at a time, and `run-cpp-tests.sh`. Expected: no failures. **Commit** `feat(desktop): fill in a book from open catalogues`.

---

### Task 5: In the real application

**Files:** modify `CHANGELOG.md` (new "Unreleased" section), `README.md`, `CLAUDE.md`.

- [ ] **Step 1:** Build, then run on the copy with `BOOKWORM_PROFILE=Look BOOKWORM_DB_NAME=wormbook_scratch_look`, only when no other BookWorm is running. Look up ISBN 9788375797381, "Solaris, Lem", 9780441172719 and a mistyped ISBN. Expected: editions, filled fields, a cover for the English one, and the typo message. Check all three themes, in Polish and English.
- [ ] **Step 2:** Save one book with a fetched cover. Expected: `cover_image_path` in the copy points into `BookWorm-Look/catalog-covers`; after cancelling another one, no new file is left there.
- [ ] **Step 3:** `desktop/tools/package-app.sh`. Expected: `check-bundle.sh` reports every check ok. Repeat one ISBN search in the packaged application, which has its own TLS plugin.
- [ ] **Step 4:** Update the documents, including that `catalog-covers` is separate from `covers` and why. **Commit** `docs: describe looking a book up`.
