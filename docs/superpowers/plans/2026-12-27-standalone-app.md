# Standalone Application Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a `BookWorm.app` that carries its own Qt and keeps opening after Homebrew upgrades, plus a reminder when backups are overdue.

**Architecture:** A CMake option marks packaged builds, which skip every external plugin path. `package-app.sh` builds, deploys, prunes, signs and wraps; `check-bundle.sh` independently proves the result. The reminder is a pure JS function plus a thin QML strip.

**Tech Stack:** Qt 6.12 (Homebrew), CMake, bash, `macdeployqt`, `codesign`, `hdiutil`, `qmltestrunner`.

**Spec:** `docs/superpowers/specs/2026-12-27-standalone-app-design.md`

## Global Constraints

- Never open, migrate or write the live `wormbook` database, the user's BookWorm settings, Keychain items or server while testing.
- PostgreSQL stays a Homebrew service. No schema or sync changes.
- Development builds behave exactly as today.
- Never write the certificate's name, hash or team to the repository or to script output.
- Nothing is installed to `/Applications` by a script.
- UI text goes through `Theme.tr()` with a Polish entry in `translations.js`.
- Run independent checks in parallel. `check-bundle.sh` should finish in about a minute.
- Do not change version numbers.

## Findings from a trial run (2026-12-27)

`macdeployqt` on a copy of the build exited 0 in 37 s and produced 144 MB. It left no Homebrew library references, and four things to fix:

1. `Resources/qt.conf` had `QmlImports` pointing at `desktop/build`.
2. Plugins nobody uses were copied without their frameworks: virtual keyboard, PDF, Qt Quick 3D scenes, timeline, state machine.
3. Two Homebrew rpaths remained (`dbus`, `jpeg-turbo`).
4. The PostgreSQL driver came from an old copy in Qt's plugin tree, which the next upgrade deletes.

The trial bundle was not launched.

## Review Focus

- **A backup made after launch.** The strip must disappear at once; its timestamp must not be mistaken for one in the future. (Task 3)
- **A longer automatic schedule.** Someone who chose monthly backups should not be nagged at day 14. (Task 3)
- **No matching search results at launch or later.** An empty filtered list is not an empty library, so the strip must not flicker. (Task 4)
- **The driver has not been built.** Packaging must stop and name the script that builds it. (Task 2)
- **An expired certificate.** Packaging must say so and continue with ad-hoc signing. (Task 2)

## Files

| File | Responsibility |
|---|---|
| `desktop/CMakeLists.txt` | `BOOKWORM_PACKAGED` option; new QML files |
| `desktop/src/constants.h` | `PACKAGED`, `appName()` |
| `desktop/src/main.cpp` | Path selection and driver message |
| `desktop/tools/package-app.sh` | Build, deploy, prune, sign, DMG |
| `desktop/tools/check-bundle.sh` | Static and start-up checks on any bundle |
| `desktop/qml/logic/backupreminder.js` | Whether to remind, and days elapsed |
| `desktop/qml/components/BackupReminder.qml` | The strip |
| `desktop/tests/qml/tst_backupreminder.qml` | Tests for the logic |

---

### Task 1: Packaged mode and isolated profiles

**Files:** Modify `desktop/CMakeLists.txt`, `desktop/src/constants.h`, `desktop/src/main.cpp`

**Interfaces — Produces:**
- CMake option `BOOKWORM_PACKAGED` (default `OFF`), compiled in as `BOOKWORM_PACKAGED=1`
- `inline constexpr bool BookWorm::Config::PACKAGED`
- `inline QString BookWorm::Config::appName()`: `BookWorm`, or `BookWorm-<value>` when `BOOKWORM_PROFILE` is set

- [ ] **Step 1:** Add the option and definition, `PACKAGED` and `appName()`.
- [ ] **Step 2:** In `main.cpp`, call `setApplicationName(appName())`. Keep `APP_NAME` for dialog titles. A profile therefore gets its own settings and Application Support directory, where sync is off by default.
- [ ] **Step 3:** Wrap all three external paths in `if constexpr (!PACKAGED)`: the two `addLibraryPath` calls before `QApplication`, the Application Support plugin path, and `addImportPath("/opt/homebrew/share/qt/qml")`.
- [ ] **Step 4:** When `PACKAGED`, the missing-driver dialog reads:
  - PL: `Brak sterownika PostgreSQL w aplikacji. Zainstaluj BookWorm ponownie.`
  - EN: `The PostgreSQL driver is missing from the application. Reinstall BookWorm.`
- [ ] **Step 5: Verify the development build.** Rebuild `desktop/build`, create an empty database `bookworm_dev_check`, and run the executable with `BOOKWORM_PROFILE=DevCheck BOOKWORM_DB_NAME=bookworm_dev_check`.
  Expected: `~/Library/Application Support/sqtx/BookWorm-DevCheck/sync.log` contains `start: sync is off`; the real `sync.log` is unchanged. Send SIGTERM, then drop that database and remove that profile only.
- [ ] **Step 6: Commit** `feat(desktop): add a packaged build mode and isolated profiles`

### Task 2: Package and check the bundle

**Files:** Create `desktop/tools/package-app.sh`, `desktop/tools/check-bundle.sh`; modify `.gitignore` (`desktop/dist/`)

**Interfaces:**
- Consumes: `BOOKWORM_PACKAGED`, `BOOKWORM_PROFILE`
- Produces: `check-bundle.sh <path-to.app>`, exit 0 only if every check passes; `package-app.sh`, writing `desktop/dist/BookWorm.app` and `desktop/dist/BookWorm-<version>.dmg`

- [ ] **Step 1: Write `check-bundle.sh`.** Print one `ok:` or `FAIL:` line per check, and run them all before exiting:
  1. No Mach-O load command or rpath under `/opt/homebrew`, `/usr/local` or the repository.
  2. Every `@rpath`, `@executable_path` and `@loader_path` reference resolves inside the bundle.
  3. No dangling symlinks, and `qt.conf` holds no absolute path.
  4. `codesign --verify --deep --strict` passes.
  5. Start-up: create a uniquely named empty database, then launch with `BOOKWORM_PROFILE=PackageCheck` under `sandbox-exec -p '(version 1)(allow default)(deny file-read* (subpath "/opt/homebrew"))'`. Within 30 s that profile's `sync.log` must contain `start: sync is off`; the process must still be alive 3 s later, and `vmmap` must list nothing from `/opt/homebrew`. Stop only that process, by PID.

  A trap always drops that database and removes the `PackageCheck` settings and directory. Step 5 is what proves the application survives without Homebrew's Qt.
- [ ] **Step 2: See it fail.** Run it on `desktop/build/BookWorm.app`. Expected: non-zero, with `FAIL:` for checks 1 and 5.
- [ ] **Step 3: Write `package-app.sh`** (`set -euo pipefail`), in this order:
  1. Stop if the driver is missing from `~/Library/Application Support/sqtx/BookWorm/plugins/sqldrivers/`, naming `desktop/tools/build-qpsql-driver.sh`.
  2. Release build in `desktop/build/package` with `-DBOOKWORM_PACKAGED=ON` and the CMake paths from `CLAUDE.md`. Keep the directory so later runs are incremental.
  3. Copy the bundle to a temporary staging directory, add the driver from step 1 to `Contents/PlugIns/sqldrivers/`, and run `macdeployqt` with `-qmldir` and `-executable=<driver>`. Always use that driver, not one from Qt's tree.
  4. Remove the unused plugins listed in finding 2, with their QML directories. Do not remove others automatically: an unexpected unresolved reference must fail the check.
  5. Delete Homebrew rpaths. Write `qt.conf` with only relative `Plugins = PlugIns` and `QmlImports = Resources/qml`.
  6. Sign libraries and frameworks first, then the application, with `com.sqtx.bookworm`.
  7. Run `check-bundle.sh`. On failure, leave the existing `desktop/dist` untouched.
  8. Move the application to `desktop/dist` and create a compressed DMG holding it and an `/Applications` link.
- [ ] **Step 4: Choose the signing identity.** Use the first valid `Apple Development` identity, by hash. With none, warn and sign with `-`. If one exists but has expired, the warning says `certificate expired`. `BOOKWORM_SIGN_IDENTITY=-` forces ad-hoc.
- [ ] **Step 5: Run `package-app.sh`.** Expected: every check `ok:` and both files present. macOS may ask the user to allow use of the signing key.
- [ ] **Step 6: Check the failure paths.** With `HOME` pointed at an empty temporary directory, expect a non-zero exit naming the driver script. With `BOOKWORM_SIGN_IDENTITY=-`, expect the ad-hoc warning and passing checks. Simulate the expired case by putting a stub `security` first on `PATH`; expect `certificate expired`.
- [ ] **Step 7: Commit** `feat(desktop): package a standalone application`

### Task 3: Backup reminder logic

**Files:** Create `desktop/qml/logic/backupreminder.js`, `desktop/tests/qml/tst_backupreminder.qml`; modify `desktop/CMakeLists.txt` (`QML_FILES`)

**Interfaces — Produces:** (`.pragma library`)
- `var THRESHOLD_DAYS = 14`
- `daysSince(lastRunIso, nowMs) -> int`: whole days, or `-1` when empty, unreadable or in the future
- `isOverdue(lastRunIso, nowMs, automatic, intervalValue, intervalUnit) -> bool`. The limit is 14 days, or the automatic interval if that is on and longer (`M` = 31 days, `Y` = 366). `-1` is always overdue.

- [ ] **Step 1: Write the failing tests**, with `now = Date.parse("2026-12-27T12:00:00Z")`:

```qml
compare(R.daysSince("", now), -1)
compare(R.daysSince("nonsense", now), -1)
compare(R.daysSince("2027-01-05T12:00:00Z", now), -1)
compare(R.daysSince("2026-12-04T12:00:00Z", now), 23)
verify(R.isOverdue("", now, false, 7, "D"))
verify(!R.isOverdue("2026-12-14T12:00:00Z", now, false, 7, "D"))  // 13 days
verify(R.isOverdue("2026-12-13T12:00:00Z", now, false, 7, "D"))   // 14 days
verify(!R.isOverdue("2026-12-27T12:00:00Z", now, false, 7, "D"))  // just now
verify(!R.isOverdue("2026-12-07T12:00:00Z", now, true, 1, "M"))   // monthly, day 20
verify(R.isOverdue("2026-12-07T12:00:00Z", now, false, 1, "M"))   // automatic off
verify(R.isOverdue("2026-12-07T12:00:00Z", now, true, 7, "D"))    // weekly is failing
```

- [ ] **Step 2: Run them.** `QT_QPA_PLATFORM=offscreen /opt/homebrew/opt/qtdeclarative/bin/qmltestrunner -input desktop/tests/qml`. Expected: FAIL, script not found.
- [ ] **Step 3: Implement** both functions and register the file in `QML_FILES`.
- [ ] **Step 4: Run again.** Expected: 0 failed.
- [ ] **Step 5: Commit** `feat(desktop): decide when a backup is overdue`

### Task 4: Backup reminder strip

**Files:** Create `desktop/qml/components/BackupReminder.qml`; modify `desktop/qml/Main.qml`, `desktop/qml/theme/translations.js`, `desktop/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 3's functions
- Produces: `BackupReminder { property int days; property bool canBackUp; signal backUpRequested(); signal settingsRequested(); signal dismissed() }`

- [ ] **Step 1: Build the strip** from `Panel`, `AppButton` and `IconButton`, with `Theme` tokens. Text is `No backup yet` when `days < 0`, otherwise `No backup for %1 days`. Buttons are `Back Up Now` (disabled unless `canBackUp`) and `Settings`, then a close control.
- [ ] **Step 2: Add translations.** `"No backup for %1 days": "Brak kopii zapasowej od %1 dni"`. The other strings already exist. The count is always at least 14, so one Polish form is enough.
- [ ] **Step 3: Place it in `Main.qml`** above `stackView`, by wrapping the two in a `ColumnLayout` that takes over the StackView's fill settings. Hidden, it takes no space.
- [ ] **Step 4: Wire it up.**
  - `libraryHasBooks` is set once in `Component.onCompleted` from `bookController.model.count > 0`, before any filter can apply.
  - `backupReminderDismissed` starts `false` and is not persisted.
  - Visible when the library has books, the strip is not dismissed, and `isOverdue(...)` is true. Call `Date.now()` inside the binding, so a new `backupLastRun` is compared with the current time.
  - Back up opens `backupSaveDialog`. Settings sets `settingsDialog.currentCategory` to the Backup category and opens it.
  - `canBackUp` is `backupManager.pgDumpPath() !== ""`.
  - `backupTo()` returns a result, so confirm that it is synchronous. If it is, a launch-time automatic backup has finished before the strip is drawn and needs no extra state. If not, hide the strip until `backupFinished`.
- [ ] **Step 5: Check it by hand** against a copy of the library, with `BOOKWORM_PROFILE=ReminderCheck` and `BOOKWORM_DB_NAME=wormbook_scratch`. Set `backupLastRun` in that profile to: empty, today, and 23 days ago. Then try an automatic backup to an unwritable folder. Expected: shown, hidden, shown with `23`, shown. Also check that Back Up Now hides it, dismissing lasts until relaunch, a search with no results does not hide it, and both languages and all three themes read well.
- [ ] **Step 6: Commit** `feat(desktop): remind when the library has no recent backup`

### Task 5: Documentation and acceptance

**Files:** Modify `docs/INSTALL-DESKTOP.md`, `CHANGELOG.md` (`Unreleased`); update `CLAUDE.md` locally, which is gitignored

- [ ] **Step 1: Document** the packaging command, replacing the alias, the one-time Keychain question, `BOOKWORM_PROFILE`, the test command, and that PostgreSQL is still required. Remove the advice to drag the development build to `/Applications`.
- [ ] **Step 2: Run everything.** QML tests and a development build in parallel, then `package-app.sh`. Expected: all pass.
- [ ] **Step 3: Test the packaged application** on the library copy, under its own profile: covers, charts, icons, the achievement chime, and a finished backup ZIP.
- [ ] **Step 4: Commit** `docs: describe the standalone application`
- [ ] **Step 5: Hand over.** Before the user first opens it on the real library, have them make a backup. They then replace the alias in `/Applications` with the application from the DMG and confirm it opens.
