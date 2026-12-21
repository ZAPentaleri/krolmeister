# Part of the Krolmeister Project (2019-2026).

"""Which build of the command-line tools (krollua, krolrun, krolassets, kroltouch, krolreplies) the tests run on this computer.

Always the build for tests (KROL_TEST_TOOLS; tools/build_test_tools.py makes it): by default its WebAssembly
tools under Node (build-dirs/web/dist-tests at the top of the workspace). With --native given to a test script, its Windows tools instead
(build-dirs/windows/dist-tests), which run the same tests with the same arguments, natively.

    import local_tools
    # removes --native, if given, before the script reads its arguments
    native = local_tools.take_native_flag(sys.argv)
    subprocess.run(local_tools.command("krollua") + [package, "replay", route])

A run never uses the tools in place. The first time it asks for one, the whole build's tools are copied into a folder
of the run's own, and the run uses those copies to its end. So a run's results all come from one build, and a new
build may replace the tools in dist-tests meanwhile (Windows will not overwrite a program that is running). When the
run ends, it removes exactly the files it copied, each by its full name, and then its own folder if that is empty:
nothing else is touched, nothing is removed by pattern, and no folder is removed with what is in it. A run that is
killed outright leaves its copies behind; the folder's name is printed when the copies are made.

The game package a run plays is used in place by default (package(path) gives the path back): a copy of every
package would fill the disk. The packager replaces a package whole, so a run in place may see a package replaced
meanwhile (build packages before a run, not during). package(path, copy=True), or KROL_COPY_PACKAGE=1 in the
environment, makes the run's own copy; it goes with the tools' copies.

Each run's folder holds a list of what it copied, with the run's process number (COPIES.txt, itself removed last
of the files). So the copies a killed run left can be found: `python local_tools.py --leftovers` lists the folders
of runs no longer running, with each file by name. It only lists: removing another run's files is not a run's to do.
"""

import atexit
import os
import shutil
import sys
import tempfile
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS_DIR = os.path.join(os.path.dirname(HERE), "tools")
if TOOLS_DIR not in sys.path:
    sys.path.append(TOOLS_DIR)
import workspace  # noqa: E402

WEB = workspace.WEB_TEST_TOOLS
WINDOWS = workspace.WINDOWS_TEST_TOOLS
# (KROL_NATIVE_DIR names another folder of native tools, such as a frozen copy of an earlier build, to run the same
# tests on it: for telling a regression from a failure that was already there.)
WINDOWS = os.environ.get("KROL_NATIVE_DIR", WINDOWS)
TOOLS = ("krollua", "krolrun", "krolassets", "kroltouch", "krolreplies")

_native = False
_folder = None   # the run's own folder of copies, once made
_copied = []     # the full path of every file copied there, in the order copied
_packages = {}   # each package asked for, by its own full path: the run's copy of it
_lock = threading.Lock()  # (a script's workers may first ask for a tool at the same moment)
LIST_NAME = "COPIES.txt"
PREFIX = "krol-tools-"


def take_native_flag(argv):
    """Takes --native out of the arguments; afterward command() gives the native tools. Returns whether it was given."""
    global _native
    if "--native" in argv:
        argv.remove("--native")
        _native = True
    return _native


def native():
    return _native


def _files(name):
    """The files that make up one tool of the build in use: its program, or its script and its module."""
    if _native:
        return [name + ".exe"]
    return [name + ".js", name + ".wasm"]


def _copy_tools():
    """Copies the build's tools into a folder of the run's own (once a run); see the note at the top."""
    global _folder
    with _lock:
        if _folder is None:
            _make_copies()


def _make_copies():
    global _folder
    source = WINDOWS if _native else WEB
    _folder = tempfile.mkdtemp(prefix="%s%d-" % (PREFIX, os.getpid()))
    atexit.register(cleanup)
    for name in TOOLS:
        for file in _files(name):
            src = os.path.join(source, file)
            if not os.path.isfile(src):
                # (a tool not built: asking for it later finds no copy, as it would have found none in dist-tests)
                continue
            dst = os.path.join(_folder, file)
            shutil.copy2(src, dst)
            _copied.append(dst)
    _write_list()
    print("tools: copies of %s in %s" % (describe_build(), _folder), file=sys.stderr, flush=True)


def _write_list():
    """Writes the run's list of its copies (see the note at the top), afresh after each copy."""
    with open(os.path.join(_folder, LIST_NAME), "w", encoding="utf-8") as f:
        f.write("pid %d\n" % os.getpid())
        for path in _copied:
            f.write(path + "\n")


def package(path, copy=False):
    """The game package at path, in place; or, with copy=True (or KROL_COPY_PACKAGE=1), the run's own copy of it
    (made the first time it is asked for). A path that is not a file (as a package on a phone, given by the phone's
    own path) is given back as it is."""
    if not os.path.isfile(path) or not (copy or os.environ.get("KROL_COPY_PACKAGE") == "1"):
        return path
    key = os.path.normcase(os.path.abspath(path))
    with _lock:
        if _folder is None:
            _make_copies()
        if key not in _packages:
            dst = os.path.join(_folder, os.path.basename(path))
            shutil.copy2(path, dst)
            _copied.append(dst)
            _packages[key] = dst
            _write_list()
            print("tools: the package copied to %s" % dst, file=sys.stderr, flush=True)
        return _packages[key]


def cleanup():
    """Removes this run's copies: each file it copied, by its full name, then its list, then its folder if that is
    then empty."""
    global _folder
    for path in list(_copied):
        try:
            os.remove(path)
            _copied.remove(path)
        except OSError as ex:
            print("tools: could not remove %s: %s" % (path, ex), file=sys.stderr)
    if _folder is not None and not _copied:
        try:
            os.remove(os.path.join(_folder, LIST_NAME))
        except OSError:
            pass
    if _folder is not None:
        try:
            os.rmdir(_folder)  # (only an empty folder: anything left in it stays, and so does the folder)
            _folder = None
        except OSError as ex:
            print("tools: left %s in place: %s" % (_folder, ex), file=sys.stderr)


def tool_path(name):
    _copy_tools()
    return os.path.join(_folder, _files(name)[0])


def command(name):
    """The start of the command line that runs a tool: its program, or Node and its script."""
    path = tool_path(name)
    return [path] if _native else ["node", path]


def describe_build():
    return "the native Windows build" if _native else "the WebAssembly build under Node"


def describe():
    return describe_build() + ("" if _folder is None else " (copied to %s)" % _folder)


MIN_FREE_GB = 30


def free_space_ok(min_gb=MIN_FREE_GB):
    """The free space in GB, the least of the project's drive and the temporary folder's drive. Compare it with min_gb
    (a long run should not start below it), or call require_free_space() to stop the program with a message."""
    root = os.path.dirname(HERE)
    drives = {os.path.splitdrive(os.path.abspath(p))[0].lower(): p for p in (root, tempfile.gettempdir())}
    return min(shutil.disk_usage(p).free for p in drives.values()) / 1e9


def require_free_space(min_gb=MIN_FREE_GB):
    """Stops the program (sys.exit with a message) if less than min_gb GB is free. Returns the free GB otherwise."""
    free = free_space_ok(min_gb)
    if free < min_gb:
        sys.exit("refusing to start: only %.1f GB free on the disk (a long run needs at least %d GB)." % (free, min_gb))
    return free


def leftovers():
    """The folders of copies left by runs no longer running: (folder, its process number or None, its files)."""
    # (Whether a run's process still runs is told by the machine's own disk tools, when configured (workspace.py:
    # workspace_tools); without them every folder is taken for a running one's, and none is listed.)
    if not workspace.WORKSPACE_TOOLS:
        return []
    if workspace.WORKSPACE_TOOLS not in sys.path:
        sys.path.append(workspace.WORKSPACE_TOOLS)
    try:
        from disk_policy import pid_running
    except ImportError:
        return []
    top = tempfile.gettempdir()
    out = []
    for name in sorted(os.listdir(top)):
        folder = os.path.join(top, name)
        if not name.startswith(PREFIX) or not os.path.isdir(folder):
            continue
        listed = os.path.join(folder, LIST_NAME)
        pid, files = None, []
        if os.path.isfile(listed):
            with open(listed, encoding="utf-8") as f:
                for line in f:
                    line = line.rstrip("\n")
                    if line.startswith("pid "):
                        pid = int(line[4:])
                    elif line:
                        files.append(line)
        else:
            # (A folder without a list: its process number is in its name.)
            try:
                pid = int(name[len(PREFIX):].split("-")[0])
            except ValueError:
                pass
            files = [os.path.join(folder, f) for f in sorted(os.listdir(folder))]
        if pid is not None and pid_running(pid):
            continue
        out.append((folder, pid, [f for f in files if os.path.exists(f)]))
    return out


if __name__ == "__main__":
    if "--leftovers" in sys.argv:
        found = leftovers()
        for folder, pid, files in found:
            size = sum(os.path.getsize(f) for f in files if os.path.isfile(f))
            print("%s  (run %s, no longer running; %d files, %.1f MB)" % (folder, pid, len(files), size / 1e6))
            for f in files:
                print("    " + f)
        if not found:
            print("no copies left by runs no longer running")
