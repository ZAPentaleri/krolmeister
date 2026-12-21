"""Part of the Krolmeister Project (2019-2026).

Where the things that are never committed are kept. By default they sit beside the repository folder (krolmeister),
at the top of the workspace that holds it, never inside it. Every tool and test takes these places from here.

    builds/              the clients' numbered builds (builds/<client>/Krolmeister-X.Y.Z-...)
    build-dirs/          build folders and their outputs: windows/{build,dist,build-tests,dist-tests},
                         web/{build,dist,build-tests,dist-tests}, android/{app,krolmeister-emu,cxx,gradle},
                         package/{build,dist}
    packages/            the game packages (.krolpkg), as the packager writes them
    supplements/         the packager's supplement files (.krolsup)
    test-data/           test scripts not committed, and generated tests (test-data/generated)
    krolmeister-data/    the tools' working data: results kept (keep/) and work folders (temp/)

Any of these, and the optional places below, can be named instead in the environment or in a local configuration
file: krolmeister-local.json at the top of the workspace (KROL_LOCAL_CONFIG names another file), a JSON object of the
keys below. It is never committed, and nothing needs it: without it every tool runs on the defaults above. A
relative path in it is taken from the workspace's top. The environment variable wins over the file.

    key              variable               the place
    data             KROL_DATA              the working data
    packages         KROL_PACKAGES          the game packages
    supplements      KROL_SUPPLEMENTS       the packager's supplement files
    test_data        KROL_TEST_DATA         test scripts not committed
    register         KROL_REGISTER          a register of open questions that tools/certify.py's full mode reads
                                            (none by default: certify then runs its public mode)
    load_setups      KROL_LOAD_SETUPS       a folder of scene set-up files (setup-TITLE.txt) tools/load_check.py
                                            uses for a Lua title when none is given (none by default)
    sweep_allowed    KROL_SWEEP_ALLOWED     tests/run_sweep.py's allow-list file (none by default)
    harness_scripts  KROL_HARNESS_SCRIPTS   a folder of step scripts the client harness finds scripts in by name
                                            (none by default)
    run_wrapper      KROL_RUN_WRAPPER       a Python script long builds are run through, as
                                            `python WRAPPER ID LABEL KIND -- COMMAND...` (none by default: run directly)
    workspace_tools  KROL_WORKSPACE_TOOLS   a folder of the machine's own housekeeping tools, used only when named
"""
import json
import os

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WORKSPACE = os.path.dirname(REPO)
LOCAL_CONFIG = os.environ.get("KROL_LOCAL_CONFIG") or os.path.join(WORKSPACE, "krolmeister-local.json")


def _local():
    try:
        with open(LOCAL_CONFIG, encoding="utf-8") as f:
            values = json.load(f)
    except (OSError, ValueError):
        return {}
    return values if isinstance(values, dict) else {}


_LOCAL = _local()


def place(key, variable, default=None):
    """The place named by the environment variable, else by the local configuration's key, else the default (a path
    from the workspace's top, or None for a place that is only there when named)."""
    value = os.environ.get(variable) or _LOCAL.get(key)
    if value:
        return os.path.abspath(os.path.join(WORKSPACE, os.path.expanduser(str(value))))
    return os.path.join(WORKSPACE, default) if default else None


BUILDS = os.path.join(WORKSPACE, "builds")
BUILD_DIRS = os.path.join(WORKSPACE, "build-dirs")
PACKAGES = place("packages", "KROL_PACKAGES", "packages")
SUPPLEMENTS = place("supplements", "KROL_SUPPLEMENTS", "supplements")
TEST_DATA = place("test_data", "KROL_TEST_DATA", "test-data")
DATA = os.path.normcase(os.path.realpath(place("data", "KROL_DATA", "krolmeister-data")))
REGISTER = place("register", "KROL_REGISTER")
LOAD_SETUPS = place("load_setups", "KROL_LOAD_SETUPS")
SWEEP_ALLOWED = place("sweep_allowed", "KROL_SWEEP_ALLOWED")
HARNESS_SCRIPTS = place("harness_scripts", "KROL_HARNESS_SCRIPTS")
RUN_WRAPPER = place("run_wrapper", "KROL_RUN_WRAPPER")
WORKSPACE_TOOLS = place("workspace_tools", "KROL_WORKSPACE_TOOLS")
# The test tools: the Windows build for tests and the WebAssembly one for Node.
WINDOWS_TEST_TOOLS = os.path.join(BUILD_DIRS, "windows", "dist-tests")
WEB_TEST_TOOLS = os.path.join(BUILD_DIRS, "web", "dist-tests")


def package_path(name):
    """A game package by its path, or by its name (with or without .krolpkg) in the packages folder."""
    if os.path.isfile(name):
        return os.path.abspath(name)
    return os.path.join(PACKAGES, name if name.endswith(".krolpkg") else name + ".krolpkg")
