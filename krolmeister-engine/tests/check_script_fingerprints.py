"""Part of the Krolmeister Project (2019-2026).

The check of compiled scripts against the released games' fingerprints (src/lua/script_check.h): a copy of a Lua
game's package with one compiled script changed (a byte of its debug information, so that it still runs) must be
flagged as holding unrecognized content, refused without the player's go-ahead, and run with it; the engine passes the
changed script over when it is run without the go-ahead. The package itself must open with no flag. The copy leaves
out the package's films and sounds, so it is small; it is made in OUT (changed.krolpkg) and left there.

    python tests/check_script_fingerprints.py OUT [--tools DIST] [--package PACKAGE]

DIST: the test tools (build-dirs/windows/dist-tests by default); PACKAGE: a package's path or its name in the packages
folder (nd01r's by default, the smallest Lua game). Prints PASS or FAIL lines; exits 1 on any failure.
"""
import os
import subprocess
import sys
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools"))
import workspace  # noqa: E402

sys.path.insert(0, os.path.join(workspace.REPO, "krolmeister-extract", "src"))
from krolmeister_extract import ciftree  # noqa: E402

DEFAULT_PACKAGE = "nd01r-secrets-can-kill-remastered.krolpkg"
BOOT_NAMES = ("BOOT", "BOOT_SC", "BRAIN_SC")


def changed_script(body):
    """The compiled script with its main function's last line number (debug information only) changed."""
    size_t = body[8]
    name_length = int.from_bytes(body[12:12 + size_t], "little")
    at = 12 + size_t + name_length + 4  # (past the name and the first line number: the last line number)
    out = bytearray(body)
    out[at] ^= 1
    return bytes(out)


def make_copy(package, out):
    """A copy of the package without its films and sounds and with its start-up script changed; its script's name."""
    copy = os.path.join(out, "changed.krolpkg")
    changed = None
    with zipfile.ZipFile(package) as source, zipfile.ZipFile(copy, "w", zipfile.ZIP_STORED) as target:
        for info in source.infolist():
            if info.filename.startswith(("sound/", "video/")):
                continue
            data = source.read(info.filename)
            if changed is None and info.filename.startswith("ciftree/") and info.filename.lower().endswith(".dat"):
                tree = ciftree.CifTree.parse(data)
                for entry in tree.entries:
                    if entry.name.upper() in BOOT_NAMES and entry.data[:4] == b"\x1bLua" and entry._source and not entry._source[4]:
                        _, offset, size, _, _ = entry._source
                        data = data[:offset] + changed_script(entry.data) + data[offset + size:]
                        changed = entry.name
                        break
            target.writestr(info.filename, data)
    return copy, changed


def contentcheck(tools, package):
    run = subprocess.run([os.path.join(tools, "krollua.exe"), package, "contentcheck"], capture_output=True, text=True,
                         env=dict(os.environ, KROL_SOUND_OFF="1"), timeout=300)
    return run.stdout


def main(argv):
    args, options = [], {}
    rest = iter(argv)
    for a in rest:
        if a.startswith("--"):
            options[a] = next(rest, "")
        else:
            args.append(a)
    if not args:
        raise SystemExit(__doc__)
    out = os.path.abspath(args[0])
    tools = options.get("--tools", workspace.WINDOWS_TEST_TOOLS)
    package = options.get("--package", DEFAULT_PACKAGE)
    if not os.path.exists(package):
        package = os.path.join(workspace.PACKAGES, package)
    os.makedirs(out, exist_ok=True)
    failures = 0

    def expect(what, ok):
        nonlocal failures
        print("%s %s" % ("PASS" if ok else "FAIL", what))
        failures += 0 if ok else 1

    said = contentcheck(tools, package)
    expect("the package as made opens with nothing unrecognized", "unrecognized: 0" in said and "key: none" in said
           and "without the go-ahead: opened, 0 scripts passed over" in said)
    copy, name = make_copy(package, out)
    expect("a start-up script was changed (%s)" % name, name is not None)
    said = contentcheck(tools, copy)
    expect("the changed copy is flagged", "unrecognized: 1" in said and "key: none" not in said)
    expect("it is refused without the go-ahead", "without the go-ahead: refused" in said)
    expect("it runs with the go-ahead, nothing passed over", "with the go-ahead: opened, 0 scripts passed over" in said)
    expect("the engine passes the changed script over without the go-ahead",
           "the engine without the go-ahead: 0 scripts" not in said and "the engine without the go-ahead:" in said)
    if failures:
        print(said)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
