<p align="center">
   <img src="./docs/img/sqtx_logo_v2.svg" width=200px>
</p>
<h1 align="center">BookWorm — Personal Library Manager</h1>
<p align="center">
  <img src="https://img.shields.io/badge/C++17-00599C?style=for-the-badge&logo=cplusplus&logoColor=white"/>
  <img src="https://img.shields.io/badge/QML-41CD52?style=for-the-badge&logo=qt&logoColor=white"/>
  <img src="https://img.shields.io/badge/Qt_6.10-41CD52?style=for-the-badge&logo=qt&logoColor=white"/>
  <img src="https://img.shields.io/badge/SQLite-003B57?style=for-the-badge&logo=sqlite&logoColor=white"/>
  <img src="https://img.shields.io/badge/CMake-064F8C?style=for-the-badge&logo=cmake&logoColor=white"/>
  <img src="https://img.shields.io/badge/macOS-000000?style=for-the-badge&logo=apple&logoColor=white"/>
</p>

---

## Description

BookWorm tracks a personal library: what you are reading, what you have read,
and what is next. It is a **Qt 6 (C++/QML) macOS application** that keeps
the library in one file on your Mac — and, if you want it, a small server of your
own and an iPhone app that moves the page count from wherever you happen to be
reading.

The desktop application is the product. The other two parts are optional and
exist only so a second device can exist; with sync switched off, BookWorm uses
the network only when you look a book up in an open catalogue.

**Keywords:** *book tracker, reading list, Qt6, QML, SQLite, desktop app, self-hosted sync, iOS*.

## Download

A test version for Macs with Apple silicon or an Intel processor is on the
[releases page](https://github.com/SQTX/BookWorm/releases). It needs no Homebrew, no
Qt and no account. Each release says which macOS it needs, 14.4 at the oldest. Apple has not checked this
version, so macOS blocks it the first time:
[how to open it](docs/INSTALL-DESKTOP.md#opening-a-downloaded-version).

## Build it yourself — pick one

| | **Desktop only** | **Full environment** |
| --- | --- | --- |
| You get | The complete application on one Mac | The same, plus your own server and the iPhone app, syncing both ways |
| Needs | Homebrew and Qt, to build it | The above, plus a VPS (or a local Node) and Xcode |
| Network | Only to look a book up in open catalogues | Your server, over TLS |
| Time | ~15 min | ~1 h |
| Guide | **[INSTALL-DESKTOP.md](docs/INSTALL-DESKTOP.md)** | **[INSTALL-FULL.md](docs/INSTALL-FULL.md)** |

Starting with the desktop and adding the rest later costs nothing — the full
guide begins from exactly that state.

**Coming from version 1.9 or earlier?** Make a backup there before you replace
the application: [Moving from version 1.9](docs/INSTALL-DESKTOP.md#4-moving-from-version-19-or-earlier).

## Documentation

| Document | What is in it |
| --- | --- |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How the three parts fit together, and the eight rules that keep them honest |
| [docs/API.md](docs/API.md) | The HTTP contract, written so a client can be built without reading the server |
| [docs/INSTALL-DESKTOP.md](docs/INSTALL-DESKTOP.md) | Desktop install, moving from version 1.9, backups, and what to do when the library does not open |
| [docs/achievements.md](docs/achievements.md) | Every achievement, its rule and its target — generated from the catalogue, so it cannot drift |
| [docs/INSTALL-FULL.md](docs/INSTALL-FULL.md) | Server, sync and the iPhone app |
| [server/deploy/RUNBOOK.md](server/deploy/RUNBOOK.md) | Provisioning, upgrading and operating the VPS |
| [ios/README.md](ios/README.md) | Building and signing the iPhone app from a clean checkout |

### Features

**Library**

- **Seven views**: Library (card grid), Table (spreadsheet), Statistics, Challenges, Series, Achievements, Lending.
- **Book CRUD** with cover images, ratings, genres, tags, series, ISBN, publisher.
- **Filling a book in** from open catalogues, by ISBN or by title and author: the National Library of Poland, Open Library and e-ISBN. No account or key needed.
- **Item types**: book, article, newspaper, magazine, comic, manga, thesis, workbook, other.
- **Reading progress** with a per-book progress bar, and a priority flag that pins a book to the top.
- **Audiobook mode**: audiobook or audiobook-supported, marked on the card.
- **Rating** 1–6 stars, available once a book is finished.
- **Quotes, highlights, summaries and reviews** per book; Markdown export of all of it.
- **Reading challenges** by books, pages, or pages per day, over a period or between two dates, with the pace it takes and whether you are keeping up.
- **Series** shown by their covers, and put together by marking covers.
- **Statistics**: totals, this year against the last, what the library is made of, how ratings spread, genres, favourite authors, streaks, a pages-per-day chart, weekday distribution, completion projections and an activity heatmap.
- **Reading sessions**, recorded automatically whenever progress moves — this is what the streaks and the heatmap are built from.
- **Achievements**: 39 across ten metrics — library size, books and pages read, series completed, genres, streaks, rereads, ratings, notes. A panel slides in when one is earned; a page lists them all, the locked ones with a progress bar. Earned on this machine, never taken away, never synced — both clients read the same library and reach the same result.
- **Lending**: who has your books, and whose you have. A name, a date and a note; a book that is out is greyed out under a ribbon, and the Lending tab lists everything out, longest first.
- **Undo delete**, **CSV import/export**, **three themes**, **English/Polish** with system detection.

**Backup**

- One ZIP holding a copy of the library, every cover image and a manifest, read back and compared before it is written and produced through a temporary file so a failed run cannot destroy the last good one. Manual, or on an interval, with a reminder when there has been none for two weeks.
- Restore checks the whole archive first, shows the book count on both sides, takes a safety backup of what it is about to replace, and asks you to type `RESTORE`. It replaces everything or nothing.
- Backups made by version 1.9 and earlier can still be restored.

**A standalone application**

- `desktop/tools/package-app.sh` builds a `BookWorm.app` and a DMG with Qt inside, so it needs neither Homebrew nor a database server to run.

**Sync** *(optional)*

- Off by default and silent about it. Point it at your own server in Settings.
- The whole library travels, covers included; images move by content hash, so the same edition is stored once.
- Automatic: at launch, every two minutes, three seconds after an edit, when the window comes forward, and at shutdown. A button in the header does it on demand.
- Neither side can overwrite newer data with older — both apply the same rule to the same timestamp.

**Server** *(optional)*

- One account, yours. No registration endpoint, and nothing multi-tenant to get wrong.
- Installed by a single command on an Ubuntu VPS: systemd, Caddy terminating TLS, PostgreSQL on loopback, backups armed.
- **Backups on a schedule you choose**, with retention by count — `backup-config.sh set-interval 6h`, `set-keep 30`, `at_now`. Each dump is paired with its cover archive and deleted with it, and rotation happens only after a successful run, so a failing job can never remove the last good backup.

**iPhone** *(optional)*

- One screen: the books you are reading, each with a slider.
- A page change is a proposal until you confirm it, so brushing the control while scrolling cannot rewrite your history.
- Works offline — writes are queued on disk before they are attempted and flushed when there is signal.

## Technicalities

| Component | Details |
|---|---|
| **Language** | C++17 + QML |
| **Framework** | Qt 6.10+ (Homebrew) |
| **Qt Modules** | Core, Sql, Qml, Quick, QuickControls2, Charts, ChartsQml, Widgets |
| **Library** | One SQLite file, through the SQLite of macOS |
| **Build system** | CMake 3.21+ |
| **Platform** | macOS. The packaged application: Apple silicon only |
| **Server** *(optional)* | Node 24 + Fastify, PostgreSQL 16, Caddy |
| **iPhone** *(optional)* | Swift 6 + SwiftUI, iOS 17+, no third-party packages |
| **Theme** | Material Dark / Light |

### Architecture

```
User --> QML Signal --> BookController (Q_INVOKABLE) --> DatabaseManager --> library.sqlite
                                                     |
                                       BookModel::setBooks() --> QML bindings --> UI
```

- **Library** — The file itself: where it is, how it is opened, its schema and the version of it.
- **DatabaseManager** — Singleton. The one connection, all CRUD operations.
- **Book** — Plain struct (25 fields), serialization via `toVariantMap()` / `fromVariantMap()`.
- **BookModel** — `QAbstractListModel` with 23 roles, registered as `QML_ELEMENT`.
- **BookController** — QML bridge: filtering, search, CSV import/export, tag/quote/challenge management.
- **StatisticsProvider** — Computes reading stats exposed as QML properties.
- **SyncManager** — Everything network, and nothing at all until sync is configured.
- **BackupManager** — ZIP backup and verified restore, of old archives too.
- **Theme.qml** — Singleton managing colors, fonts, spacing, and translations via `tr()`.

A fuller account of the whole system — including how the desktop and the phone
deliberately talk to the server in different ways — is in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

### Project Structure

The repository is a monorepo. Each top-level directory is one codebase with its
own toolchain, its own tests and its own CI workflow.

```
BookWorm/
├── README.md
├── docs/                             ARCHITECTURE, API, both install guides
├── desktop/                          Qt6 C++/QML application — CMake
│   ├── qml/                          Main window, theme, components
│   ├── src/
│   │   ├── database/                 The library file, all queries
│   │   ├── models/                   Book struct, QAbstractListModel
│   │   ├── controllers/              QML bridge
│   │   ├── statistics/               Stats queries
│   │   ├── sync/                     API client, sync manager, Keychain
│   │   └── backup/                   ZIP backup and restore
│   ├── tests/                        QML and C++ tests
│   └── tools/                        Packaging, and the check of a package
├── server/                           Node + Fastify API — npm
│   ├── src/                          auth, books, collections, covers, sync
│   ├── migrations/                   node-pg-migrate
│   ├── test/                         95 tests against a real PostgreSQL
│   └── deploy/                       install.sh, systemd unit, RUNBOOK
└── ios/                              SwiftUI iPhone app — Xcode
    ├── BookWormProgress/             The app: views, Keychain, covers
    └── BookWormKit/                  Logic + tests, runnable without a simulator
```

## Screenshots

<p align="center">
   <img src="./docs/img/ss_01-library.png" width=700px>
   <br>
   <b>Fig. 1</b> <i>Library view — card grid with status indicators</i>
</p>

<p align="center">
   <img src="./docs/img/ss_02-add_book.png" width=700px>
   <br>
   <b>Fig. 2</b> <i>Add / edit book form</i>
</p>

<p align="center">
   <img src="./docs/img/ss_03-book.png" width=700px>
   <br>
   <b>Fig. 3</b> <i>Book details — quotes, highlights, summary & review</i>
</p>

<p align="center">
   <img src="./docs/img/ss_04-table.png" width=700px>
   <br>
   <b>Fig. 4</b> <i>Table view — spreadsheet layout</i>
</p>

<p align="center">
   <img src="./docs/img/ss_05-stats.png" width=700px>
   <br>
   <b>Fig. 5</b> <i>Statistics — charts & reading analytics</i>
</p>

<p align="center">
   <img src="./docs/img/ss_06-challenges.png" width=700px>
   <br>
   <b>Fig. 6</b> <i>Reading challenges — goals & progress tracking</i>
</p>

## Author

**Jakub SQTX Sitarczyk**

Copyright &copy; 2023–2026 SQTX.

## Licence

The source code is under the [MIT licence](LICENSE). The packaged application also
contains Qt Charts, which is under the GNU General Public License, version 3, so the
application as a whole is distributed [under that licence](desktop/licenses/GPL-3.0-only.txt).

Every download carries the licences of all libraries inside it and the addresses of
their source: in the folder `Licences` of the DMG, and in
`BookWorm.app/Contents/Resources/licenses`. Icons are from
[Font Awesome Free](https://fontawesome.com) (CC BY 4.0), some of them changed. The
achievement artwork was made with OpenAI's image generator.
