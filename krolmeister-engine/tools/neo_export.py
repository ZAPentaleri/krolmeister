"""Part of the Krolmeister Project (2019-2026).

Exports a NEO game as its own app, with its own title, icon, id and version, opening straight into the game, and makes
its store material. The web site and the Windows program are made by the NEO editor's own export code (through Node:
krolmeister-neo/editor/tools/export.js), so they are the same as the editor's Export page makes them; the Android app
is made by the Android client's Gradle build; the icons are drawn here from the game's icon (neo_art).

    python tools/neo_export.py web PACKAGE [--player FOLDER] [--out FOLDER]
        a static site (the NEO browser client and the game): OUT/NAME-web/ and OUT/NAME-web.zip. The player is the latest
        web-site build (builds/web-site/) unless named
    python tools/neo_export.py windows PACKAGE [--player EXE] [--out FOLDER]
        OUT/NAME/NAME.exe (the NEO Windows player with the game's icon and version) beside OUT/NAME/NAME.krolpkg, and
        OUT/NAME-windows.zip. The player is the latest windows-neo build (builds/windows-neo/) unless named
    python tools/neo_export.py android PACKAGE [--out FOLDER] [--signing PROPERTIES] [--debug] [--jobs N]
        OUT/NAME-VERSION-android.apk: the game alone under its own application id, in the NEO flavor (NEO alone, no
        emulation engine: krolmeister-emu/tools/check_flavors.py proves it). Signed with the developer's own
        keystore, named by a properties file (storeFile, storePassword, keyAlias, keyPassword), or else with the debug
        key; never with Krolmeister's release key. --debug makes the debug build instead (debuggable, for testing);
        --jobs N compiles at most N at once (2 if not said)
    python tools/neo_export.py store PACKAGE [--out FOLDER] [--shots SCRIPT] [--krolneo EXE] [--fonts FOLDER]
        OUT/icons/ (the icon at every store's size), OUT/metadata.txt, OUT/achievements.json and .csv; with --shots, a
        krolneo script that plays to each point wanted and says `shot NAME.png` there: OUT/screenshots/ (the game's
        own size, and 1920x1080 fitted on black). krolneo is a build for tests (build-dirs/windows/dist-tests)
OUT is the package's folder unless named. Node 18 or later is needed for web, windows and store.
"""
import json
import os
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import workspace  # noqa: E402
from neo_art import Canvas  # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))
EDITOR_EXPORT = os.path.join(REPO, "krolmeister-neo", "editor", "tools", "export.js")
ANDROID = os.path.join(REPO, "krolmeister-emu", "platforms", "android")
FONTS = os.path.join(REPO, "krolmeister-engine", "core", "third_party", "fonts")

# The icons made from the game's icon for the stores: file, width, height (as the editor's js/export.js STORE_ICONS;
# tests/release.js checks that the two lists are the same).
STORE_ICONS = [
    ("google-play/icon-512.png", 512, 512),
    ("google-play/feature-1024x500.png", 1024, 500),
    ("app-store/icon-1024.png", 1024, 1024),
    ("microsoft-store/store-logo-300.png", 300, 300),
    ("microsoft-store/square-150.png", 150, 150),
    ("microsoft-store/square-44.png", 44, 44),
    ("steam/client-icon-32.png", 32, 32),
    ("steam/community-icon-184.png", 184, 184),
    ("steam/header-capsule-460x215.png", 460, 215),
    ("itch/cover-630x500.png", 630, 500),
    ("web/favicon-32.png", 32, 32),
    ("web/apple-touch-icon-180.png", 180, 180),
    ("web/icon-192.png", 192, 192),
    ("web/icon-512.png", 512, 512),
    ("android/mipmap-mdpi-48.png", 48, 48),
    ("android/mipmap-hdpi-72.png", 72, 72),
    ("android/mipmap-xhdpi-96.png", 96, 96),
    ("android/mipmap-xxhdpi-144.png", 144, 144),
    ("android/mipmap-xxxhdpi-192.png", 192, 192),
    ("windows/icon-256.png", 256, 256),
]
# The sizes the web site and the Windows program take (tools/export.js reads them as icon-SIZE.png).
EXPORT_SIZES = (16, 24, 32, 48, 64, 128, 180, 192, 256, 512)


def fail(text):
    print("not exported: " + text)
    sys.exit(1)


def manifest_of(package):
    with zipfile.ZipFile(package) as z:
        for name in z.namelist():
            if name.lower() == "manifest.json":
                return json.loads(z.read(name).decode("utf-8"))
    fail(package + " has no manifest.json")


def node(*args):
    try:
        result = subprocess.run(["node", EDITOR_EXPORT] + [str(a) for a in args])
    except FileNotFoundError:
        fail("Node is needed (18 or later) and is not on the PATH")
    if result.returncode != 0:
        sys.exit(result.returncode)


def app_info(package):
    out = subprocess.run(["node", EDITOR_EXPORT, "info", package], capture_output=True, text=True)
    if out.returncode != 0:
        fail(out.stderr.strip() or "the package could not be read")
    return json.loads(out.stdout)


def color(text, fallback=(28, 32, 48, 255)):
    t = str(text or "").lstrip("#")
    if len(t) == 6:
        try:
            return (int(t[0:2], 16), int(t[2:4], 16), int(t[4:6], 16), 255)
        except ValueError:
            pass
    return fallback


def game_icon(package, manifest, out):
    """The game's icon, read from the package (the app's own icon if it names one), or None."""
    name = (manifest.get("app") or {}).get("icon") or manifest.get("icon")
    if not name:
        return None
    with zipfile.ZipFile(package) as z:
        for member in z.namelist():
            if member.lower() == name.lower():
                os.makedirs(out, exist_ok=True)
                path = os.path.join(out, "icon-source.png")
                with open(path, "wb") as f:
                    f.write(z.read(member))
                return Canvas.load(path)
    print("the icon %s is not in the package: none is made" % name)
    return None


def export_icons(package, manifest, out):
    """OUT/icons-export/icon-SIZE.png at each size the web site and Windows program take; the folder, or None."""
    folder = os.path.join(out, "icons-export")
    icon = game_icon(package, manifest, folder)
    if icon is None:
        return None
    for size in EXPORT_SIZES:
        icon.resized(size, size).save(os.path.join(folder, "icon-%d.png" % size))
    if icon.w < 512:
        print("note: the icon is %d points: the larger sizes are enlarged from it (1024 would suit every store)" % icon.w)
    return folder


def latest_build(client, pattern_end):
    folder = os.path.join(workspace.BUILDS, client)
    names = sorted((n for n in os.listdir(folder) if n.endswith(pattern_end)), key=lambda n: [int(x) if x.isdigit() else x for x in n.replace("-", ".").split(".")]) if os.path.isdir(folder) else []
    return os.path.join(folder, names[-1]) if names else None


def do_web(package, out, opts):
    player = opts.get("--player") or latest_build("web-site", "-web-site")
    if not player or not os.path.isfile(os.path.join(player, "player-files.json")):
        fail("no NEO browser client: build one (tools/build_clients.py web-site) or name its folder with --player")
    icons = export_icons(package, manifest_of(package), out)
    node("site", package, player, out, icons or "")


def do_windows(package, out, opts):
    player = opts.get("--player") or latest_build("windows-neo", "-windows-neo.exe")
    if not player or not os.path.isfile(player):
        fail("no NEO Windows player: build one (tools/build_clients.py windows-neo) or name it with --player")
    icons = export_icons(package, manifest_of(package), out)
    node("windows", package, player, out, icons or "")


def clear_read_only(folder):
    """Clears the read-only flag on every folder and file under `folder`: something on a machine with a mirroring
    backup may mark them so, and Gradle cannot replace a read-only folder (as tools/build_clients.py does)."""
    import stat
    for here, dirs, files in os.walk(folder):
        for name in dirs + files:
            path = os.path.join(here, name)
            try:
                mode = os.stat(path).st_mode
                if not mode & stat.S_IWRITE:
                    os.chmod(path, mode | stat.S_IWRITE)
            except OSError:
                pass


def do_android(package, out, opts):
    manifest = manifest_of(package)
    info = app_info(package)
    if "." not in info["id"]:
        fail("the app id %s is not of the form com.maker.game" % info["id"])
    signing = opts.get("--signing")
    if signing and not os.path.isfile(signing):
        fail("the signing file %s is not there" % signing)
    made = os.path.join(workspace.BUILD_DIRS, "android-export", info["id"])
    files = os.path.join(made, "files")
    # (The game's package as neo-game.krolpkg, its name, and its icon as the launcher's two layers: the icon in the
    # middle two thirds of the foreground, on its background color.)
    os.makedirs(os.path.join(files, "assets"), exist_ok=True)
    shutil.copyfile(package, os.path.join(files, "assets", "neo-game.krolpkg"))
    values = os.path.join(files, "res", "values")
    os.makedirs(values, exist_ok=True)
    name = info["name"].replace("&", "&amp;").replace("<", "&lt;").replace("'", "\\'").replace('"', '\\"')
    with open(os.path.join(values, "strings.xml"), "w", encoding="utf-8", newline="\n") as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n<resources>\n    <string name="app_name">%s</string>\n</resources>\n' % name)
    icon = game_icon(package, manifest, made)
    if icon is not None:
        mipmap = os.path.join(files, "res", "mipmap-xxxhdpi")
        os.makedirs(mipmap, exist_ok=True)
        Canvas(432, 432, color(info["background"])).save(os.path.join(mipmap, "ic_launcher_background.png"))
        icon.placed_on(432, 432, (0, 0, 0, 0), 288 / 432).save(os.path.join(mipmap, "ic_launcher_foreground.png"))
    env = dict(os.environ)
    jdk = r"C:\Program Files\Eclipse Adoptium\jdk-21.0.4.7-hotspot"
    if os.path.isdir(jdk):
        env["JAVA_HOME"] = jdk
    if not env.get("ANDROID_HOME") and not env.get("ANDROID_SDK_ROOT"):
        sdk = os.path.join(os.environ.get("LOCALAPPDATA", ""), "Android", "Sdk")
        if os.path.isdir(sdk):
            env["ANDROID_HOME"] = sdk
    clear_read_only(made)
    kotlin = os.path.join(made, "kotlin")
    os.makedirs(os.path.join(kotlin, "sessions"), exist_ok=True)
    gradle = os.path.join(ANDROID, "gradlew.bat" if os.name == "nt" else "gradlew")
    task = "assembleDebug" if "--debug" in opts else "assembleRelease"
    props = ["-PkrolGame=" + os.path.abspath(package), "-PkrolGameId=" + info["id"], "-PkrolGameVersion=" + info["version"],
             "-PkrolGameVersionCode=" + str(info["code"]), "-PkrolGameFile=" + info["file"].replace(" ", "-"),
             "-PkrolGameFiles=" + files, "-PkrolGameBuildDir=" + os.path.join(made, "build"), "-PkrolBuildsInto=" + os.path.abspath(out),
             "-PkrolKeepVersion=1", "-Pkotlin.project.persistent.dir=" + kotlin, "-PkrolJobs=" + str(opts.get("--jobs") or 2),
             "-PkrolFlavor=NEO"]
    if signing:
        props.append("-PkrolGameSigning=" + os.path.abspath(signing))
    print("building %s %s (%s), %s..." % (info["name"], info["version"], info["id"], "signed with " + signing if signing else "signed with the debug key"))
    result = subprocess.run([gradle, task, "--no-daemon", "-q", "--project-cache-dir", os.path.join(made, "gradle")] + props, cwd=ANDROID, env=env)
    if result.returncode != 0:
        fail("the Android build stopped")
    apk = os.path.join(out, "%s-%s-android%s.apk" % (info["file"].replace(" ", "-"), info["version"], "-debug" if "--debug" in opts else ""))
    if not os.path.isfile(apk):
        fail("the Android build left no " + apk)
    print("android: " + apk)


def do_store(package, out, opts):
    manifest = manifest_of(package)
    info = app_info(package)
    icon = game_icon(package, manifest, os.path.join(out, "icons"))
    if icon is not None:
        for file, w, h in STORE_ICONS:
            path = os.path.join(out, "icons", *file.split("/"))
            os.makedirs(os.path.dirname(path), exist_ok=True)
            icon.placed_on(w, h, color(info["background"])).save(path)
        print("icons: %s (%d sizes)" % (os.path.join(out, "icons"), len(STORE_ICONS)))
    else:
        print("no icon: the store icons are left out")
    node("meta", package, out)
    script = opts.get("--shots")
    if script:
        krolneo = opts.get("--krolneo") or os.path.join(workspace.BUILD_DIRS, "windows", "dist-tests", "krolneo.exe")
        if not os.path.isfile(krolneo):
            fail("krolneo (a build for tests) is not at %s: name it with --krolneo" % krolneo)
        shots = os.path.join(out, "screenshots")
        os.makedirs(shots, exist_ok=True)
        result = subprocess.run([krolneo, package, "--script", script, "--fonts", opts.get("--fonts") or FONTS, "--shots", shots,
                                 "--saves", os.path.join(out, "screenshots-saves")], capture_output=True, text=True)
        if result.returncode != 0:
            print(result.stdout[-2000:])
            fail("the screenshot script stopped")
        wide = os.path.join(shots, "1920x1080")
        os.makedirs(wide, exist_ok=True)
        taken = sorted(n for n in os.listdir(shots) if n.lower().endswith(".png"))
        for n in taken:
            Canvas.load(os.path.join(shots, n)).placed_on(1920, 1080, (0, 0, 0, 255), 1.0).save(os.path.join(wide, n))
        print("screenshots: %s (%d, and each at 1920x1080)" % (shots, len(taken)))


def main(argv):
    if len(argv) < 2 or argv[0] not in ("web", "windows", "android", "store"):
        print(__doc__)
        return 2
    target, package = argv[0], os.path.abspath(argv[1])
    opts = {}
    i = 2
    while i < len(argv):
        if argv[i] == "--debug":
            opts["--debug"] = True
            i += 1
        elif i + 1 < len(argv):
            opts[argv[i]] = argv[i + 1]
            i += 2
        else:
            print("option %s needs a value" % argv[i])
            return 2
    if not os.path.isfile(package):
        fail("there is no package at " + package)
    out = os.path.abspath(opts.get("--out") or os.path.dirname(package))
    os.makedirs(out, exist_ok=True)
    {"web": do_web, "windows": do_windows, "android": do_android, "store": do_store}[target](package, out, opts)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
