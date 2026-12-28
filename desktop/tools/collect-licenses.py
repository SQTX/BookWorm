#!/usr/bin/env python3
"""Write the licences of everything a public BookWorm.app carries.

    collect-licenses.py path/to/Qt path/to/BookWorm.app destination

Every library in the bundle is looked up in the lists of parts that come with an
official Qt. Those also name the third-party code inside Qt, with its authors and
licences. The texts are in desktop/licenses, from https://spdx.org/licenses.
Stops at anything it cannot name: a list with a gap is not a list.
"""
import os
import re
import shutil
import sys

REPO = os.path.realpath(os.path.join(os.path.dirname(__file__), "../.."))
TEXTS = os.path.join(REPO, "desktop/licenses")
SOURCE = ("https://download.qt.io/official_releases/qt/{0}/{1}/submodules/"
          "{2}-everywhere-src-{1}.tar.xz")

# Parts of Qt that are in the lists but not in the bundle: tools, tests, FFmpeg.
NOT_INCLUDED = ("Bootstrap", "Test", "FFmpeg", "SpatialAudio", "BundledResonanceAudio")


def plain(text):
    return re.sub(r"</?text>", "", text).strip()


def field(block, name):
    m = re.search(rf"^{name}: (<text>.*?</text>|[^\n]*)", block, re.M | re.S)
    return plain(m[1]) if m else ""


def read_lists(qt):
    """Module -> version, the names of its files, its parts, its own licence texts."""
    modules = {}
    folder = os.path.join(qt, "sbom")
    for n in sorted(os.listdir(folder)):
        m = re.fullmatch(r"(qt\w+)-(\d+\.\d+\.\d+)\.spdx", n)
        if not m:
            continue
        with open(os.path.join(folder, n), encoding="utf-8") as f:
            text = f.read()
        files = {os.path.basename(p) for p in re.findall(r"^FileName: (.*)", text, re.M)}
        parts = {}
        for block in re.split(r"\n(?=PackageName: )", text)[1:]:
            name, licence = field(block, "PackageName"), field(block, "PackageLicenseConcluded")
            if name.startswith(NOT_INCLUDED) or "LicenseRef-Qt-Commercial" in licence:
                continue
            if licence in ("", "NOASSERTION", "NONE"):
                continue
            name = re.sub(r"^.*_Attribution_|^Bundled|Private$", "", name).lower()
            entry = (field(block, "PackageVersion"), licence, field(block, "PackageCopyrightText"))
            parts.setdefault((name, entry[2]), entry)
        own = {}
        for block in re.split(r"\n(?=LicenseID: )", text)[1:]:
            own[field(block, "LicenseID")] = field(block, "ExtractedText")
        modules[m[1]] = (m[2], files, parts, own)
    return modules


def bundled(app):
    names = set()
    for root, dirs, files in os.walk(os.path.join(app, "Contents")):
        names.update(d[:-len(".framework")] for d in dirs if d.endswith(".framework"))
        dirs[:] = [d for d in dirs if not d.endswith(".framework")]
        names.update(n for n in files if n.endswith(".dylib"))
    return sorted(names)


def main(qt, app, dest):
    modules = read_lists(qt)
    used, unknown = set(), []
    for name in bundled(app):
        owners = [m for m, (_, files, _, _) in modules.items() if name in files]
        used.update(owners)
        if len(owners) != 1:
            unknown.append(f"{name}: {', '.join(owners) or 'no Qt module has it'}")
    if unknown:
        sys.exit("cannot tell where these come from:\n  " + "\n  ".join(unknown))
    if not used:
        sys.exit("no libraries found in the bundle")

    os.makedirs(dest)
    needed, own, rows = {"GPL-3.0-only", "LGPL-3.0-only"}, {}, []
    for module in sorted(used):
        version, _, parts, texts = modules[module]
        own.update(texts)
        url = SOURCE.format(version.rsplit(".", 1)[0], version, module)
        licence = "GPL-3.0-only" if module == "qtcharts" else "LGPL-3.0-only OR GPL-3.0-only"
        rows.append(f"{module} {version}\n    Copyright (C) The Qt Company Ltd. and other "
                    f"contributors.\n    Licence: {licence}\n    Source:  {url}\n")
        for (name, _), (number, licence, authors) in sorted(parts.items()):
            needed.update(i for i in re.findall(r"[\w.+-]+", licence)
                          if i not in ("AND", "OR", "WITH"))
            number = "" if number == "unknown" else " " + number
            authors = "\n".join("      " + a.strip() for a in authors.splitlines() if a.strip())
            rows.append(f"    contains {name}{number}\n{authors}\n      Licence: {licence}\n")

    missing = []
    for i in sorted(needed):
        path = os.path.join(TEXTS, i + ".txt")
        if os.path.isfile(path):
            shutil.copy(path, dest)
        elif own.get(i):
            with open(os.path.join(dest, i + ".txt"), "w", encoding="utf-8") as f:
                f.write(own[i] + "\n")
        else:
            missing.append(i)
    if missing:
        sys.exit("no text in desktop/licenses for: " + " ".join(missing))

    shutil.copy(os.path.join(REPO, "LICENSE"), os.path.join(dest, "BookWorm-MIT.txt"))
    with open(os.path.join(dest, "NOTICES.txt"), "w", encoding="utf-8") as f:
        f.write("""BookWorm
Copyright (c) 2023-2026 SQTX

BookWorm's own source code is under the MIT licence (BookWorm-MIT.txt). This
application also contains Qt Charts, which is under the GNU General Public
License, version 3. The application as a whole is therefore distributed under
that licence (GPL-3.0-only.txt). You may use, study, share and change it under
its terms. It comes with ABSOLUTELY NO WARRANTY.

Source code of this version, with the script that builds and packages it:
    https://github.com/SQTX/BookWorm

Icons: Font Awesome Free by Fonticons, Inc. (https://fontawesome.com), under
CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/). Some were changed.
Achievement artwork: made for BookWorm with OpenAI's image generator.

The Qt libraries below are The Qt Company's own builds, included unchanged except
for their signatures and the paths under which they find each other. Under each is
the third-party code it contains. The text of every licence is in the file of the
same name.

""")
        f.write("\n".join(rows))
    print(f"{len(used)} modules, {len(rows) - len(used)} parts, {len(needed)} licences")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(f"usage: {sys.argv[0]} path/to/Qt path/to/BookWorm.app destination")
    main(os.path.realpath(sys.argv[1]), os.path.realpath(sys.argv[2]), sys.argv[3])
