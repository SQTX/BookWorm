# Filling in a book from open catalogues

Approved 2026-12-27.

## Why

Adding a book means typing everything by hand, so details get left out: in a copy of the library 102 of 105 books have no ISBN and 64 no publisher. Open catalogues already hold this, for Polish editions too.

## Goals

- One field at the top of the book form takes an ISBN, or a title and author, and offers matching editions.
- Choosing one fills in the form. The same field works when editing a book.
- It works without the BookWorm server.

Not goals: filling in the whole library at once, scanning with the phone, showing catalogue descriptions.

It must never overwrite what the user typed, save by itself, or send anything out before Search is clicked.

## What the user sees

```text
┌ Add New Book ───────────────────────────────── ✕ ┐
│ [ ISBN, or title, author            ] [ Search ] │
│ │ Solaris · Stanisław Lem                        │
│ │ Wydawnictwo Literackie · 1994 · 208 pages      │
│ │ Solaris · Stanisław Lem                        │
│ │ Interart · 1995 · 250 pages                    │
│ cover │ Title * / Author * / Type … as today     │
└──────────────────────────────────────────────────┘
```

- **ISBN**: 10 or 13 digits, with or without dashes. A single result fills the form at once; several are listed.
- **Title**: "title, author", the comma separating them. Editions in the user's language come first, newest first. When editing, the field already holds the book's title and author.
- **Filling**: empty fields only. The language a new book starts with counts as empty until it is changed. A line under the field says what was filled and from where, with Undo.
- **Genres**: the catalogue's own genre is shown as a hint, not filled in, because its names ("Powieść polska") do not match the user's.
- **Waiting**: a title search takes 3–8 s, so there is a busy indicator and Cancel.
- **Messages**: a mistyped ISBN, nothing found, no connection, and "some catalogues did not answer" are told apart.

## Catalogues

| Order | Catalogue | Used for |
|---|---|---|
| 1 | National Library of Poland, `data.bn.org.pl` (CC0) | ISBN and title |
| 2 | Open Library | ISBN, title, covers |
| 3 | e-ISBN, `e-isbn.pl` | ISBN, covers |

The next one is asked only when the previous has nothing. None needs a key. Google Books refused requests without one, so it is not used. No terms of use for the e-ISBN interface were found, so it is asked last and only about a single book.

## Covers

A cover is fetched after an edition is chosen and only when the book has none: from Open Library, then e-ISBN. Many Polish books will still have none.

Downloads go to `<AppData>/catalog-covers`, not `covers`. Sync treats every file in `covers` as its own copy from the server and never uploads it, so a cover put there would not reach the phone. A download that is not kept is deleted.

## Approaches

1. **The application asks the catalogues itself.** Chosen: works today and adds no moving parts.
2. Through the BookWorm server. It is down, and the feature would depend on it.
3. A downloaded copy of the national catalogue. Fast and offline, but far too large for one library.

## Constraints

- No schema or sync changes.
- Tests use recorded replies and never reach the network.
- Requests carry only what is in the field, or the ISBN of the chosen edition. No name, address or library data.

## Left to the builder

Component layout, exact wording, and how replies are parsed.
