#!/usr/bin/env bash
# Prove that a packaged BookWorm.app stands on its own.
#
#   desktop/tools/check-bundle.sh [--public] path/to/BookWorm.app
#
# Reads the bundle first, and goes no further when anything is wrong with it. Then
# starts it with Homebrew, the user's library and the network out of reach, which
# is what a Mac that never had Homebrew looks like. --public also asks for what a
# bundle for others must have, and must not. The start gets a new library
# and a settings profile made for the purpose, both removed afterwards.
#
# Exits 0 only when every check passes.
set -uo pipefail

PUBLIC=""
[[ "${1:-}" == "--public" ]] && { PUBLIC=1; shift; }
[[ $# -eq 1 && -d "$1/Contents/MacOS" ]] || { echo "usage: $0 [--public] path/to/BookWorm.app" >&2; exit 2; }
APP="$(cd "$1" && pwd -P)" || exit 1
REPO="$(cd "$(dirname "$0")/../.." && pwd -P)" || exit 1
EXE="$APP/Contents/MacOS/BookWorm"

PROFILE=PackageCheck
DATA="$HOME/Library/Application Support/sqtx/BookWorm-$PROFILE"
HOME_REAL="$(cd "$HOME" && pwd -P)" || exit 1   # The sandbox compares real paths.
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

# A check that could not be made has failed: whatever passes here is started below.
if /usr/bin/python3 - "$APP" "$REPO" "$OUT" <<'PY'
import os, stat, subprocess, sys
app, repo, out = sys.argv[1:4]
MAGIC = {b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe"}
files, links, server = [], [], []
def stop(error):   # os.walk would leave out a folder it cannot read.
    sys.exit(str(error))
for root, dirs, names in os.walk(app, onerror=stop):
    for n in dirs + names:
        p = os.path.join(root, n)
        if n.lower().startswith(("libpq", "libqsqlpsql")):
            server.append(os.path.relpath(p, app))
        if os.path.islink(p):
            if not os.path.exists(p) or not os.path.realpath(p).startswith(app + os.sep):
                links.append(os.path.relpath(p, app))
        elif stat.S_ISREG(os.stat(p).st_mode):   # Raises where isfile() would say no.
            with open(p, "rb") as f:
                if f.read(4) in MAGIC:
                    files.append(p)
if not files:
    sys.exit("no executables found in the bundle")

refs, rpaths = {}, {}
for f in files:
    text = subprocess.run(["otool", "-l", f], capture_output=True, text=True, check=True).stdout
    if "Load command" not in text:   # otool also succeeds on a file it cannot make sense of.
        sys.exit("no load commands in " + os.path.relpath(f, app))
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

# The library is one SQLite file. A driver for anything else would bring back the
# libraries of a database server.
sqlite = "libqsqlite.dylib"
folder = os.path.join(app, "Contents/PlugIns/sqldrivers")
present = os.listdir(folder) if os.path.isdir(folder) else []
drivers = [n for n in present if n != sqlite]
if not os.path.isfile(os.path.join(folder, sqlite)):
    drivers.append(sqlite + " is missing")

for name, items in (("outside", outside), ("missing", missing), ("links", links),
                    ("conf", bad_conf), ("server", server), ("drivers", drivers)):
    with open(os.path.join(out, name), "w") as f:
        f.writelines(i + "\n" for i in sorted(items))
PY
then
    report "no library is loaded from Homebrew or the repository" "$OUT/outside"
    report "every library reference resolves inside the bundle"   "$OUT/missing"
    report "no link is broken or leads out of the bundle"         "$OUT/links"
    report "qt.conf points only inside the bundle"                "$OUT/conf"
    report "nothing of PostgreSQL is in the bundle"               "$OUT/server"
    report "SQLite is the only database driver"                   "$OUT/drivers"
else
    fail "the bundle could be read"
fi

if codesign --verify --deep --strict "$APP" > "$OUT/sign" 2>&1; then
    ok "the signature is valid"
else
    fail "the signature is valid"
    head -10 "$OUT/sign" | sed 's/^/        /'
fi

if [[ -n "$PUBLIC" ]]; then
    if /usr/bin/python3 - "$APP" "$HOME_REAL" > "$OUT/public" 2>&1 <<'PY'
import os, plistlib, re, subprocess, sys
app, home = sys.argv[1:3]
with open(os.path.join(app, "Contents/Info.plist"), "rb") as f:
    if not plistlib.load(f).get("LSMinimumSystemVersion"):
        print("Info.plist does not say which macOS is needed")
notices = os.path.join(app, "Contents/Resources/licenses/NOTICES.txt")
if not os.path.isfile(notices):
    print("there are no licences")
for root, dirs, names in os.walk(app):
    for n in names:
        p = os.path.join(root, n)
        with open(p, "rb") as f:
            binary = f.read(4) in (b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe")
        if binary and not os.path.islink(p):
            archs = subprocess.run(["lipo", "-archs", p], capture_output=True, text=True, check=True).stdout
            if not {"arm64", "x86_64"} <= set(archs.split()):
                print("only for " + archs.strip() + ": " + os.path.relpath(p, app))
signature = subprocess.run(["codesign", "-dv", app], capture_output=True, text=True, check=True).stderr
if "Signature=adhoc" not in signature:
    print("signed with a personal certificate")
# How Qt lists a resource: length, hash, name in UTF-16. The name alone is also in the
# QML that would play the sound, whether or not the file is there.
def resource(name):
    return re.compile(re.escape(len(name).to_bytes(2, "big")) + b".{4}"
                      + re.escape(name.encode("utf-16-be")), re.S)
sound, control = resource("achievement-unlocked.mp3"), resource("library_10.png")
personal = re.compile(rb"Apple Development: |" + re.escape(home.encode()) + rb"/")
seen = False
for root, dirs, names in os.walk(app):
    for n in names:
        p = os.path.join(root, n)
        if os.path.islink(p):
            continue
        with open(p, "rb") as f:
            data = f.read()
        seen = seen or bool(control.search(data))
        if sound.search(data):
            print("the achievement sound is in " + os.path.relpath(p, app))
        if personal.search(data):
            print("personal data in " + os.path.relpath(p, app))
if not seen:
    print("the resources could not be searched")
PY
    then
        report "fit to hand to others: licences, both processors, nothing personal" "$OUT/public"
    else
        fail "the bundle could be checked for handing out"
        tail -3 "$OUT/public" | sed 's/^/        /'
    fi
fi

# ── What happens when it starts ──

# Never a bundle that failed above. Version 1.9 and earlier ignore BOOKWORM_DB_FILE
# and open the user's library on the PostgreSQL server instead.
if [[ $FAILED -ne 0 ]]; then
    echo "The application was not started, because its files did not pass."
    exit 1
fi

# The log of an earlier run would pass for this one's.
rm -rf "$DATA" || { fail "the data of an earlier check could be removed"; exit 1; }

# The PostgreSQL address is for such an old bundle, should one ever get this far:
# nothing answers there, and the sandbox lets nothing through anyway.
BOOKWORM_PROFILE=$PROFILE BOOKWORM_DB_FILE="$OUT/library.sqlite" \
BOOKWORM_DB_HOST=127.0.0.1 BOOKWORM_DB_PORT=1 BOOKWORM_DB_NAME=bookworm_must_not_exist \
    sandbox-exec -D LIBRARY="$HOME_REAL/Library/Application Support/sqtx/BookWorm" \
    -p '(version 1)(allow default)
        (deny network*)
        (deny file-read* (subpath "/opt/homebrew") (subpath "/usr/local"))
        (deny file-read* file-write* (subpath (param "LIBRARY")))' \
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
        grep -oE '/(opt/homebrew|usr/local)/.*' "$OUT/maps" > "$OUT/loaded"
        # 1 is "found nothing", anything above is an error.
        if [[ $? -le 1 ]]; then
            report "nothing from Homebrew is in the running process" "$OUT/loaded"
        else
            fail "the running process could be inspected"
        fi
    else
        fail "the running process could be inspected"
    fi
else
    fail "starts without Homebrew, the network or the user's library"
    tail -8 "$OUT/run" | sed 's/^/        /'
fi

exit $FAILED
