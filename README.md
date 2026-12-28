<p align="center">
  <img src="docs/img/bookworm_icon.png" width="128" alt="BookWorm icon">
</p>

<h1 align="center">BookWorm</h1>

<p align="center">
  Your reading, on your Mac: what you are reading, what you have read, and what is next.
</p>

<p align="center">
  <a href="https://github.com/SQTX/BookWorm/releases"><img src="https://img.shields.io/github/v/release/SQTX/BookWorm?include_prereleases&label=release" alt="Newest release"></a>
  <img src="https://img.shields.io/badge/macOS-14.4%2B-black?logo=apple" alt="macOS 14.4 or newer">
  <img src="https://img.shields.io/badge/Qt-6.12-41CD52?logo=qt&logoColor=white" alt="Qt 6.12">
  <a href="#licence"><img src="https://img.shields.io/badge/source-MIT-blue" alt="Source under the MIT licence"></a>
</p>

<p align="center">
  <img src="docs/img/screen-library.png" width="900" alt="The library: book covers grouped into reading and planned, with progress bars">
</p>

BookWorm is a free, open-source book tracker for macOS. The library is one file on
your own disk. There is no account, no advertising and no tracking, and the network is
used only when you look a book up in an open catalogue, or if you set up sync with a
server of your own.

The interface is in English and Polish.

## Download

**[BookWorm 2.1.0 beta 2](https://github.com/SQTX/BookWorm/releases/tag/v2.1.0-beta.2)**
— macOS 14.4 or newer, Apple silicon and Intel.

1. Download the DMG, open it, and drag BookWorm to Applications.
2. Open BookWorm. macOS blocks it the first time, because the application is not
   notarised by Apple.
3. Go to System Settings → Privacy & Security and click **Open Anyway**.
   [More about this step](docs/INSTALL-DESKTOP.md#opening-a-downloaded-version).

This is a test version. It has been tried on one Mac with Apple silicon, and its Intel
half only through Rosetta, so [reports from other Macs](https://github.com/SQTX/BookWorm/issues)
are very welcome. Make a backup now and then: Settings → Backup.

**Coming from version 1.9 or earlier?** Make a backup there *before* you replace it:
[Moving from version 1.9](docs/INSTALL-DESKTOP.md#4-moving-from-version-19-or-earlier).

## What it does

- **Fills a book in for you** by ISBN, or by title and author, from the National Library
  of Poland, Open Library and e-ISBN. The cover comes too, when there is one.
- **Follows your progress.** Say which page you are on; BookWorm keeps the reading days,
  your pace, and the date you will finish at that pace.
- **Keeps what you want to remember**: quotes, highlights, notes, a summary and a review
  for each book, with export to Markdown.
- **Shows your reading in numbers**: this year against the last, genres, authors,
  ratings, streaks and an activity heatmap.
- **Challenges** by books, pages, or pages per day, with the pace they take.
- **Series, tags, priorities**, and 39 **achievements**.
- **Lending**: who has your books, and whose you have.
- **Backup** to one ZIP with the library and every cover, by hand or on a schedule.
  A restore replaces everything or nothing, and saves the current library first.
- **CSV** import and export, three themes, undo for a deleted book.

<table>
  <tr>
    <td width="50%"><img src="docs/img/screen-book.png" alt="The page of one book, with progress and reading history"><br><sub>A book, its progress and history</sub></td>
    <td width="50%"><img src="docs/img/screen-statistics.png" alt="Statistics: totals, two years compared, statuses and ratings"><br><sub>Statistics</sub></td>
  </tr>
  <tr>
    <td><img src="docs/img/screen-challenges.png" alt="Two reading challenges with their progress"><br><sub>Challenges</sub></td>
    <td><img src="docs/img/screen-achievements.png" alt="Achievements, earned and still locked"><br><sub>Achievements</sub></td>
  </tr>
  <tr>
    <td colspan="2" align="center"><img src="docs/img/screen-table.png" width="50%" alt="The library as a sortable table"><br><sub>The library as a table</sub></td>
  </tr>
</table>

<sub>The library in the pictures is an example; its covers were drawn for it.</sub>

## Sync and the iPhone app (optional)

The desktop application is complete on its own. If you want more, this repository also
has a small server that you run yourself, and an iPhone app that moves the page count of
the books you are reading. There is no public server, and the iPhone app is not in the
App Store: you build and sign it with Xcode.

[INSTALL-FULL.md](docs/INSTALL-FULL.md) leads through all of it.

## Build it yourself

On a Mac with Apple silicon, [Homebrew](https://brew.sh) and the Xcode Command Line Tools:

```bash
brew install qt qtcharts qtdeclarative qtshadertools cmake
git clone https://github.com/SQTX/BookWorm.git
cd BookWorm
desktop/tools/package-app.sh
```

This writes a checked `BookWorm.app` and a DMG to `desktop/dist/`. For a build to work on
the code, see [INSTALL-DESKTOP.md](docs/INSTALL-DESKTOP.md#5-building-for-work-on-the-code).

## In the repository

| Folder | What it is | Made with |
| --- | --- | --- |
| [`desktop/`](desktop) | The macOS application | C++17, QML, Qt 6.12, SQLite, CMake |
| [`server/`](server) | The optional sync server | Node 24, Fastify, PostgreSQL 16 |
| [`ios/`](ios) | The optional iPhone app | Swift 6, SwiftUI, iOS 17+ |
| [`docs/`](docs) | Guides and design documents | |

| Document | What is in it |
| --- | --- |
| [INSTALL-DESKTOP.md](docs/INSTALL-DESKTOP.md) | Installing, moving from 1.9, backups, and what to do when something fails |
| [INSTALL-FULL.md](docs/INSTALL-FULL.md) | The server, sync and the iPhone app |
| [ARCHITECTURE.md](docs/ARCHITECTURE.md) | How the parts fit together, and the rules they keep |
| [API.md](docs/API.md) | The HTTP contract of the server |
| [RUNBOOK.md](server/deploy/RUNBOOK.md) | Running the server |
| [achievements.md](docs/achievements.md) | Every achievement and its rule |
| [CHANGELOG.md](CHANGELOG.md) | What changed in each version |

## Contributing

Bug reports, ideas and pull requests are welcome. The most useful thing right now is to
try the beta on your Mac and [say how it went](https://github.com/SQTX/BookWorm/issues).
[CONTRIBUTING.md](CONTRIBUTING.md) says how to report a bug, run the tests and open a
pull request.

## Licence

The source code is under the [MIT licence](LICENSE). The packaged application also
contains Qt Charts, which is under the GNU General Public License, version 3, so the
application as a whole is distributed [under that licence](desktop/licenses/GPL-3.0-only.txt).

Every download carries the licences of all libraries inside it and the addresses of
their source: in the folder `Licences` of the DMG, and in
`BookWorm.app/Contents/Resources/licenses`. Icons are from
[Font Awesome Free](https://fontawesome.com) (CC BY 4.0), some of them changed. The
achievement artwork was made with OpenAI's image generator.

<p align="center">
  <img src="docs/img/sqtx_logo_v2.svg" width="90" alt="SQTX"><br>
  <sub>Made by Jakub SQTX Sitarczyk · Copyright © 2023–2026 SQTX</sub>
</p>
