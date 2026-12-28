# Install — desktop only

The application and its library, on one Mac. **No server, no account, no
database to install.** The library is a single file, and the application makes it
by itself. Nothing is sent anywhere: sync is off by default, and the network is
used only when you ask for a book to be looked up in the open catalogues.

If you want the phone app or a second machine, use
[`INSTALL-FULL.md`](INSTALL-FULL.md) instead — it starts from this same install,
so nothing here is wasted.

**Time:** about fifteen minutes, most of it Homebrew downloading Qt.

**Coming from version 1.9 or earlier?** Read [section 4](#4-moving-from-version-19-or-earlier)
before you replace the application.

---

## Opening a downloaded version

The DMG on the [releases page](https://github.com/SQTX/BookWorm/releases) is ready to
use: sections 1 and 2 are only for building BookWorm yourself.

1. Open the DMG and drag BookWorm to Applications.
2. Open BookWorm. macOS blocks it, because it is not notarised by Apple. Close the
   message without moving the application to the Trash.
3. In System Settings → Privacy & Security, scroll down and click **Open Anyway** next
   to BookWorm, then confirm. This is needed once for each version.

Do this only for a file from the releases page of this repository. Continue with
[section 3](#3-the-first-start). The achievement notification is silent in this
version.

---

## 1. Requirements

- A Mac with Apple silicon and [Homebrew](https://brew.sh). The packaging script of
  section 2 expects Homebrew in `/opt/homebrew`, so it does not work on an Intel Mac.
  There, only the build of section 5 is an option, with `/usr/local` in place of
  `/opt/homebrew`; this has not been tried.
- Xcode Command Line Tools — `xcode-select --install`

```bash
brew install qt qtcharts qtdeclarative qtshadertools cmake
```

`brew install qt` pulls a lot; this is the slow step. It is needed to build the
application, not to use it: the one made in section 2 carries its own Qt.

---

## 2. Build and install

```bash
git clone https://github.com/SQTX/BookWorm.git
cd BookWorm
desktop/tools/package-app.sh
```

One or two minutes. It writes `BookWorm.app` and a DMG to `desktop/dist/`, and only
after checking that nothing in them is loaded from Homebrew. The last check starts the
application, with Homebrew, the network and your own library out of its reach.

To install, open the DMG and drag BookWorm to `/Applications`. When you replace an
older version, make a backup first (section 6) and quit BookWorm; when that version is
1.9 or earlier, follow section 4. Your library and settings live elsewhere and are not
affected. If you use sync, macOS may ask once for Keychain access; choose "Always
Allow". There is no need to connect again.

The bundle is signed with an Apple Development certificate if you have one, and
ad-hoc otherwise. Neither is notarised, so it is for the Mac that built it, not
for handing to others: a development certificate also carries its owner's e-mail address.

`desktop/tools/package-app.sh --public` makes the DMG for the releases page, in
`desktop/dist/public/`. It is signed ad-hoc, carries every licence and a page of
instructions, and is checked for personal data.

It is built with an official Qt, for macOS 14.4 and newer on both processors, because
Homebrew's libraries work only on the kind of Mac and macOS they were installed on. That
Qt is expected in `~/Qt/6.12.1/macos` (or where `BOOKWORM_QT` says). Get it with the
[Qt Online Installer](https://www.qt.io/download-qt-installer): Qt 6.12.1 for macOS, with
Qt Charts, Qt Multimedia, Qt Shader Tools and Qt Image Formats.

The tests can use the same Qt, also as on an Intel Mac, which needs Rosetta:

```bash
BOOKWORM_QT=~/Qt/6.12.1/macos desktop/tests/run-db-tests.sh
BOOKWORM_QT=~/Qt/6.12.1/macos BOOKWORM_ARCH=x86_64 desktop/tests/run-db-tests.sh
```

---

## 3. The first start

BookWorm asks one question:

- **Start a new library** — an empty one.
- **Load from a backup…** — the library in a backup ZIP, made by this version or
  any earlier one. BookWorm says how many books it holds and asks before loading.

The question stays until one of the two has worked, also after quitting. Until
then nothing is synchronised and no automatic backup is made.

A new library is not final: a backup can be loaded later with Settings → Backup →
**Restore from Backup**.

---

## 4. Moving from version 1.9 or earlier

Those versions kept the library on a PostgreSQL server on your Mac. The new one
keeps it in a file and **does not read the old database by itself**. A backup
carries the library over: books, covers, tags, quotes, highlights, notes,
challenges, reading sessions, loans and achievements.

1. **In version 1.9, make a backup**: Settings → Backup → **Back Up Now**. PostgreSQL
   has to be installed and running for this, so do not remove it yet.
2. **Quit BookWorm and keep the old application.** Rename it in `/Applications`, for
   example to `BookWorm 1.9`, or keep its DMG. It is the only program that reads the
   old library.
3. Install the new application (section 2).
4. Start it and choose **Load from a backup…**, then the ZIP from step 1.
5. **Look through your books.** Only when everything is there, remove PostgreSQL and
   the old application, and PostgreSQL only if nothing else on your Mac uses it. Keep
   the ZIP.

### If you replaced 1.9 without a backup

The new version never touches the old database, so the library is still there as long
as nobody has removed it. You need version 1.9 once more, to make the backup:

1. **If you removed PostgreSQL**, install the version you had again and start it. The
   instructions of 1.9 used 16:

   ```bash
   brew install postgresql@16
   brew services start postgresql@16
   ```

   Uninstalling PostgreSQL normally leaves the data behind, in
   `/opt/homebrew/var/postgresql@16`. **Do not delete that folder**: it is your old
   library.
2. **Start 1.9.** If you did not keep it, build it from its tag, in a folder of its own:

   ```bash
   git clone --branch v1.9.0 https://github.com/SQTX/BookWorm.git BookWorm-1.9
   cd BookWorm-1.9
   ```

   Then follow `docs/INSTALL-DESKTOP.md` **in that folder**, not this page. It includes a
   script for the database driver, which 1.9 needs. Three things are different for you:

   - Skip `createdb`: your database exists already.
   - Skip the `git clone` in its section 3, and the `cd` after it. You are already in the
     right folder, and that `git clone` would fetch the newest version instead of 1.9.
   - Stop at `open desktop/build/BookWorm.app`. Type it from the `BookWorm-1.9` folder; the
     build leaves you in `desktop/build`, so go back first with `cd ../..`. There is no
     need to install 1.9.
3. Make the backup there and load it in the new version: at the first question, or, if
   you have already started a new library, with Settings → Backup → **Restore from
   Backup**.

**Books you have already added to a new library are replaced by that restore.** They are
then only in the copy that BookWorm saves in `safety-backups` just before it (section 6),
so add them again afterwards.

If the old data is gone, any backup made earlier with 1.9 or before can still be loaded.

### Good to know

If you use sync, load a backup as well instead of starting a new library and
waiting for the server to fill it: quotes, highlights, challenges, loans and
achievements do not come back that way.

What you change in the new version does not go back to 1.9.

---

## 5. Building for work on the code

The CMake invocation refers to Qt through Homebrew's `/opt/homebrew/opt/*`
symlinks, which always point at the installed version, so there is nothing to
substitute:

```bash
mkdir -p desktop/build && cd desktop/build

cmake .. \
  -DCMAKE_PREFIX_PATH="/opt/homebrew/opt/qtbase;/opt/homebrew/opt/qtdeclarative;/opt/homebrew/opt/qtcharts;/opt/homebrew/opt/qtshadertools;/opt/homebrew/opt/qtmultimedia" \
  -DQt6Qml_DIR="/opt/homebrew/opt/qtdeclarative/lib/cmake/Qt6Qml" \
  -DQt6Quick_DIR="/opt/homebrew/opt/qtdeclarative/lib/cmake/Qt6Quick" \
  -DQt6QuickControls2_DIR="/opt/homebrew/opt/qtdeclarative/lib/cmake/Qt6QuickControls2" \
  -DQt6Charts_DIR="/opt/homebrew/opt/qtcharts/lib/cmake/Qt6Charts" \
  -DQt6ChartsQml_DIR="/opt/homebrew/opt/qtcharts/lib/cmake/Qt6ChartsQml" \
  -DQt6Multimedia_DIR="/opt/homebrew/opt/qtmultimedia/lib/cmake/Qt6Multimedia" \
  -DCMAKE_BUILD_TYPE=Release -Wno-dev

cmake --build . -j$(sysctl -n hw.ncpu)
```

The explicit `*_DIR` variables are not ceremony: Homebrew splits Qt across
packages, and `ChartsQml` in particular is not found from `CMAKE_PREFIX_PATH`
alone on a clean build.

After a code change, only the second command is needed. Reconfigure (the first)
when files are added to `CMakeLists.txt` or Qt modules change.

```bash
open desktop/build/BookWorm.app
```

Or, to see log output in the terminal:

```bash
./desktop/build/BookWorm.app/Contents/MacOS/BookWorm
```

This build loads Qt from Homebrew. Do not put it in `/Applications`: a `brew
upgrade` can stop it from opening.

**It opens your real library.** To try something without touching it, give the run
a profile: its own library, settings and data directory, with sync off.

```bash
BOOKWORM_PROFILE=Test ./desktop/build/BookWorm.app/Contents/MacOS/BookWorm
```

| Variable | Meaning | Default |
| --- | --- | --- |
| `BOOKWORM_PROFILE` | A name for a separate library, settings and data directory | none |
| `BOOKWORM_DB_FILE` | Another library file. Settings and sync stay the usual ones, so use a profile with it | `library.sqlite` in the data directory |

The tests need neither the application nor your library:

```bash
desktop/tests/run-db-tests.sh     # library, backup, sync
desktop/tests/run-cpp-tests.sh    # the open catalogues
desktop/tests/run-qml-tests.sh    # the interface
```

---

## 6. Back it up

Settings → **Backup**. One ZIP with a copy of the library, every cover image and a
manifest. It is read back and compared with the library before it reaches the
folder you chose, and a failed run cannot destroy the previous good backup. You can
also set an interval and have it run at launch. After 14 days without a backup, a
reminder appears above the page. With a longer automatic interval it waits that long.

**Restore from Backup** is in the same place, and reads the backups of every earlier
version. BookWorm checks the whole archive first, shows the book count on both sides,
and makes you type `RESTORE`. It saves a safety backup of the present library, then
replaces it. When any of that fails, the library stays as it was.

**With sync on, a restore does not take you back in time.** The next exchange brings
back what the server knows: a book deleted after the backup was made can disappear
again, and later edits return. Disconnect first, in Settings → Sync → **Disconnect**,
then restore. The library stays as restored for as long as you do not connect again:
the server still has the later state, and brings it with it.

**CSV export is not a backup.** It omits quotes, highlights, summaries, reviews,
challenges, tag colours and reading sessions.

### Where things are

Everything is in `~/Library/Application Support/sqtx/BookWorm`. The Finder hides that
folder; to open it, choose Go → Go to Folder… and paste the path, or run:

```bash
open ~/Library/"Application Support"/sqtx/BookWorm
```

| Name | What it is |
| --- | --- |
| `library.sqlite` | The library |
| `safety-backups` | The backups made before each restore, `before-restore-<date>-<time>.zip` |
| `restored-covers`, `covers`, `catalog-covers` | Covers from a backup, from sync, and from the open catalogues |
| `sync.log` | What sync did, and why it did nothing |

Your own backups are in the folder you chose; Settings → Backup shows the one for
automatic backups.

### Copying the library by hand

Use the ZIP backup. `library.sqlite` does not contain the covers, and a copy made
while BookWorm is running can be damaged. If you still want to copy the file, quit
BookWorm first, and copy every file whose name begins with `library.sqlite`.

---

## 7. When a backup or restore fails, or the library does not open

These messages do **not** by themselves mean that the library is damaged. A full disk
causes them too, and a single cover that cannot be read stops a backup:

- On a backup, at the bottom of the window: "Could not copy the library", "The archive
  failed its check" and others.
- On a restore, in the window "Restore failed": "Could not make a safety backup". A
  restore never replaces a library that it could not save first, so it refuses.
- On a restore or the first start: "Could not read the backup from version 1.9 or
  earlier. Reason: …". This is about the ZIP, and your present library was not touched.
  When the backup is cut short or its data ends early, copy the file again or take
  another backup; with 1.9 still there, make a new one. Any other reason names the table
  and the line in `database.sql`, inside the ZIP, where reading stopped.
- At the start: "The library could not be opened.", with the path and the reason.
  BookWorm then closes.

### First, try this

1. **Free some disk space**, on the disk with your home folder and on the one the backup
   goes to. A backup needs room for a few copies of the library and all covers.
2. If the library opens, choose Settings → Backup → **Back Up Now** and read the message
   at the bottom of the window:

   | Message | What to do |
   | --- | --- |
   | "Backup saved: …" | The library is fine. Try the restore again |
   | "Could not copy the cover …" | This is about the picture, not the library. BookWorm may not read it: make it readable, or choose another cover for the book |
   | "Could not write to …" | Choose another folder for the backup |
   | "Could not copy the library", "The archive failed its check" | With enough free space, the library may be damaged: go on below |
   | Anything else | Free more space and try again |

   If this backup works and only the safety backup fails, BookWorm cannot write to
   `safety-backups` (section 6).
3. If the library does not open, read the reason. Quit any other program that has the
   file open, and start BookWorm again.

### Only if that did not help

Go on only if there is enough free space and the backup still says "Could not copy the
library" or "The archive failed its check", or the library still does not open. An older
backup lacks everything you have changed since it was made.

1. Quit BookWorm.
2. Open the folder from section 6 and move **every file whose name begins with
   `library.sqlite`** somewhere else, together: `library.sqlite`, and
   `library.sqlite-journal`, `library.sqlite-wal` or `library.sqlite-shm` if they are
   there. Do not delete them: they belong together, and may be all there is of your
   latest changes.
3. Start BookWorm. It asks its first question again.
4. Choose **Load from a backup…** and the newest backup from your own folder or from
   `safety-backups`. In the file window, ⇧⌘G lets you paste the path of a hidden
   folder.

**You can go back.** If nothing improves, quit BookWorm, move the new `library.sqlite`
out of the folder, and put all the files you moved back in.

---

## 8. When something else goes wrong

| Symptom | Cause |
| --- | --- |
| "This library was saved by a newer version of BookWorm" | An older application found a newer library and left it alone. Install the newer version |
| The first question appears although you have a library in 1.9 | Expected: section 4 |
| CMake cannot find `Qt6ChartsQml` | `-DQt6ChartsQml_DIR` missing, or a stale build directory |
| An icon is missing in the UI | The SVG is not listed in `qt_add_qml_module(RESOURCES …)`; a file on disk that is not listed there does not exist at runtime |
| Odd behaviour after renaming the project directory | The CMake cache holds absolute paths — delete `desktop/build` entirely and reconfigure |

A truly clean build needs the dotfiles too:

```bash
rm -rf desktop/build
```

`rm -rf desktop/build/*` leaves `.qt` and `.rcc` behind and is not clean.

---

## What you have now

A complete, private library manager, with the library in one file on your Mac. If
you later want it on a second machine or on your phone, continue with
[`INSTALL-FULL.md`](INSTALL-FULL.md) — nothing here has to be undone.
