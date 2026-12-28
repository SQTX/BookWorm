# Changelog

Notable changes to BookWorm. Newest first. Versions follow
[semantic versioning](https://semver.org): the desktop application's version is
the project's version, and the server and iPhone app ship alongside it.

Kept from v1.5.0 onward; earlier releases are described in their
[GitHub release notes](https://github.com/SQTX/BookWorm/releases).

---

## v2.1.0-beta.2 — unreleased

The download now works on macOS 14.4 and newer, and on Macs with an Intel processor.
The first beta needed macOS 27.3 and Apple silicon.

- The public DMG is built with The Qt Company's own Qt 6.12.1 instead of Homebrew's.
- The list of licences names the third-party code inside Qt, with its authors.
- The tests can run on that Qt, natively or as on an Intel Mac.

Known limits: not notarised, so the first start needs **Open Anyway** in System
Settings; the achievement notification is silent.

## v2.1.0-beta.1 — 2026-12-28

The first version with a ready download, for anybody with a recent Mac.

- The DMG needs no Homebrew and no Qt. It carries instructions in Polish and English,
  the licences of all libraries inside and the addresses of their source.
- The packaged application is distributed under the GNU GPL, version 3, because it
  contains Qt Charts. The source code stays under the MIT licence. The About window
  says so and leads to the source.
- `package-app.sh --public` makes the DMG. It signs without a personal certificate, and
  `check-bundle.sh --public` stops it when personal data is found inside.

Known limits: Apple silicon only; a recent macOS; not notarised, so the first start
needs **Open Anyway** in System Settings; the achievement notification is silent.

## v2.0.0 — 2026-12-28

The library is one file now, and BookWorm no longer needs a PostgreSQL server (#83).

### Moving from version 1.9 or earlier

**Make a backup in 1.9 before you replace the application.** The new version does not
read the old database by itself.

1. In version 1.9: Settings → Backup → **Back Up Now**, while PostgreSQL is still
   installed.
2. Quit BookWorm and keep the old application: rename it, or keep its DMG.
3. Install the new one, start it, choose **Load from a backup…** and pick that ZIP.
4. Check your books. Only then remove PostgreSQL, if nothing else uses it.

The old database is left untouched. If you replaced 1.9 without a backup, you need 1.9
and PostgreSQL once more to make it. Loading it replaces a library started meanwhile:
books added there are then only in its safety backup. What to do in each case is in
[docs/INSTALL-DESKTOP.md](docs/INSTALL-DESKTOP.md#4-moving-from-version-19-or-earlier).

### Added

- **The first start asks what to begin with**: a new library, or one from a backup.
  Nothing is synchronised until you have chosen.
- `BOOKWORM_PROFILE` now has a library of its own and needs nothing else.
  `BOOKWORM_DB_FILE` opens another library file. Use it together with a profile: on its
  own, the run has your usual settings and sync.

### Changed

- **No database server.** Books, sessions, loans and achievements are in `library.sqlite`
  in BookWorm's own folder. The server for sync is unchanged and still uses PostgreSQL.
- **Backup and restore need no other programs.** Backups made by version 1.9 and earlier
  can still be restored.
- **A restore replaces everything or nothing.** One that failed half way used to leave an
  empty library.
- **A backup is read back and compared with the library** before it counts as saved. A
  cover that is there but cannot be read now stops the backup and is named; it used to be
  left out.
- Genres, series, authors and publishers are listed in the order of the interface
  language, as are books sorted by title or author.
- What backup and restore report is now in Polish too.
- **Confirmation windows look alike**: equal buttons in the chosen language, red for what
  cannot be taken back. Return no longer confirms them.
- `BOOKWORM_DB_NAME`, `_HOST`, `_PORT`, `_USER` and `_PASSWORD` no longer do anything, and
  `desktop/tools/build-qpsql-driver.sh` is gone.

### Fixed

- **Nothing is synchronised until you have answered "Which library should win?"**, also
  after Cancel and after a restart. Until now the next automatic exchange mixed the two
  libraries anyway. "Sync now" asks again. A library that already syncs goes on as before.
- With sync on, the restore window says that the next exchange brings back what the server
  knows, and how to avoid it.
- A backup from version 1.9 or earlier that cannot be read says why, in a window that stays.
- Settings do not open from the menu bar over an open window such as the book form, which
  could then save into a library restored meanwhile.
- "Start Reading" in the Library and the names of automatic backups use today's date, not
  yesterday's, just after midnight.
- A double click on a confirmation acts once. Deleting a book that way could leave Undo
  with nothing to bring back.
- The icons in the settings are at their full size.
- The number of achievements earned was one too high.
- The reminder to make a backup can appear right after the first book or a loaded backup,
  not only at the next start.
- An empty library shows its whole message. In a narrow window the filters take two lines
  instead of pushing "Add Book" out of the window.
- The filters of the Library, Table and Statistics are in the chosen language, and
  changing the language no longer resets them. A search carried over from another page
  is visible.
- **Books that come from the server keep their tags.** They used to arrive without, and
  the next edit could delete the tags on the server. Books already here without tags get
  them back at the next exchange, if the server still has them.
- **A tag deleted and made again, or made on two devices, stays on its books.**
- A tag with a comma in its name is no longer sent to the server as two tags.
- **Changes are sent also when the clocks of this Mac and the server differ.** With the
  server's clock ahead, some never left this Mac.
- **"Sign in again" after a restart**: a likely cause is gone. After a restart, a renewed
  sign-in was not stored, so the next start used one that the server no longer accepted.
- Signing out while the sign-in was just being renewed no longer signs you back in, and
  quitting at that moment waits until the new one is stored.
- **Reading just after midnight counts for the new day.** Sessions, loans and challenges
  followed the day in UTC, which in Poland starts an hour or two later.
- Covers you chose yourself are still sent to the server after a restore.
- A restored library does not announce everything earned long ago, and neither does one
  that the server fills for the first time.
- Saving a book says so when its tags could not be stored, and an Undo that failed can be
  tried again.
- When the library cannot be read, an export leaves the chosen file as it was, and nothing
  is sent to the server. Both used to go on as if it were empty.

---

## v1.9.0 — 2026-12-28

Books filled in from open catalogues, and nothing typed is lost when a save fails
(#78, #79, #80).

### Added

- **A book can be filled in from open catalogues.** Type an ISBN, or a title and
  author, at the top of the book form and choose an edition: the National Library
  of Poland is asked first, then Open Library, then e-ISBN. Only empty fields are
  filled, Undo takes it back, and nothing is saved until you save. Works when
  editing too. A missing cover is looked for as well, though many Polish books
  have none.
- `desktop/tests/run-cpp-tests.sh` tests the part that talks to the catalogues,
  against a server on this machine, and `desktop/tests/run-db-tests.sh` tests saving
  against a database of its own.

### Fixed

- **A book that cannot be saved no longer takes the form with it.** The form stays
  open with everything typed and says why in its bottom row, naming the field when
  a text is too long. The same goes for a book deleted on another device while it
  was being edited, which used to look saved.
- Errors outside the form (deleting, exporting, updating progress and so on) used
  to go unseen. They now show at the bottom of the window, above any open dialog.
- **Quotes, highlights, notes, summaries, reviews and challenges survive a failed
  save too.** The dialog, or the text on the book's page, stays as typed and says
  why. Going back, changing page or closing the window waits until the text is
  saved or discarded with the new *Discard changes* button.
- **A text too long for its field is caught while it is being typed.** The field turns
  red, the form says how long it may be, and saving waits. Nothing is cut off. This
  covers books, highlights, challenges and the name on a loan; tag names simply stop
  at their limit.

---

## v1.8.0 — 2026-12-27

Every page drawn again on one grid, and an application that no longer needs
Homebrew's Qt to open (#72, #73, #74).

### Added

- **An application that carries its own Qt.** `desktop/tools/package-app.sh`
  builds `BookWorm.app` and a DMG that no longer depend on Homebrew's Qt, so an
  upgrade cannot stop the installed copy from opening. It refuses to produce
  either if anything inside still loads from Homebrew, and proves it by starting
  the application with Homebrew unreadable. PostgreSQL is still needed.
- **A reminder when the library has no recent backup.** After 14 days, or if there
  has never been one, a strip above the page offers to make one. Dismissing it
  lasts until the next launch. A longer automatic interval is respected.
- `BOOKWORM_PROFILE` runs the application with its own settings and data
  directory, for trying things without touching the real ones. It has to be
  given a database too, with `BOOKWORM_DB_NAME`, and refuses to start without.
- The first desktop tests: `desktop/tests/run-qml-tests.sh`. They need neither
  the application nor a database.

### Changed

- **The mouse wheel moves pages at a useful speed.** Every notch now counts the
  same however fast the wheel turns: eight quick ones used to move the library by
  less than one row, and now move it by about three. Trackpads are unchanged.
- The library opens faster: covers load in the background instead of one after
  another before anything is shown.
- **A book lent to somebody looks lent.** Its card is greyed out with a ribbon
  across the cover. A book borrowed from somebody stays clear, since it is here.
- **The book form is laid out on one grid.** Every field has the same width, a
  label above it and the same border. Status, page, rating and dates sit together
  near the top, genres are separate tags to remove or add, and the page and year
  can be left empty. A new book starts in the language of the interface.
- **The page of a book shows the book, not five empty boxes.** The top carries the
  cover, progress or rating, and the next step: start, update the page, finish,
  lend. Below it, side by side, are the facts about the book and its reading
  history: dates, pace, expected finish and the last reading days as a chart.
  Quotes, highlights, notes, summary and review share one panel with tabs, and
  what you type there is saved when you leave it.
- **A challenge says whether you are keeping up.** A line on the progress bar marks
  where an even pace would be today, and four figures give what is left, the time,
  the pace it takes and how far ahead or behind you are. The books finished along
  the way are shown by their covers. Ended challenges have their own section.
- **Series are shown as shelves.** Every book of a series is there by its cover,
  the unread ones faded, with the average rating and what you are reading now.
- **The statistics overview is one grid.** Every row holds panels of the same size:
  totals, books and pages against last year, the library beside the ratings,
  authors beside the years. The ring names each status with its count and share,
  abandoned books included. Numbers are written the Polish way in Polish.
- **A series is put together on the Series page.** "New series" or the pencil on a
  series opens all books by their covers: mark the ones that belong, unmark the
  rest, rename it if needed. Marking a book of another series moves it.
- **A challenge can be edited**: its name, what it counts, the target and both
  dates. It can also start later: the card then counts the days to the start.
- **Achievements are grouped by what they reward**, each group with its count, and
  the three closest to being earned come first.
- **Lending shows a card for every book**, with its cover, who has it and for how
  long. The cover opens the book. The lending window uses the same fields as the
  book form and suggests names already used.
- In Polish the library is now called "Biblioteczka".
- **Statistics open with this year against the last one**, in books and pages. The
  monthly chart puts the two years side by side instead of drawing one as a line.
  New sections show the authors you read most and how your ratings spread. Average
  completion and read rate are gone: the first counted every finished book as
  100%, the second repeated the chart beside it.
- **The right-click menu says which book it is about.** It opens with the title
  and, for a book being read, the page, the percentage and a progress bar. The
  likely action comes first and stands out, every entry has an icon, and Delete
  sits on its own at the bottom.
- **"Add Pages" is now "Update page…"**, because it always asked for the page you
  are on. The number is selected on opening, so typing it and pressing Enter is
  enough; +10, +25 and +50 are there for the mouse. The dialog shows how many
  pages that adds, calls a lower number a correction, and on the last page offers
  to finish the book.

### Fixed

- **Server: libraries with published security advisories are updated**, one of them
  critical and six high, all within compatible versions. No migration; the server
  has to be redeployed to get them.
- Deleting an entry from the lending history asks first.
- The lending window no longer offers yesterday's date just after midnight, and
  a date that is wrong or still ahead cannot be saved.
- Buttons and covers can be found and pressed with VoiceOver.
- Deleting a challenge asks first.
- A challenge no longer shows as expired on its last day.
- Editing a book no longer resets how many times it has been read.
- A new book no longer gets 2024 as its year of publication unless you say so.
- A date that does not exist is pointed out in the book form instead of being
  dropped without a word on saving.
- Statistics count every genre of a book by itself. "Adventurous, Fantasy" used to
  be a genre of its own. "Sci-fi" and "Science Fiction" count together.
- The monthly chart's axis shows whole numbers, each once.
- The scroll bar stands in the margin instead of lying over section counts and the
  last column.
- The name of whoever has a book no longer pushes icons over the status on its card.
- On the Lending page, who has each book now lines up in one column.
- Settings and the About dialog show the real version. Both had said 1.0.0 since
  the first release.
- Finishing a book that has no page count no longer resets its progress to zero.
- Progress can be entered for a book with no page count; the field was capped at
  zero.
- The menu no longer offers to lend a book that was lent a moment earlier.

---

## v1.7.0 — 2026-10-28

Things to earn and books to get back — and the month in which the desktop
refused to open three times, which is now the last such month.

### Added

- **🏆 Achievements.** Thirty-nine across ten metrics: library size, books read,
  books read this year, pages, series completed, genres, longest streak,
  rereads, ratings, notes taken. A panel slides in at the top right with
  artwork, a title, one line and a chime; several earned by one action queue
  and play in turn rather than stacking. A sidebar page lists all of them —
  earned ones accented and dated, locked ones dimmed with a progress bar and an
  `n / target` counter, because an achievement whose shape nobody can see is
  not a goal, it is a surprise (#67).
  - The first run seeds silently. A library of years satisfies a dozen of the
    catalogue at once, and fifteen notifications for things done long ago is
    not a welcome. Everything after that is a real event and is announced.
  - Nothing is ever taken away. Deleting a book can drop a count back under a
    threshold; the achievement stays.
  - Earning and announcing are separate facts. A book finished on the phone
    while the desktop is closed is earned then and announced at the next
    launch, oldest first; an application killed mid-notification has not
    consumed it.
  - Local to the machine and deliberately not synced: both clients read the
    same library and reach the same result on their own.
  - Artwork for the shelf and books-finished families, three tiers past a
    thousand, and a reference (`docs/achievements.md`) generated from the
    catalogue by `desktop/tools/gen-achievement-docs.py` — which refuses on a
    half-described entry rather than emitting a document with holes.
- **📚 Lending.** Record a book going to somebody, or coming from somebody,
  with a name, a date and a note — from the card's right-click menu or the
  book's own page. A book that is out wears its holder's name on its card. The
  Lending tab lists what is out, what is borrowed and, behind a toggle,
  everything returned, longest-out first: with no due dates, age is the only
  signal for "this one has probably been forgotten" (#67).
  - One book cannot be in two places. Enforced by a partial unique index in
    the database rather than a check in C++, so two windows cannot both slip
    between a read and a write.
  - Not a fifth status. A lent book is still read, or still being read, and
    a status would have made every filter and statistic decide what lending
    meant.
  - Local, like achievements, but for the opposite reason: a loan is primary
    data that exists nowhere else. The ZIP backup is what makes that safe.
- **The application says why it did not open.** A missing PostgreSQL driver,
  or a database that does not answer, now puts up a dialog naming the cause
  and the one command that fixes it, in Polish or English by system locale.
  Both used to log a line to the console and exit — from the Dock, the same
  as not opening at all (#68).
- `desktop/tools/build-qpsql-driver.sh` builds the Qt PostgreSQL driver in one
  command, against whatever `qtbase` Homebrew has installed (#68).

### Fixed

- **🔴 The desktop stopped opening after every Homebrew Qt upgrade.** Homebrew
  ships no PostgreSQL driver for Qt, so it is built by hand — and it was
  stored in Qt's own plugin tree inside the Cellar, which every `brew upgrade`
  of `qtbase` deletes. A version bump does it, and so does a bare revision bump
  (`6.11.2` → `6.11.2_1`) with no Qt change at all: three dead launches in one
  month. The driver now lives in the application's own data directory, which
  nothing else touches. It links through `/opt/homebrew/opt/*` symlinks, and a
  plugin built against Qt 6.N loads under any later 6.x, so one build lasts
  until Qt 7 (#68).
- **🔴 The desktop asked for the server password after a day away.** Not the
  tokens: macOS wanted to ask whether this build may read the stored session,
  and the application refused the question on the user's behalf, which failed
  the read and demanded the password. The panel is allowed through — one
  "Always Allow" settles it — every Keychain call runs on one serialised
  worker, never the main thread, and the bundle is re-signed ad-hoc after each
  build so there is an identity for the grant to attach to. Three token faults
  found alongside, each able to end a session on its own: a refresh that
  failed because the server was *unreachable* signed the user out; a rejected
  token stayed in the Keychain and was replayed at every launch; and launch
  fired two exchanges in the same second with the same expired token. Tokens
  now refresh before they expire, read from the JWT's own `exp`, and a
  rotation in flight collects further requests rather than starting a second
  one (#66).
- **🔴 Server: a rotation whose reply was lost was read as theft.** Refresh
  tokens are single-use and a replay revokes every session — right, except
  when the response carrying the new pair never arrived, which the desktop
  hits at shutdown on a six-second deadline. `refresh_tokens.replaced_by` now
  tells the two apart: a revoked token whose successor was never presented,
  within sixty seconds, gets a fresh pair; one whose successor has been used
  is a replay and everything goes. **Needs a migration** (`npm run
  migrate:up`) (#66).
- **🔴 Server: correcting a reading session's date wedged sync forever.** The
  push matched on (book, day, source), but `uuid` carries its own unique
  constraint and a statement can name only one target. A moved session hit
  the uuid key, the transaction aborted, and the client resent the same batch
  every two minutes — twenty minutes of it in one log. A row already known by
  its uuid is now moved rather than inserted, its pages folded into whichever
  day it lands on, so nothing is counted twice and the vacated day keeps
  nothing (#65).
- The notification's accent rail had square corners standing proud of the
  panel's curve. A narrow `Rectangle` cannot round past half its own width,
  whatever radius it is given; the accent is now a full-size plate with the
  surface inset on top, one shape whose curves cannot disagree (#67).

### Changed

- Build paths use `/opt/homebrew/opt/*` rather than versioned Cellar
  directories, so a Qt bump needs no edit to the build command.
  `docs/INSTALL-DESKTOP.md` §3 is one command now, and §4 no longer asks for
  the Qt version.
- `docs/ARCHITECTURE.md` describes the two desktop-only tables and why neither
  crosses the wire.
- The macOS bundle reports the real version. `project()` had said 1.0 since
  the first commit, so Finder's Get Info showed 1.0 for every release; it now
  follows the project version, as the About dialog always did.

### Housekeeping

- `.claude/worktrees/` is ignored (#69).

---

## v1.6.0 — 2026-08-12

Backups you can configure with a command, and the iOS refresh that was written
but never reached `main`.

### Added

- **Server backups are configurable without editing systemd.**
  `server/scripts/backup-config.sh` reports the schedule, the retention and what
  is on disk, and changes any of it in one command: `set-interval`, `set-keep`,
  `set-keep-days`, `at_now`, `prune`, `list`. Also available as `npm run
  backup:status`, `backup:now` and friends.
- **`at_now`** takes a backup immediately and **waits for the verdict** —
  printing the service's result, the tail of its output, the archive it wrote
  and how many are now kept. A command that returns instantly and leaves you to
  read a journal is not an answer to "back up now"; the question being asked is
  whether it worked.
- **Retention by count.** `KEEP_COUNT` (default 14) is now the primary rule:
  when a new backup is written, the oldest beyond that number is deleted
  together with its cover archive. The old age-based rule survives as an
  optional second one, off by default — "30 days" of hourly backups is 720
  archives, which is not what anyone picturing a month of backups means.
- Eleven tests covering retention, run against the real script and a real
  directory. It is the one part of the system whose job is to delete files.

### Changed

- Backup settings live in `/etc/bookworm/backup.env`, separate from the secrets
  in `api.env`. The installer writes it only when absent, so re-running the
  installer never resets an operator's choices, and `set-interval` writes a
  systemd drop-in rather than editing the unit, for the same reason.
- `RUNBOOK.md` section 9 rewritten around the new commands.
- `at_now` prints only the output of the run it just started. It had been
  showing the last twelve journal lines of the unit, so an earlier backup came
  along for the ride and a single command appeared to have run twice — a
  misleading answer to "did it work?" is worse than none.

### Recovered

- **iOS: the list re-reads the server every minute** while the app is on screen.
  The commit existed and was tested, and reached its branch after that branch
  had already been squashed into `dev` — so it shipped in no release. The phone
  had no periodic refresh at all in v1.5.0: it asked at launch, on foreground
  and on a pull, and otherwise showed what it had.

---

## v1.5.0 — 2026-08-12

The release where the library stopped living on one machine. An iPhone app, and
the synchronisation fixes that were needed to make a second device tell the
truth.

### Added

- **📱 iPhone app** (`ios/`) — one screen, one job: move the page count on the
  books you are reading. SwiftUI, no third-party packages, free personal signing
  (#48).
  - A page change is a **proposal until you confirm it**, so brushing the slider
    while scrolling the list cannot rewrite your reading history (#52).
  - The slider's fine adjustment: drag away from the track and the rate drops to
    a quarter, then a tenth. `−`/`+` move a single page.
  - Starred books are pinned to the top with a gold edge, ordered by how close
    to finished they are; a collapsed "to read" section sits at the bottom and
    is fetched only when opened.
  - Works offline: writes are persisted to a queue **before** they are
    attempted, coalesced per book, and flushed on launch, on foreground and on a
    refresh.
  - The list re-reads the server every minute while the app is on screen (#53).
  - "Stay signed in on this phone" survives the seven-day provisioning expiry
    that a free Apple ID imposes.
- **⚙️ Desktop: a synchronise button** in the Library header, its icon turning
  while an exchange runs (#56).
- **📚 Documentation** — `docs/ARCHITECTURE.md` for the whole system, and two
  installation guides: desktop-only and the full environment (#57).

### Fixed

- **🔴 Nothing edited on the Mac ever reached the server.** The push selects
  rows by `client_updated_at`, and no local write moved it — a trigger moved
  only `updated_at`. New books synced; edited ones never did, silently. Forty-
  seven of them on the author's machine. Local writes now stamp the clock, and a
  one-off repair releases what was stranded (#54).
- **🔴 The same fault on the server, in the other direction.** REST writes moved
  only the server clock, so a change made through the API *was* sent to other
  clients and then discarded by their merge rule as too old — with a `200` and
  no error anywhere. This affected `POST /books/:id/progress` too, which would
  have made the iPhone app's whole purpose fail quietly (#49).
- **Desktop: pulled rows were invisible until the app restarted.**
  `remoteChangesApplied` had never been connected to anything; the data was in
  the database and the window was showing a list built before the exchange
  finished (#51).
- **Desktop: nothing exchanged between launch and shutdown.** Now every two
  minutes, when the window comes forward, and three seconds after an edit (#51,
  #56).
- **iOS: a stuck queued write masked the server's value for that book forever.**
  A refresh now pushes before it pulls, and a queued write is dropped once the
  server is seen to already hold it (#53).
- **iOS: a pull-to-refresh could be answered from the URL cache**, so the
  request never left the phone and yesterday's page count was presented as
  fresh. Covers keep their cache; the library does not (#52).

### Changed

- `client_updated_at` is now written by every local write on both the desktop
  and the server, and never by either side's sync-apply path. The rule is
  documented in `docs/API.md` and `docs/ARCHITECTURE.md`.
- The desktop's version constant was three releases behind the tags; it now
  tracks them.

### Housekeeping

- Removed 2318 SwiftPM build artefacts committed by mistake, and taught
  `.gitignore` about `.build/` (#50).
- CI: a path-filtered iOS workflow — `swift test` for the logic package, an
  unsigned simulator build for the app.

---

## Earlier releases

| Version | |
| --- | --- |
| v1.4.x | The iOS brief, and the decision to distribute with free personal signing |
| v1.3.2 | Two-way sync in the desktop app, covers included, verified against the real library |
| v1.3.x | The server: Fastify API, PostgreSQL, deployed to a VPS behind Caddy |
| v1.2.x | Backup and restore, reading sessions, statistics |

See [Releases](https://github.com/SQTX/BookWorm/releases) for the detail.
