#!/usr/bin/env python3
"""Write the licences of everything a packaged BookWorm.app carries.

    collect-licenses.py path/to/BookWorm.app destination

Each library in the bundle is traced to the installed Homebrew package it was
copied from. The version, the licence and the address of the source are read from
that package, not from `brew info`, which already describes the next version.
Stops at anything it cannot name: a list with a gap is not a list.
"""
import os
import re
import shutil
import sys

OPT = "/opt/homebrew/opt"
REPO = os.path.realpath(os.path.join(os.path.dirname(__file__), "../.."))
TEXTS = os.path.join(REPO, "desktop/licenses")

# Packages that install no licence text of their own.
WITHOUT_TEXT = {"glib": ["LGPL-2.1"]}
QT_TEXTS = ["LGPL-3.0", "GPL-3.0"]


def packages():
    """File or framework name -> package folder."""
    index = {}
    for name in sorted(os.listdir(OPT)):
        keg = os.path.realpath(os.path.join(OPT, name))
        if not os.path.isdir(os.path.join(keg, ".brew")):
            continue
        for part in ("lib", "share/qt/plugins", "share/qt/qml"):
            for root, dirs, files in os.walk(os.path.join(keg, part)):
                for n in files + dirs:
                    if n.endswith((".dylib", ".framework")):
                        # The package "qt" holds only links into the others.
                        real = os.path.realpath(os.path.join(root, n))
                        owner = re.match(r"/opt/homebrew/Cellar/[^/]+/[^/]+", real)
                        if owner:
                            index.setdefault(n, set()).add(owner[0])
    return index


def bundled(app):
    names = set()
    for root, dirs, files in os.walk(os.path.join(app, "Contents")):
        names.update(n for n in dirs if n.endswith(".framework"))
        dirs[:] = [d for d in dirs if not d.endswith(".framework")]
        names.update(n for n in files if n.endswith(".dylib"))
    return sorted(names)


def recipe(keg):
    folder = os.path.join(keg, ".brew")
    path = os.path.join(folder, sorted(os.listdir(folder))[0])
    text = open(path, encoding="utf-8").read()
    url = re.search(r'^\s*url "([^"]+)"', text, re.M)
    licence = re.search(r"^  license (.*?)(?=^\s*$|^  [a-z_]+ )", text, re.M | re.S)
    if not url or not licence:
        sys.exit(f"no source address or licence in {path}")
    # Homebrew's comments say which part a licence is for; on one line they would
    # swallow what follows, and the recipe is copied beside the texts anyway.
    plain = re.sub(r"#[^\n]*", "", licence[1])
    return path, url[1], re.sub(r"\s+", " ", plain).strip().strip('"')


def main(app, dest):
    index = packages()
    kegs, unknown = {}, []
    for name in bundled(app):
        found = index.get(name, set())
        if len(found) != 1:
            unknown.append(f"{name}: {', '.join(sorted(found)) or 'no package has it'}")
        for keg in found:
            kegs.setdefault(keg, []).append(name)
    if unknown:
        sys.exit("cannot tell where these come from:\n  " + "\n  ".join(unknown))
    if not kegs:
        sys.exit("no libraries found in the bundle")

    os.makedirs(dest)
    rows = []
    for keg in sorted(kegs):
        name, version = keg.split("/")[-2:]
        folder = os.path.join(dest, name.replace("@", "-"))
        os.makedirs(folder)
        path, url, licence = recipe(keg)
        shutil.copy(path, folder)
        texts = [n for n in os.listdir(keg)
                 if re.match(r"(licen[cs]e|copying|notice)", n, re.I)
                 and os.path.isfile(os.path.join(keg, n))]
        for n in texts:
            shutil.copy(os.path.join(keg, n), folder)
        shared = QT_TEXTS if name.startswith("qt") else WITHOUT_TEXT.get(name, [])
        if name.startswith("qt"):
            sbom = os.path.join(keg, "share/qt/sbom")
            lists = [n for n in os.listdir(sbom) if n.endswith(".spdx")]
            if not lists:
                sys.exit(f"{name} has no list of its parts")
            for n in lists:
                shutil.copy(os.path.join(sbom, n), folder)
        if not texts and not shared:
            sys.exit(f"{name} has no licence text")
        note = f"\n    Text:    {', '.join(t + '.txt' for t in shared)}" if shared else ""
        rows.append(f"{name} {version}\n    Licence: {licence}{note}\n    Source:  {url}\n")

    for n in sorted(os.listdir(TEXTS)):
        shutil.copy(os.path.join(TEXTS, n), dest)
    shutil.copy(os.path.join(REPO, "LICENSE"), os.path.join(dest, "BookWorm-MIT.txt"))
    with open(os.path.join(dest, "NOTICES.txt"), "w", encoding="utf-8") as f:
        f.write(f"""BookWorm
Copyright (c) 2023-2026 SQTX

BookWorm's own source code is under the MIT licence (BookWorm-MIT.txt). This
application also contains Qt Charts, which is under the GNU General Public
License, version 3. The application as a whole is therefore distributed under
that licence (GPL-3.0.txt). You may use, study, share and change it under its
terms. It comes with ABSOLUTELY NO WARRANTY.

Source code of this version, with the script that builds and packages it:
    https://github.com/SQTX/BookWorm

Icons: Font Awesome Free by Fonticons, Inc. (https://fontawesome.com), under
CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/). Some were changed.
Achievement artwork: made for BookWorm with OpenAI's image generator.

The libraries below were built by Homebrew and are included unchanged, except for
the paths under which they find each other, and their signatures. The folder of
each holds its licence and the Homebrew recipe, which names every patch applied
to the source. Qt's folders also list the third-party code inside Qt.

""")
        f.write("\n".join(rows))
    print(f"{len(rows)} packages")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(f"usage: {sys.argv[0]} path/to/BookWorm.app destination")
    main(os.path.realpath(sys.argv[1]), sys.argv[2])
