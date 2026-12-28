# Contributing to BookWorm

Thank you for looking. Bug reports, ideas and pull requests are all welcome, in English
or Polish. Code, comments, commits and documentation are in English.

## Reporting a bug

[Open an issue](https://github.com/SQTX/BookWorm/issues/new/choose) and say:

- the version of BookWorm (BookWorm → About) and of macOS, and whether the Mac has Apple
  silicon or an Intel processor;
- what you did, what you expected, and what happened instead. A screenshot helps.

Issues are public. Do not attach your library or a backup: they hold everything you have
read and written.

## Suggesting a change

Open an issue before you write anything larger than a small fix, so that we can agree on
it first. BookWorm stays a private library on one Mac: ideas that need an account or a
shared server are unlikely to fit.

## Working on the code

[INSTALL-DESKTOP.md, section 5](docs/INSTALL-DESKTOP.md#5-building-for-work-on-the-code)
has the build. [ARCHITECTURE.md](docs/ARCHITECTURE.md) explains how the parts fit
together; read [API.md](docs/API.md) before you touch either side of sync.

**Do not try changes on your own library.** Start the application with a profile, which
gets its own library and settings, with sync off:

```bash
BOOKWORM_PROFILE=Test desktop/build/BookWorm.app/Contents/MacOS/BookWorm
```

The tests use temporary files only and never open your library:

```bash
desktop/tests/run-db-tests.sh     # library, queries, backup, sync
desktop/tests/run-cpp-tests.sh    # catalogue client
desktop/tests/run-qml-tests.sh    # interface
```

The server and the iPhone app have their own: see [server/README.md](server/README.md)
and [ios/README.md](ios/README.md).

## Pull requests

- Branch from `dev` and open the pull request into `dev`. `main` moves only at a release.
- One change in each pull request.
- Add a test for a fixed bug or a new rule, and run the tests above.
- Text on the screen goes through `Theme.tr()`, with its Polish translation in
  `desktop/qml/theme/translations.js`. If you do not know Polish, say so in the pull
  request.
- A change of the database is a new step in `desktop/src/database/library.cpp`. Existing
  steps are never edited.
- For a change of the interface, add a screenshot.

By contributing you agree that your work is published under the [MIT licence](LICENSE).
