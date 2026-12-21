"""Part of the Krolmeister Project (2019-2026).

Builds the build for tests (KROL_TEST_TOOLS): the command-line test tools (krolassets, kroltouch, krolreplies, krolrun, krollua, and
krolneo for NEO games) with the engine's test aids. It is the only build that has them; a client for players (krolmeister-emu/tools/build_clients.py)
never does. No version is raised and nothing in builds/ changes. (KROL_BUILD_DIR and KROL_DIST_DIR,
when set, name the Windows build's folders instead; see krolmeister-emu/platforms/windows/build.cmd.)

    python tools/build_test_tools.py              the Windows build: build-dirs/windows/dist-tests (krolassets.exe,
                                                  kroltouch.exe, krolreplies.exe, krolrun.exe, krollua.exe,
                                                  krolneo.exe, and Krolmeister.exe with the test aids)
    python tools/build_test_tools.py web          the tools for Node, by the Emscripten container:
                                                  build-dirs/web/dist-tests (each tool's .js and .wasm)
    python tools/build_test_tools.py windows web  both

builds/ and build-dirs/ are at the top of the workspace, beside the repository folder (tools/workspace.py). The checks
take their tools from these folders (tools/load_check.py, tools/start_check.py and tools/smoke_floor.py:
build-dirs/windows/dist-tests). The Android app's
build for tests is Gradle's, with -PkrolTestTools=true.
"""
import os
import subprocess
import sys

import workspace

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# (The clients' folder, beside the engine: the Windows and browser builds also build the test tools.)
EMU = os.path.join(os.path.dirname(TOP), "krolmeister-emu")
KINDS = ("windows", "web")


def build_windows():
    folder = os.path.join(EMU, "platforms", "windows")
    subprocess.run(["cmd", "/c", os.path.join(folder, "build.cmd"), "--test-tools"], check=True)
    return os.environ.get("KROL_DIST_DIR") or workspace.WINDOWS_TEST_TOOLS


def build_web():
    env = dict(os.environ, MSYS_NO_PATHCONV="1")
    mount = workspace.WORKSPACE.replace("\\", "/") + ":/work"
    subprocess.run(["docker", "run", "--rm", "-e", "KROL_TEST_TOOLS=1", "-v", mount, "emscripten/emsdk:6.0.12",
                    "bash", "/work/krolmeister/krolmeister-emu/platforms/web/build-in-container.sh"], env=env,
                   check=True)
    return workspace.WEB_TEST_TOOLS


def main(argv):
    asked = argv or ["windows"]
    if any(a not in KINDS for a in asked):
        print(__doc__)
        return 2
    for kind in KINDS:
        if kind in asked:
            print("built %s test tools: %s" % (kind, {"windows": build_windows, "web": build_web}[kind]()))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
