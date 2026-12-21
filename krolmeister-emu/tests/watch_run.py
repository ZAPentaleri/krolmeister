# Part of the Krolmeister Project (2019-2026).

"""Has the automatic player play a game on the emulator's screen, to be watched.

    python watch_run.py APK GAME SECONDS [SEED [TRIES]] [--out FOLDER]

APK is the debug build to install. GAME is text found in the package's file name as the
app's library holds it (the package must already be in the library on the emulator).
The player plays for SECONDS of real time, and for at most TRIES tries if given.

The emulator is turned on its side first, so that its window shows the game the right
way up, and turned back afterward. A voice says when the run starts and ends
(announce.py). What the player found is fetched into FOLDER (default: watch-out in the data
folder's temp): explore-report.txt, explore-wants.txt, explore-path.txt, and
explore-trace.txt when TRIES was given. The last two can hold the way through puzzles,
so the folder is not for committing.
"""

import os
import subprocess
import sys
import time

APP = "net.zoetrophy.krolmeister"
HERE = os.path.dirname(os.path.abspath(__file__))
FILES = ["explore-report.txt", "explore-wants.txt", "explore-path.txt", "explore-trace.txt"]


def adb(*args, check=False, text=True):
    done = subprocess.run(["adb", *args], capture_output=True, text=text, encoding="utf-8" if text else None, errors="replace" if text else None)
    if check and done.returncode != 0:
        raise SystemExit("adb %s failed: %s" % (" ".join(args), done.stderr))
    return done.stdout


def held():
    """How the emulator is held, by its own sense of gravity: "upright", "on its side" (the one
    side this script uses), or "other" (upside down, or on its other side)."""
    reply = adb("emu", "sensor", "get", "acceleration")
    for line in reply.splitlines():
        if "=" in line:
            x, y, _ = [float(v) for v in line.split("=")[1].strip().split(":")]
            if y > 5:
                return "upright"
            if x > 5:
                return "on its side"
    return "other"


def turn(sideways):
    """Turns the emulator to exactly one of two positions: upright, or on the same side every time.
    (Its "rotate" turns a quarter each time, so it is repeated until the position wanted is reached.)"""
    wanted = "on its side" if sideways else "upright"
    for _ in range(4):
        if held() == wanted:
            return True
        adb("emu", "rotate")
        time.sleep(2.5)
    return held() == wanted


def announce(kind, text):
    subprocess.run([sys.executable, os.path.join(HERE, "announce.py"), kind,
                    text])


def main():
    args = [a for a in sys.argv[1:]]
    sys.path.insert(0, os.path.join(HERE, "..", "..", "krolmeister-engine", "tools"))
    import workspace
    out = os.path.join(workspace.DATA, "temp", "watch-out")
    if "--out" in args:
        at = args.index("--out")
        out = args[at + 1]
        del args[at:at + 2]
    if len(args) < 3:
        raise SystemExit(__doc__)
    apk, game, seconds = args[0], args[1], int(args[2])
    seed = int(args[3]) if len(args) > 3 else 1
    tries = int(args[4]) if len(args) > 4 else 0
    os.makedirs(out, exist_ok=True)

    adb("install", "-r", apk, check=True)
    adb("shell", "am", "force-stop", APP)
    if not turn(True):
        print("The emulator could not be turned on its side; the run goes on as it is.")
    adb("logcat", "-c")
    announce("start", "The automatic player is playing the game, fast forward")
    began = time.time()
    adb("shell", "am", "start", "-n", APP + "/.MainActivity", "--ei", "watch_seconds", str(seconds), "--ei", "watch_seed", str(seed),
        "--ei", "watch_tries", str(tries), "--es", "watch_game", game, check=True)
    last = ""
    finished = False
    try:
        while time.time() - began < seconds + 900:
            time.sleep(20)
            lines = [l for l in adb("logcat", "-d", "-s", "krolwatch:I").splitlines() if "krolwatch" in l]
            if lines and lines[-1] != last:
                last = lines[-1]
                print(last.split("krolwatch:", 1)[-1].strip(), flush=True)
            if "FINISHED" in last:
                finished = True
                break
            if not adb("shell", "pidof", APP).strip():
                print("The app is no longer running.", flush=True)
                break
    finally:
        time.sleep(2)
        for name in FILES:
            data = adb("exec-out", "run-as", APP, "cat", "files/watch/" + name, text=False)
            if data and not data.startswith(b"cat:"):
                with open(os.path.join(out, name), "wb") as f:
                    f.write(data)
        announce("end", "The automatic player has finished" if finished else "The automatic player stopped early")
        adb("shell", "am", "force-stop", APP)
        turn(False)
    print("real time: %d seconds; findings in %s" % (time.time() - began, out))
    return 0 if finished else 1


if __name__ == "__main__":
    sys.exit(main())
