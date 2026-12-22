"""Part of the Krolmeister Project (2019-2026).

Builds the app's clients under one version number (DD-018). Every build raises the shared number once, in
version.properties, and builds each client named with that number; clients not named keep the build they
have. Then it prints where the latest build of every client is, built now or not.

    python tools/build_clients.py android web windows linux   (a change to the shared core: every client)
    python tools/build_clients.py android         (a change to the Android client only)
    python tools/build_clients.py web             (a change to the browser client only)
    python tools/build_clients.py web web-site    (a change to the browser shell: both browser builds)
    python tools/build_clients.py web-authoring   (the authoring player the NEO editor opens)
    python tools/build_clients.py --links         (only print where the latest of each is)
    python tools/build_clients.py windows --scratch FOLDER   (a trial Windows build at the current version, not
                                                  raised, into FOLDER; builds/ and build-dirs/windows/dist untouched)
    python tools/build_clients.py linux --scratch FOLDER     (the same for the Linux client)
    python tools/build_clients.py android --scratch FOLDER   (a trial Android build, the signed release and the
                                                  debug build, at the current version, not raised, into FOLDER)
    python tools/build_clients.py android --android-debug    (the release and, beside it, the debug build for tests)
    python tools/build_clients.py android-neo --scratch FOLDER --debug-only   (a trial build of the NEO Android app,
                                                  its debug build alone, at the current version, not raised, into
                                                  FOLDER: no release key needed)
    KROL_JOBS=N python tools/build_clients.py ...  (an Android build compiles at most N at once)

builds/ and build-dirs/ are at the top of the workspace, beside the repository folder (krolmeister-engine/tools/
workspace.py): nothing a build makes stays inside the repository.

Which clients a change touches is for whoever made the change to say: the shared core (krolmeister-engine/core/)
touches every client; platforms/android/ the Android client; platforms/web/ the browser client and the web site's
player; platforms/windows/ the Windows client; platforms/linux/ the Linux client; platforms/desktop/ both of those.

Clients:
  android   the Android app, by Gradle in platforms/android: the signed release, builds/android/
            Krolmeister-X.Y.Z-android.apk (signed from the properties file KROL_SIGNING_PROPS names, or the Gradle
            property krolSigningProps, both outside the repository; see docs/client-android.md). The debug
            build, Krolmeister-X.Y.Z-android-debug.apk, is for tests only and made with --android-debug.
  android-neo  the Android app for NEO games alone (the NEO flavor, DD-049: Gradle's -PkrolFlavor=NEO, application id
            net.zoetrophy.krolmeister.neo), as android above: builds/android-neo/Krolmeister-X.Y.Z-android-neo.apk
            (and -android-neo-debug.apk with --android-debug). A game's own Android app is made in this flavor
            (krolmeister-engine/tools/neo_export.py android)
  web       the browser client, by the Emscripten container: builds/web/Krolmeister-X.Y.Z-web.html (the
            one-file page) and builds/web/Krolmeister-X.Y.Z-web/ (the page as separate files, for serving)
  web-site  the player for the project's web site (the browser client's engines, typefaces fetched as a game
            opens, compressed WebAssembly; platforms/web/make_site_player.py), with the NEO player (NEO alone, for the
            NEO editor's Export page) in its folder neo/, by the Emscripten container:
            builds/web-site/Krolmeister-X.Y.Z-web-site/ (a folder, for the site's play/ folder)
  web-authoring
            the authoring player the NEO editor opens (NEO alone, with KROL_AUTHORING: the editor's link to the
            game playing, its inspector, breakpoints, jumps, snapshots and hot reload), by the Emscripten
            container: builds/web-authoring/Krolmeister-X.Y.Z-web-authoring/ (a folder, for serving:
            platforms/web/serve.py --authoring serves the latest). Never a player release.
  windows   the Windows client, by Visual Studio Build Tools (platforms/windows/build.cmd):
            builds/windows/Krolmeister-X.Y.Z-windows.exe, one program needing nothing beside it
  windows-neo  the Windows player for NEO games alone (the NEO flavor, DD-049), as above:
            builds/windows-neo/Krolmeister-X.Y.Z-windows-neo.exe; a game's own Windows program is made from it (the
            NEO editor's Export page, or krolmeister-engine/tools/neo_export.py windows)
  linux     the Linux client, by GCC and CMake (platforms/linux/build.sh), on Windows in WSL (its Ubuntu, or the
            distribution KROL_WSL_DISTRO names; it needs g++, cmake, libx11-dev and libxext-dev): builds/linux/
            Krolmeister-X.Y.Z-linux, one program needing beside it only the X Window System's libraries

Every client for players built (and a trial Windows or Android build) is then checked to hold nothing of the
authoring aids (tools/check_no_authoring.py); an authoring build is checked to hold them. Every NEO build (android-neo,
windows-neo, and web-site's neo/) is checked to hold NEO and nothing of the emulation engines, and web-site's own
player to hold both (tools/check_flavors.py).

To make a minor step (a game fully playable): set minor in version.properties and patch
to -1, so that the next build is X.Y.0.
"""
import os
import re
import shutil
import subprocess
import sys

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(TOP), "krolmeister-engine", "tools"))
import workspace  # noqa: E402

VERSION_FILE = os.path.join(TOP, "version.properties")
BUILDS = workspace.BUILDS
CLIENTS = ("android", "android-neo", "web", "web-site", "web-authoring", "windows", "windows-neo", "linux")
NEO_CLIENTS = ("android-neo", "web-site", "windows-neo")
AUTHORING_CLIENTS = ("web-authoring",)
JAVA_HOME = r"C:\Program Files\Eclipse Adoptium\jdk-21.0.4.7-hotspot"


def read_version():
    values = {}
    with open(VERSION_FILE, encoding="utf-8") as f:
        for line in f:
            m = re.match(r"\s*(major|minor|patch)\s*=\s*(-?\d+)", line)
            if m:
                values[m.group(1)] = int(m.group(2))
    return values["major"], values["minor"], values["patch"]


def write_version(major, minor, patch):
    with open(VERSION_FILE, "w", encoding="utf-8", newline="\n") as f:
        f.write("# The app's version (DD-018): one number for every client. Raised by one for each build, by\n"
                "# tools/build_clients.py (or by a build of the Android app made by itself).\n")
        f.write("major=%d\nminor=%d\npatch=%d\n" % (major, minor, patch))


def clear_read_only(folder):
    """Clears the read-only flag on every folder and file under `folder`. Something on this machine (likely the
    Google Drive mirror, which is kept on purpose as the project's backup) marks folders read-only, and Gradle
    cannot replace a read-only folder."""
    import stat

    def writable(path):
        try:
            st = os.stat(path)
            # (On Windows a folder's read-only flag is a file attribute that its mode does not show.)
            attributes = getattr(st, "st_file_attributes", 0)
            if attributes & stat.FILE_ATTRIBUTE_READONLY:
                import ctypes
                ctypes.windll.kernel32.SetFileAttributesW(path, attributes & ~stat.FILE_ATTRIBUTE_READONLY)
            elif not st.st_mode & stat.S_IWRITE:
                os.chmod(path, st.st_mode | stat.S_IWRITE)
        except OSError:
            pass

    if os.path.isdir(folder):
        writable(folder)
    for here, dirs, files in os.walk(folder):
        for name in dirs + files:
            writable(os.path.join(here, name))


def build_android(version, scratch=None, debug=False, neo=False, release=True):
    """Builds the signed release APK (and with `debug` the debug APK too) into builds/android, or into `scratch`; with
    `neo`, the NEO flavor's into builds/android-neo; without `release`, the debug APK alone."""
    folder = os.path.join(TOP, "platforms", "android")
    client = "android-neo" if neo else "android"
    # (The Android project's own folder and every Android build folder: Gradle replaces folders in all of them.)
    clear_read_only(folder)
    for name in os.listdir(workspace.BUILD_DIRS) if os.path.isdir(workspace.BUILD_DIRS) else []:
        if name.startswith("android"):
            clear_read_only(os.path.join(workspace.BUILD_DIRS, name))
    # (Kotlin's own folder, outside the repository: given as a full path, since the Kotlin compiler reads a relative
    # one from its own working folder; Kotlin does not make the folder itself.)
    kotlin_dir = os.path.join(workspace.DATA, "build-dirs", client, "kotlin")
    os.makedirs(os.path.join(kotlin_dir, "sessions"), exist_ok=True)
    env = dict(os.environ)
    if os.path.isdir(JAVA_HOME):
        env["JAVA_HOME"] = JAVA_HOME
    # (The Android SDK, for a machine with no local.properties in the Android project: its usual place.)
    if not env.get("ANDROID_HOME") and not env.get("ANDROID_SDK_ROOT"):
        sdk = os.path.join(os.environ.get("LOCALAPPDATA", ""), "Android", "Sdk")
        if os.path.isdir(sdk):
            env["ANDROID_HOME"] = sdk
    gradle = os.path.join(folder, "gradlew.bat" if os.name == "nt" else "gradlew")
    tasks = (["assembleRelease"] if release else []) + (["assembleDebug"] if debug or not release else [])
    into = scratch or os.path.join(BUILDS, client)
    extra = (["-PkrolBuildsInto=" + into] if scratch else []) + (["-PkrolFlavor=NEO"] if neo else [])
    # (Gradle's own folders go to the working data's build folder, which no file-syncing mirror watches: a mirrored
    # folder keeps files open while it copies them, and Gradle then cannot clean up its output.)
    gradle_dirs = os.path.join(workspace.DATA, "build-dirs", client)
    os.makedirs(gradle_dirs, exist_ok=True)
    extra.append("-PkrolGameBuildDir=" + gradle_dirs)
    # (At most KROL_JOBS compiles at once when the environment says so, on a machine shared with other work.)
    if os.environ.get("KROL_JOBS", "").isdigit():
        extra.append("-PkrolJobs=" + os.environ["KROL_JOBS"])
    subprocess.run([gradle] + tasks + ["--no-daemon", "-PkrolKeepVersion=1",
                    "-Pkotlin.project.persistent.dir=" + kotlin_dir, "-q"] + extra, cwd=folder, env=env, check=True)
    names = (["Krolmeister-%s-%s.apk" % (version, client)] if release else []) + \
        (["Krolmeister-%s-%s-debug.apk" % (version, client)] if debug or not release else [])
    for name in names:
        if not os.path.isfile(os.path.join(into, name)):
            raise SystemExit("the Android build did not leave " + os.path.join(into, name))
    return ", ".join(os.path.join(into, n) for n in names)


def build_web(version):
    env = dict(os.environ, MSYS_NO_PATHCONV="1")
    mount = workspace.WORKSPACE.replace("\\", "/") + ":/work"
    subprocess.run(["docker", "run", "--rm", "-e", "KROL_VERSION=" + version, "-v", mount, "emscripten/emsdk:6.0.12",
                    "bash", "/work/krolmeister/krolmeister-emu/platforms/web/build-in-container.sh"], env=env,
                   check=True)
    dist = os.path.join(workspace.BUILD_DIRS, "web", "dist")
    os.makedirs(os.path.join(BUILDS, "web"), exist_ok=True)
    one = os.path.join(BUILDS, "web", "Krolmeister-%s-web.html" % version)
    shutil.copyfile(os.path.join(dist, "krolmeister.html"), one)
    served = os.path.join(BUILDS, "web", "Krolmeister-%s-web" % version)
    os.makedirs(served, exist_ok=True)
    for name in ("index.html", "page.js", "saves.js", "worker.js", "krolweb.js", "krolweb.wasm", "krolweb.data"):
        shutil.copyfile(os.path.join(dist, name), os.path.join(served, name))
    return one


def build_web_site(version):
    env = dict(os.environ, MSYS_NO_PATHCONV="1")
    mount = workspace.WORKSPACE.replace("\\", "/") + ":/work"
    subprocess.run(["docker", "run", "--rm", "-e", "KROL_VERSION=" + version, "-e", "KROL_WEB_SITE=1", "-v", mount,
                    "emscripten/emsdk:6.0.12", "bash", "/work/krolmeister/krolmeister-emu/platforms/web/build-in-container.sh"],
                   env=env, check=True)
    dist = os.path.join(workspace.BUILD_DIRS, "web", "dist-site")
    out = os.path.join(BUILDS, "web-site", "Krolmeister-%s-web-site" % version)
    shutil.copytree(dist, out, dirs_exist_ok=True)
    return out


def build_web_authoring(version):
    env = dict(os.environ, MSYS_NO_PATHCONV="1")
    mount = workspace.WORKSPACE.replace("\\", "/") + ":/work"
    subprocess.run(["docker", "run", "--rm", "-e", "KROL_VERSION=" + version, "-e", "KROL_WEB_AUTHORING=1", "-v", mount,
                    "emscripten/emsdk:6.0.12", "bash", "/work/krolmeister/krolmeister-emu/platforms/web/build-in-container.sh"],
                   env=env, check=True)
    dist = os.path.join(workspace.BUILD_DIRS, "web", "dist-authoring")
    out = os.path.join(BUILDS, "web-authoring", "Krolmeister-%s-web-authoring" % version)
    shutil.copytree(dist, out, dirs_exist_ok=True)
    return out


def check_authoring(paths, authoring=False):
    """Whether builds hold the authoring aids as they should (none in a build for players): tools/check_no_authoring.py."""
    if not paths:
        return True
    tool = os.path.join(TOP, "tools", "check_no_authoring.py")
    return subprocess.run([sys.executable, tool] + (["--authoring"] if authoring else []) + list(paths)).returncode == 0


def check_flavors(paths, kind="--neo"):
    """Whether builds hold the engines of their flavor (NEO builds NEO and nothing of the emulation engines; with
    `kind` "--mono", both): tools/check_flavors.py."""
    if not paths:
        return True
    tool = os.path.join(TOP, "tools", "check_flavors.py")
    return subprocess.run([sys.executable, tool, kind] + list(paths)).returncode == 0


def build_windows(version, scratch=None, neo=False):
    """Builds the Windows client into builds/windows (with `neo`, the NEO player into builds/windows-neo); with
    `scratch`, into that folder instead (its build, dist and the named program all under it), leaving
    build-dirs/windows/build and dist alone."""
    folder = os.path.join(TOP, "platforms", "windows")
    env = dict(os.environ)
    dist = os.path.join(workspace.BUILD_DIRS, "windows", "dist-neo" if neo else "dist")
    if neo:
        env["KROL_FLAVOR"] = "NEO"
    if scratch:
        env["KROL_BUILD_DIR"] = os.path.join(scratch, "build")
        dist = env["KROL_DIST_DIR"] = os.path.join(scratch, "dist")
    subprocess.run(["cmd", "/c", os.path.join(folder, "build.cmd"), version], env=env, check=True)
    into = scratch or os.path.join(BUILDS, "windows-neo" if neo else "windows")
    os.makedirs(into, exist_ok=True)
    out = os.path.join(into, "Krolmeister-%s-windows%s.exe" % (version, "-neo" if neo else ""))
    shutil.copyfile(os.path.join(dist, "Krolmeister.exe"), out)
    return out


def build_linux(version, scratch=None):
    """Builds the Linux client into builds/linux; with `scratch`, into that folder instead (its build, dist and the named
    program all under it). On Windows the build runs in WSL; its folders are in the working data's build-dirs/linux,
    which no file-syncing mirror watches."""
    script = os.path.join(TOP, "platforms", "linux", "build.sh")
    # (The working data's own spelling of its path: CMake keeps the build folder's path as it was first given.)
    outside = os.path.join(os.path.realpath(workspace.DATA), "build-dirs", "linux")
    build_dir = os.path.join(scratch, "build") if scratch else os.path.join(outside, "build")
    dist = os.path.join(scratch, "dist") if scratch else os.path.join(outside, "dist")
    if os.name == "nt":
        distro = os.environ.get("KROL_WSL_DISTRO", "Ubuntu")

        def inside(path):
            return subprocess.run(["wsl.exe", "-d", distro, "--", "wslpath", "-a", path.replace("\\", "/")],
                                  capture_output=True, text=True, check=True).stdout.strip()

        command = 'KROL_BUILD_DIR="%s" KROL_DIST_DIR="%s" sh "%s" %s' % (inside(build_dir), inside(dist), inside(script),
                                                                         version)
        subprocess.run(["wsl.exe", "-d", distro, "--", "bash", "-lc", command], check=True)
    else:
        env = dict(os.environ, KROL_BUILD_DIR=build_dir, KROL_DIST_DIR=dist)
        subprocess.run(["sh", script, version], env=env, check=True)
    into = scratch or os.path.join(BUILDS, "linux")
    os.makedirs(into, exist_ok=True)
    out = os.path.join(into, "Krolmeister-%s-linux" % version)
    shutil.copyfile(os.path.join(dist, "Krolmeister"), out)
    os.chmod(out, 0o755)
    return out


def version_key(name):
    """A build's version, then whether it is the build for players (a release before a debug build of one number)."""
    m = re.search(r"Krolmeister-(\d+)\.(\d+)\.(\d+)", name)
    return (tuple(int(x) for x in m.groups()) if m else (-1, -1, -1)) + (0 if "-debug" in name else 1,)


def latest(client):
    folder = os.path.join(BUILDS, client)
    pattern = {"android": r"Krolmeister-\d+\.\d+\.\d+-android(-debug)?\.apk$",
               "android-neo": r"Krolmeister-\d+\.\d+\.\d+-android-neo(-debug)?\.apk$", "web": r"Krolmeister-\d+\.\d+\.\d+-web\.html$",
               "web-site": r"Krolmeister-\d+\.\d+\.\d+-web-site$",
               "web-authoring": r"Krolmeister-\d+\.\d+\.\d+-web-authoring$",
               "windows": r"Krolmeister-\d+\.\d+\.\d+-windows\.exe$",
               "windows-neo": r"Krolmeister-\d+\.\d+\.\d+-windows-neo\.exe$",
               "linux": r"Krolmeister-\d+\.\d+\.\d+-linux$"}[client]
    names = [n for n in os.listdir(folder) if re.match(pattern, n)] if os.path.isdir(folder) else []
    if not names:
        return None
    return os.path.join(folder, max(names, key=version_key))


def print_links():
    print("Latest build of every client:")
    for client in CLIENTS:
        path = latest(client)
        if path:
            m = re.search(r"Krolmeister-(\d+\.\d+\.\d+)", path)
            print("  %-13s %s  %s" % (client, m.group(1), os.path.relpath(path, workspace.WORKSPACE).replace("\\", "/")))
        else:
            print("  %-13s (never built)" % client)


def main(argv):
    if "--scratch" in argv:
        # A trial build of the Windows or Android client at the current version, not raised, into a folder of one's
        # own; nothing in builds/ changes.
        debug_only = "--debug-only" in argv
        given = [a for a in argv if a != "--debug-only"]
        if len(given) != 3 or given[0] not in ("windows", "linux", "android", "android-neo") or given[1] != "--scratch" or \
                (debug_only and given[0] in ("windows", "linux")):
            print("usage: build_clients.py windows|linux|android|android-neo --scratch FOLDER [--debug-only]")
            return 2
        argv = given
        folder = os.path.abspath(argv[2])
        version = "%d.%d.%d" % read_version()
        print("Version %s (not raised), building %s into %s" % (version, argv[0], folder))
        if argv[0] in ("windows", "linux"):
            built = (build_windows if argv[0] == "windows" else build_linux)(version, folder)
            print("  built %s %s" % (argv[0], built))
            outs = [built]
        else:
            built = build_android(version, folder, debug=True, neo=argv[0] == "android-neo", release=not debug_only)
            print("  built %s %s" % (argv[0], built))
            outs = built.split(", ")
        # (A trial build is for players too: nothing of the authoring aids in it; a NEO one nothing of emulation.)
        if not check_authoring(outs):
            return 4
        return 0 if argv[0] != "android-neo" or check_flavors(outs) else 5
    asked = [a for a in argv if not a.startswith("-")]
    if "--links" in argv:
        print_links()
        return 0
    if not asked or any(a not in CLIENTS for a in asked):
        print(__doc__)
        return 2
    major, minor, patch = read_version()
    patch += 1
    write_version(major, minor, patch)
    version = "%d.%d.%d" % (major, minor, patch)
    print("Version %s, building: %s" % (version, ", ".join(asked)))
    for client in CLIENTS:
        if client in asked:
            if client in ("android", "android-neo"):
                out = build_android(version, debug="--android-debug" in argv, neo=client == "android-neo")
            else:
                out = {"web": build_web, "web-site": build_web_site, "web-authoring": build_web_authoring,
                       "windows": build_windows, "windows-neo": lambda v: build_windows(v, neo=True),
                       "linux": build_linux}[client](version)
            print("  built %s %s" % (client, out))
    # (The newest five versions of each client stay in its folder; older ones go into its older/ folder.)
    subprocess.run([sys.executable, os.path.join(TOP, "tools", "arrange_builds.py")])
    print_links()
    # (Nothing of the authoring aids in a build for players; an authoring build holds them.)
    players, authors = [], []
    for client in CLIENTS:
        if client in asked:
            path = latest(client)
            (authors if client in AUTHORING_CLIENTS else players).append(path)
            if client == "web" and os.path.isdir(path[:-len(".html")]):
                players.append(path[:-len(".html")])
            if client in ("android", "android-neo") and "--android-debug" in argv:
                players.append(path.replace("-%s.apk" % client, "-%s-debug.apk" % client))
    if not check_authoring(players) or not check_authoring(authors, authoring=True):
        print("THE AUTHORING CHECK FAILED for a build above.")
        return 4
    # (A NEO build holds NEO and nothing of the emulation engines; the web site's player holds both, and its NEO player
    # in neo/ NEO alone.)
    neo_builds = [p for p in players if any(os.path.basename(p).startswith("Krolmeister-") and
                                            ("-%s" % c) in os.path.basename(p) for c in NEO_CLIENTS)]
    site = [p for p in neo_builds if os.path.basename(p).endswith("-web-site")]
    neo_builds = [os.path.join(p, "neo") if p in site else p for p in neo_builds]
    if not check_flavors(neo_builds) or not check_flavors([os.path.join(p, "krolweb.wasm") for p in site], "--mono"):
        print("THE FLAVOR CHECK FAILED for a build above.")
        return 5
    # (Every build is checked for British spelling in what it holds: the readable text inside each client built now,
    # apart from the forms the workspace's own check_american.py (workspace-tools, at the top of the workspace) lists
    # as kept on purpose. Without that tool the check is left out, and said so.)
    built = []
    for client in CLIENTS:
        if client in asked:
            path = latest(client)
            # (A build that is a folder: its readable files, the compressed copies left out.)
            if os.path.isdir(path):
                built += [os.path.join(here, n) for here, _, names in os.walk(path) for n in names
                          if n.endswith((".html", ".js", ".wasm"))]
            else:
                built.append(path)
    checker = os.path.join(os.path.dirname(os.path.dirname(TOP)), "workspace-tools", "check_american.py")
    if not os.path.isfile(checker):
        print("The spelling check of the builds is left out: workspace-tools/check_american.py is not here.")
        return 0
    check = subprocess.run([sys.executable, checker, "--built"] + built)
    if check.returncode != 0:
        print("BRITISH SPELLING FOUND in the build above: it is not certified American English.")
        return 3
    print("Certified American English: every client built now.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
