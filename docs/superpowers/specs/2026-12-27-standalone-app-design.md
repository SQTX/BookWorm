# Standalone application — Design

Date: 2026-12-27
Status: Awaiting approval

## Problem

BookWorm runs only as long as Homebrew's Qt stays exactly where the build found
it. The executable, its plugins and its QML modules all load from
`/opt/homebrew`, so `brew upgrade` can stop the application from opening. It did
so three times in October 2026. v1.7.0 moved the PostgreSQL driver out of
Homebrew's reach and explained failures in a dialog; the dependency itself
remains.

`/Applications/BookWorm.app` is a Finder alias, not an application, so there is
no installed copy that a rebuild or a cleaned build directory leaves alone.

Separately, the library currently has no recorded successful backup: automatic
backup is off, and sync is not working.

## Goals

- A `BookWorm.app` that carries Qt, its plugins, its QML modules, the
  PostgreSQL driver and every library those need.
- Upgrading or removing Homebrew's Qt does not affect the installed copy.
- One command builds the application and a DMG.
- That command fails if anything in the bundle still loads from Homebrew.
- A reminder when the library has gone too long without a backup.

## Non-goals

- Bundling or replacing PostgreSQL. It stays a Homebrew service, and backup and
  restore keep using its command-line tools.
- Distribution to other people: no Developer ID, notarisation, Intel build or
  support for older macOS versions.
- Automatic updates, or any change to sync or the database schema.

**Anti-goal:** the live library must not be put at risk. Packaging needs no data
migration, and all testing runs against a copy through `BOOKWORM_DB_NAME`.

## Approaches

- **A. Bundle Qt, keep PostgreSQL outside — chosen by the user.** Removes the
  cause of the failures at the lowest risk. The database service can still fail
  on its own.
- **B. Bundle PostgreSQL as well.** Needs no Homebrew, but the application would
  have to run, upgrade and recover a database server.
- **C. Move to SQLite.** The simplest result to install, but it rewrites the
  queries, backup, restore and sync storage with no desktop tests to catch
  mistakes. A leaves this open.

## Design

### Packaging command

`desktop/tools/package-app.sh`:

1. Makes a Release build in its own directory, leaving `desktop/build` alone.
2. Copies in Qt with `macdeployqt`, and the PostgreSQL driver with `libpq` and
   its dependencies.
3. Signs the bundle, inside out.
4. Runs the checks below.
5. Writes `desktop/dist/BookWorm.app` and `BookWorm-<version>.dmg`.
   `desktop/dist/` is gitignored.

It does not install anything. The user drags the application to `/Applications`,
replacing the alias.

### Start-up paths

`main.cpp` adds Homebrew's plugin and QML directories, plus the driver directory
in Application Support. A packaged copy must use none of the three. The driver
in Application Support links to Homebrew's Qt, so loading it would put two
copies of Qt in one process. Development builds keep today's behaviour.

The missing-driver message tells the user to run a build script. In a packaged
copy it says to reinstall the application instead.

### Signing

The script uses the Apple Development certificate already on this Mac and falls
back to ad-hoc signing with a visible warning. The certificate is looked up at
build time; its name is never written to the repository. A stable identity
should reduce the repeated Keychain prompts. That is an expectation to test, not
a promise. The first launch may still ask once.

### Checks

The script fails unless:

- no file in the bundle refers to `/opt/homebrew`, `/usr/local` or the build
  directory as a library location;
- `codesign --verify --deep --strict` passes;
- the application starts against a scratch database, and its loaded-library list
  contains nothing from Homebrew.

The start-up check uses a separate settings location and has sync disabled, so
it cannot touch the user's settings, Keychain or server.

PostgreSQL tool paths in `backupmanager.cpp` are expected references to
Homebrew and are not library locations.

### Backup reminder

At launch, if the library has books and no backup has succeeded in 14 days, or
ever, a dismissible strip appears above the page:

    No backup for 23 days.      [Back up now]  [Settings]  [x]

- With no backup recorded, it says so instead of giving a number of days.
- "Back up now" opens the existing save dialog. Success hides the strip.
- Dismissing hides it until the next launch.
- It stays hidden while an automatic backup is running, and appears if that
  backup fails.
- It is available in Polish and English.
- It uses the existing `backupLastRun`, which manual and automatic backups both
  already update.

## Done when

- The installed copy opens the library, shows covers, charts and icons, plays
  the achievement chime, and completes a backup.
- It still starts when Homebrew's Qt is unavailable to it.
- The reminder behaves as described for: never, recent, old, and failed.
- `docs/INSTALL-DESKTOP.md`, `CLAUDE.md` and `CHANGELOG.md` describe the result.

## Known risks

- `macdeployqt` may not handle Homebrew's split Qt packages cleanly. This is the
  first thing the plan proves, before any other work.
- Qt Multimedia may bring in Homebrew's large FFmpeg tree for one short sound.
  Prefer the native macOS media plugin if it plays the chime.
- The certificate expires. An expired one must produce a clear message.

## Left to the builder

How a packaged copy recognises itself, how libraries are copied and relinked,
and how the DMG is laid out. The 14-day threshold is a proposal and a single
constant. The next version number is undecided and is not part of this work.
