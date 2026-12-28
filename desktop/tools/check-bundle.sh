#!/usr/bin/env bash
# Prove that a packaged BookWorm.app stands on its own.
#
#   desktop/tools/check-bundle.sh path/to/BookWorm.app
#
# Reads the bundle first, and goes no further when anything is wrong with it. Then
# starts it with Homebrew, the user's library and the network out of reach, which
# is what a Mac that never had Homebrew looks like. The start gets a new library
# and a settings profile made for the purpose, both removed afterwards.
#
# Exits 0 only when every check passes.
set -uo pipefail

[[ $# -eq 1 && -d "$1/Contents/MacOS" ]] || { echo "usage: $0 path/to/BookWorm.app" >&2; exit 2; }
APP="$(cd "$1" && pwd -P)"
REPO="$(cd "$(dirname "$0")/../.." && pwd -P)"
EXE="$APP/Contents/MacOS/BookWorm"

PROFILE=PackageCheck
DATA="$HOME/Library/Application Support/sqtx/BookWorm-$PROFILE"
HOME_REAL="$(cd "$HOME" && pwd -P)"   # The sandbox compares real paths.
OUT="$(mktemp -d -t bookworm-check)" || exit 1
PID=""

cleanup() {
    if [[ -n "$PID" ]] && kill -0 "$PID" 2>/dev/null; then
        kill -TERM "$PID" 2>/dev/null
        for _ in {1..20}; do kill -0 "$PID" 2>/dev/null || break; sleep 0.25; done
        kill -KILL "$PID" 2>/dev/null
    fi
    [[ -n "$PID" ]] && wait "$PID" 2>/dev/null
    rm -rf "$DATA" "$OUT"
    defaults delete "com.sqtx.BookWorm-$PROFILE" 2>/dev/null
}
trap cleanup EXIT
trap 'exit 130' INT TERM

FAILED=0
ok()   { echo "ok:   $1"; }
fail() { echo "FAIL: $1"; FAILED=1; }
# report <description> <file listing the problems>
report() {
    if [[ ! -f "$2" ]]; then
        fail "$1 (could not be checked)"
    elif [[ -s "$2" ]]; then
        fail "$1"
        head -10 "$2" | sed 's/^/        /'
        local n; n=$(wc -l < "$2")
        (( n > 10 )) && echo "        … and $((n - 10)) more"
    else
        ok "$1"
    fi
}

# ── What the files say ──

if /usr/bin/python3 - "$APP" "$REPO" "$OUT" <<'PY'
import os, subprocess, sys
app, repo, out = sys.argv[1:4]
MAGIC = {b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe"}
files, links = [], []
for root, dirs, names in os.walk(app):
    for n in dirs + names:
        p = os.path.join(root, n)
        if os.path.islink(p):
            if not os.path.exists(p):
                links.append(os.path.relpath(p, app))
        elif os.path.isfile(p):
            with open(p, "rb") as f:
                if f.read(4) in MAGIC:
                    files.append(p)
if not files:
    sys.exit("no executables found in the bundle")

refs, rpaths = {}, {}
for f in files:
    text = subprocess.run(["otool", "-l", f], capture_output=True, text=True, check=True).stdout
    refs[f], rpaths[f], cmd = [], [], ""
    for line in text.splitlines():
        w = line.split()
        if len(w) > 1 and w[0] == "cmd":
            cmd = w[1]
        elif len(w) > 1 and w[0] in ("name", "path"):
            value = line.strip()[5:].rsplit(" (offset", 1)[0]
            if cmd == "LC_RPATH":
                rpaths[f].append(value)
            elif cmd.endswith("_DYLIB"):
                refs[f].append((value, cmd == "LC_ID_DYLIB"))

macos = os.path.join(app, "Contents/MacOS")
main = os.path.join(macos, "BookWorm")
def expand(path, f):
    return (path.replace("@executable_path", macos).replace("@loader_path", os.path.dirname(f)))
outside, missing = set(), set()
for f in files:
    name = os.path.relpath(f, app)
    for value in [v for v, _ in refs[f]] + rpaths[f]:
        if value.startswith(("/opt/homebrew", "/usr/local", repo)):
            outside.add(f"{name} -> {value}")
    for value, own_id in refs[f]:
        if own_id or not value.startswith("@"):
            continue
        if value.startswith("@rpath/"):
            tries = [os.path.join(expand(r, f), value[7:]) for r in rpaths[f] + rpaths.get(main, [])]
        else:
            tries = [expand(value, f)]
        inside = app + os.sep
        if not any(os.path.exists(t) and os.path.realpath(t).startswith(inside) for t in tries):
            missing.add(f"{name} -> {value}")

conf = os.path.join(app, "Contents/Resources/qt.conf")
bad_conf = []
if not os.path.exists(conf):
    bad_conf.append("Contents/Resources/qt.conf is missing")
else:
    for line in open(conf):
        if "=" in line and line.split("=", 1)[1].strip().startswith("/"):
            bad_conf.append(line.strip())
for name, items in (("outside", outside), ("missing", missing), ("links", links), ("conf", bad_conf)):
    with open(os.path.join(out, name), "w") as f:
        f.writelines(i + "\n" for i in sorted(items))
PY
then
    report "no library is loaded from Homebrew or the repository" "$OUT/outside"
    report "every library reference resolves inside the bundle"   "$OUT/missing"
    report "no dangling links"                                    "$OUT/links"
    report "qt.conf points only inside the bundle"                "$OUT/conf"
else
    fail "the bundle could be read"
fi

codesign --verify --deep --strict "$APP" > "$OUT/sign" 2>&1 && : > "$OUT/sign"
report "the signature is valid" "$OUT/sign"

# The library is one SQLite file. A driver for anything else would bring back the
# libraries of a database server.
find "$APP" \( -iname 'libpq*' -o -iname 'libqsqlpsql*' \) | sed "s|^$APP/||" > "$OUT/server"
report "nothing of PostgreSQL is in the bundle" "$OUT/server"
DRIVERS="$APP/Contents/PlugIns/sqldrivers"
{
    [[ -f "$DRIVERS/libqsqlite.dylib" ]] || echo "sqldrivers/libqsqlite.dylib is missing"
    find "$DRIVERS" -mindepth 1 ! -name libqsqlite.dylib 2>/dev/null | sed "s|^$APP/||"
} > "$OUT/drivers"
report "SQLite is the only database driver" "$OUT/drivers"

# ── What happens when it starts ──

# Never a bundle that failed above. Version 1.9 and earlier ignore BOOKWORM_DB_FILE
# and open the user's library on the PostgreSQL server instead.
if [[ $FAILED -ne 0 ]]; then
    echo "The application was not started, because its files did not pass."
    exit 1
fi

rm -rf "$DATA"

# The PostgreSQL address is for such an old bundle, should one ever get this far:
# nothing answers there, and the sandbox lets nothing through anyway.
BOOKWORM_PROFILE=$PROFILE BOOKWORM_DB_FILE="$OUT/library.sqlite" \
BOOKWORM_DB_HOST=127.0.0.1 BOOKWORM_DB_PORT=1 BOOKWORM_DB_NAME=bookworm_must_not_exist \
    sandbox-exec -p "(version 1)(allow default)
        (deny network*)
        (deny file-read* (subpath \"/opt/homebrew\") (subpath \"/usr/local\"))
        (deny file-read* file-write* (subpath \"$HOME_REAL/Library/Application Support/sqtx/BookWorm\"))" \
    "$EXE" > "$OUT/run" 2>&1 &
PID=$!

# The line is written after the window's QML has loaded.
started=""
for _ in {1..120}; do
    grep -q "start: sync is off" "$DATA/sync.log" 2>/dev/null && { started=1; break; }
    kill -0 "$PID" 2>/dev/null || break
    sleep 0.25
done
[[ -n "$started" ]] && sleep 3
if [[ -n "$started" ]] && kill -0 "$PID" 2>/dev/null; then
    ok "starts without Homebrew, the network or the user's library"
    if [[ "$(head -c 15 "$OUT/library.sqlite" 2>/dev/null)" == "SQLite format 3" ]]; then
        ok "a new library was made in the file it was given"
    else
        fail "a new library was made in the file it was given"
    fi
    # Matched from the bundle's name on: vmmap shortens /private/tmp to /tmp.
    if vmmap -w "$PID" > "$OUT/maps" 2>/dev/null \
            && grep -q "/$(basename "$APP")/Contents/Frameworks/" "$OUT/maps"; then
        grep -oE '/(opt/homebrew|usr/local)/.*' "$OUT/maps" | sort -u > "$OUT/loaded"
        report "nothing from Homebrew is in the running process" "$OUT/loaded"
    else
        fail "the running process could be inspected"
    fi
else
    fail "starts without Homebrew, the network or the user's library"
    tail -8 "$OUT/run" | sed 's/^/        /'
fi

exit $FAILED
