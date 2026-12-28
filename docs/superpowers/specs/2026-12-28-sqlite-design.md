# The library in one SQLite file

Approved 2026-12-28.

## Why

BookWorm needs a PostgreSQL server that the user installs and runs, and it connects as `sqtx` by default. In practice nobody else can start it. This is the largest obstacle to releasing it as an ordinary application.

## Goals

- The application starts on a Mac that has never seen PostgreSQL or Homebrew.
- The existing library moves over complete: books, tags, quotes, highlights, notes, challenges, sessions, loans, achievements, covers and pending deletions.
- Every backup made by an earlier version can still be restored.
- Statistics, limits, error messages and synchronisation behave as before.

Not goals: signing and notarisation, an older minimum macOS, replacing Qt Charts, automatic updates. The server, its API and the iPhone application do not change; the server keeps PostgreSQL.

It must never write to the old `wormbook` database. That database stays as it is, so version 1.9 can be used again; changes made in the new version do not go back to it.

## What the user sees

```text
┌ Welcome to BookWorm ───────────────────────────────┐
│ [ Start a new library ]                            │
│ [ Load from a backup… ]                            │
│                                                    │
│ Coming from version 1.9 or earlier? Make a backup  │
│ there first (Settings → Backup), then load it here.│
└────────────────────────────────────────────────────┘
```

- The window appears until one of the two has been completed, also after quitting in the middle. It cannot be dismissed.
- "Load from a backup" shows how many books the archive holds and asks before loading. An archive that cannot be read says why and returns to the choice.
- The file dialog opens in the automatic backup folder when one is set.
- Synchronisation does nothing until the choice is made. A new, empty library then asks the server for everything rather than only for changes since the old library's last exchange.
- Backup and restore in Settings are always available; the "pg_dump not found" messages go.

## Approaches

SQLite was chosen over shipping PostgreSQL inside the application, which needs fewer query changes but means managing a hidden server and its major upgrades.

| Moving the library | Trade-off |
|---|---|
| **Read the backup archive (chosen)** | One mechanism moves the library and restores old backups. Needs no PostgreSQL code. |
| Read PostgreSQL directly | One step less for the user, but `libpq` stays in the application for a single use. |
| A separate script | Least work, but old backups could no longer be restored in the application. |

## The file

- `<AppDataLocation>/library.sqlite`. `BOOKWORM_DB_FILE` names another one. A `BOOKWORM_PROFILE` has its own data directory and therefore its own library.
- `PRAGMA user_version` holds the schema version, starting at 1. Changes to the schema are numbered steps, each in a transaction. A file with a higher number is not opened, and a dialog says to update BookWorm.
- One place creates every table, including loans and achievements.
- Same tables, columns, ids and uuids as today. Length limits become `CHECK (length(…) <= n)`, because SQLite ignores the number in `VARCHAR(n)` and the server still enforces it. Foreign keys are switched on for every connection.
- Dates are `YYYY-MM-DD`. Instants are UTC text with milliseconds, `2026-12-28T15:47:17.571Z`, always in that form, because they are compared as text.
- "Today" always comes from the application as a local date, never from SQL, where it would be the date in UTC.
- Names and titles are sorted in the application by the rules of the interface language. SQLite would put "Łódź" after "Zoo".

## Backup and restore

- An archive holds `library.sqlite` (a consistent copy made with `VACUUM INTO`), `covers/` and `manifest.json`, which gains `"format": 2`. It is checked before it replaces anything at the destination, as today.
- Restore accepts both kinds: `library.sqlite`, and `database.sql` from 1.9 and earlier.
- For the old kind, only the `COPY … FROM stdin` blocks are read. Unknown tables and columns are skipped; missing ones get their defaults. A block that ends early or has the wrong number of values is an error, not a partial import.
- Either way the archive first becomes a complete library file in a temporary directory, upgraded to the current schema. Its contents then replace the live ones in one transaction. A failure at any point leaves the live library as it was. Today a failed load leaves the database empty.
- The safety backup before a restore stays. The first-run choice skips it, having nothing to save.

## Synchronisation

Requests and replies keep their exact form. One defect goes away: a tag with a comma in its name is currently sent as two tags.

## Risks

| Risk | Answer |
|---|---|
| A statistic changes unnoticed | Results from 1.9 on PostgreSQL are recorded for a made-up library, and the new code must reproduce them. |
| Reading after midnight lands on the previous day | "Today" is supplied by the application; tested in another time zone. |
| An open query blocks a backup | Queries are finished before `VACUUM INTO`; tested after ordinary use. |
| The user replaces 1.9 before making a backup | The release notes say so first, and 1.9 can be installed again, since its database is untouched. |
| macOS supplies SQLite, and older systems have older versions | Nothing newer than SQLite 3.43 (macOS 14) is used. |

## Testing

No database server is needed. Tests use temporary files and never touch the user's library, settings, Keychain or server.
