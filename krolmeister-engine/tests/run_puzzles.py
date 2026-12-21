# Part of the Krolmeister Project (2019-2026).

"""Run krolrun test scripts on a connected Android device or emulator and report which pass.

    python run_puzzles.py <package name on the device> <folder of scripts> [more folders...] [--only TEXT] [--jobs N]
    python run_puzzles.py --wasm <package name> <folder of scripts> ...

With --wasm the scripts run on this computer instead, with the WebAssembly build of krolrun
under Node (build-dirs/web/dist-tests/krolrun.js, made by tools/build_test_tools.py web; DD-019). The package is
then looked for in the packages folder (tools/workspace.py), by name, or given by its path. No device is needed or touched.

--only runs just the scripts whose names contain TEXT (for example one mechanic),
which takes a minute or two. The whole set takes several minutes even with
several running at once, and is best started in the background.

The package is looked for in the device's Download folder, by file name
without the extension. krolrun must be in /data/local/tmp (it is pushed
fresh from the latest build each run).
A script passes if krolrun exits with 0: every "expect" line held and nothing
failed to load.
"""

import glob
import os
import subprocess
import sys

import local_tools

HERE = os.path.dirname(os.path.abspath(__file__))
DEVICE_DIR = "/data/local/tmp"


def adb(*args, check=True):
    exe = os.path.join(os.environ.get("LOCALAPPDATA", ""), "Android", "Sdk", "platform-tools", "adb.exe")
    if not os.path.isfile(exe):
        exe = "adb"
    env = dict(os.environ, MSYS_NO_PATHCONV="1")
    result = subprocess.run([exe] + list(args), capture_output=True, text=True, env=env)
    if check and result.returncode != 0:
        sys.exit("adb %s failed: %s" % (" ".join(args), (result.stderr or result.stdout or "no output").strip()))
    return result


def latest_krolrun():
    pattern = os.path.join(local_tools.workspace.BUILD_DIRS, "android", "app", "intermediates", "cxx", "Debug", "*", "obj", "x86_64", "krolrun")
    found = sorted(glob.glob(pattern), key=os.path.getmtime)
    if not found:
        sys.exit("krolrun has not been built for the emulator; run gradlew :app:externalNativeBuildDebug -PkrolKeepVersion=1 -PkrolTestTools=true first")
    return found[-1]


def run_one(index, path, package):
    """Runs one script on the device. Each worker has its own script file and picture folder there."""
    name = os.path.splitext(os.path.basename(path))[0]
    remote, out = "%s/script%d.txt" % (DEVICE_DIR, index), "out%d" % index if index else "out"
    adb("push", path, remote)
    result = adb("shell", "cd %s && mkdir -p %s && LD_LIBRARY_PATH=%s ./krolrun %s %s %s; echo EXIT=$?"
                 % (DEVICE_DIR, out, DEVICE_DIR, package, out, os.path.basename(remote)), check=False)
    output = result.stdout
    ok = "EXIT=0" in output and "FAILED" not in output
    problems = [line.strip() for line in output.splitlines()
                if "FAILED" in line or "error:" in line or "could not be read" in line or "not run yet" in line]
    return name, ok, problems


def run_one_wasm(index, path, package):
    """Runs one script with the WebAssembly krolrun under Node. Each worker has its own picture folder."""
    name = os.path.splitext(os.path.basename(path))[0]
    out = os.path.join(local_tools.workspace.BUILD_DIRS, "web", "build", "test-out%d" % index)
    os.makedirs(out, exist_ok=True)
    result = subprocess.run(local_tools.command("krolrun") + [package, out, path],
                            capture_output=True, text=True, errors="replace")
    output = (result.stdout or "") + (result.stderr or "")
    ok = result.returncode == 0 and "FAILED" not in output
    problems = [line.strip() for line in output.splitlines()
                if "FAILED" in line or "error:" in line or "could not be read" in line or "not run yet" in line
                or "Aborted" in line or "RuntimeError" in line]
    return name, ok, problems


def main():
    import argparse
    import queue
    import threading
    # (--native: on this computer with the Windows build of the tool; it implies --wasm's way of running.)
    native = local_tools.take_native_flag(sys.argv)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("package", help="package name on the device, without the extension")
    parser.add_argument("folders", nargs="+", help="folders of scripts")
    parser.add_argument("--only", action="append", default=[],
                        help="run only scripts whose file name contains this text (repeatable), e.g. --only bul")
    parser.add_argument("--jobs", type=int, default=4, help="scripts to run at the same time (default 4)")
    parser.add_argument("--wasm", action="store_true", help="run on this computer with the WebAssembly build under Node")
    args = parser.parse_args()
    args.wasm = args.wasm or native
    if args.wasm:
        package = local_tools.workspace.package_path(args.package)
        if not os.path.isfile(package):
            sys.exit("no package at " + package)
        if not os.path.isfile(local_tools.tool_path("krolrun")):
            sys.exit("krolrun has not been built (%s)" % local_tools.describe())
        package = local_tools.package(package)  # (the run's own copy: see local_tools)
    else:
        package = "/sdcard/Download/%s.krolpkg" % args.package
    scripts = []
    for folder in args.folders:
        scripts += sorted(glob.glob(os.path.join(folder, "*.txt")))
    if args.only:
        scripts = [p for p in scripts if any(text in os.path.basename(p) for text in args.only)]
    if not scripts:
        sys.exit("no scripts found")
    if not args.wasm:
        adb("push", latest_krolrun(), DEVICE_DIR + "/krolrun")
        adb("shell", "chmod 755 %s/krolrun; mkdir -p %s/out" % (DEVICE_DIR, DEVICE_DIR))
    todo = queue.Queue()
    for path in scripts:
        todo.put(path)
    results, lock = {}, threading.Lock()

    def worker(index):
        while True:
            try:
                path = todo.get_nowait()
            except queue.Empty:
                return
            name, ok, problems = (run_one_wasm if args.wasm else run_one)(index, path, package)
            with lock:
                results[name] = (ok, problems)
                print("%-52s %s" % (name, "pass" if ok else "FAIL"), flush=True)
                if not ok:
                    # Lines that may explain it. "not run yet" is listed because a missing
                    # mechanic in the scene is a common cause, though it also appears in passes.
                    for line in problems[:8]:
                        print("      " + line[:150], flush=True)

    threads = [threading.Thread(target=worker, args=(i,)) for i in range(max(1, min(args.jobs, len(scripts))))]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    failed = sorted(name for name, (ok, _) in results.items() if not ok)
    print("\n%d of %d passed" % (len(scripts) - len(failed), len(scripts)))
    if failed:
        print("failed: " + ", ".join(failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
