# Part of the Krolmeister Project (2019-2026).
"""python -m client_harness CLIENT SCRIPT [options]     (from krolmeister-emu/tests; see README.md)

CLIENT is windows, web or android; SCRIPT a script file, or steps apart by ";".
    python -m client_harness android prepare [--package NAME ...]    the emulator ready, the app and packages on it
    python -m client_harness android stop                             the emulator shut down
"""
import argparse
import datetime
import os
import sys
import time

from . import common, script


def driver_for(client, out, options):
    if client == "windows":
        from .win import WindowsDriver
        return WindowsDriver(out, options)
    if client == "web":
        from .web import WebDriver
        return WebDriver(out, options)
    from .android import AndroidDriver
    return AndroidDriver(out, options)


def main(argv):
    p = argparse.ArgumentParser(prog="python -m client_harness", description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("client", choices=("windows", "web", "android"))
    p.add_argument("script", help="a script file, steps apart by ';', or (android) prepare / stop")
    p.add_argument("--build", help="a build's path, or a version (0.11.65); the newest in builds/ if not given")
    p.add_argument("--package", action="append", help="the package (path, or a leading name such as nd18)")
    p.add_argument("--run", help="the run's name (its folder under the data folder's temp/harness); the time if not given")
    p.add_argument("--size", nargs=2, type=int, metavar=("W", "H"), help="the game's screen, as the script's size step")
    p.add_argument("--quiet", action="store_true", help="windows: the client's sound setting off; web: the browser muted")
    p.add_argument("--set", action="append", metavar="KEY=VALUE", help="windows: a line of the client's krolmeister.ini; web: the page's hidden setting krol.hidden.KEY; android: the app's hidden setting hidden.KEY (a number)")
    p.add_argument("--pref", action="append", metavar="KEY=VALUE",
                   help="android: the app's own setting KEY (a number, as its settings store keeps it: keyboard=1 is the app's own keyboard)")
    p.add_argument("--browser", help="web: the browser's program (Edge, else Chrome, if not given)")
    p.add_argument("--show", action="store_true", help="web: a browser window on the screen instead of headless")
    p.add_argument("--avd", default="Medium_Phone_API_37.0", help="android: the emulator's device")
    p.add_argument("--keep-ime", action="store_true",
                   help="android: leave the system keyboard in use (by default it is set aside for the run and put back)")
    p.add_argument("--no-focus-tab", action="store_true",
                   help="android: no Tab sent for the system to take before the first navigation key (the view's "
                        "focus is only noted)")
    p.add_argument("--progress", help="android and windows: a saved state (krolrun's 'save FILE') given as the app's kept progress "
                                      "for the run's address before it opens, so the game's menu offers Continue")
    p.add_argument("--device-copy", action="store_true",
                   help="android: a package of the same name already on the device is used as it is, not pushed again "
                        "when its hash differs (a full device)")
    p.add_argument("--stop", action="store_true", help="android: shut the emulator down after the run")
    p.add_argument("--no-announce", action="store_true", help="no spoken start and end (for a run nobody can see)")
    o = p.parse_args(argv)

    if o.client == "android" and o.script in ("prepare", "stop"):
        from . import android
        if o.script == "stop":
            return android.stop_emulator()
        return android.prepare(o, common.find_build("android", o.build), [common.find_package(x) for x in o.package or []])

    # (A script file by its path, or by its name in the configured scripts folder; else the steps themselves.)
    named_in = [os.path.join(common.SCRIPTS, o.script), os.path.join(common.SCRIPTS, o.script + ".txt")] if common.SCRIPTS else []
    for candidate in [o.script] + named_in:
        if os.path.isfile(candidate):
            o.script = candidate
            break
    text = open(o.script, encoding="utf-8").read() if os.path.isfile(o.script) else o.script
    steps = script.parse(text)
    named = (o.package or [None])[0] or script.script_package(steps)
    if not named:
        raise SystemExit("no package: give --package or a package step")
    package = common.find_package(named)
    build = common.find_build(o.client, o.build)
    o.size = tuple(o.size) if o.size else script.script_size(steps)
    run = o.run or "%s-%s" % (datetime.datetime.now().strftime("%Y%m%d-%H%M%S"), o.client)
    out = os.path.join(common.HARNESS_TEMP, run)
    os.makedirs(out, exist_ok=True)
    label = "%s %s, %s" % (o.client, common.build_version(build), os.path.basename(o.script) if os.path.isfile(o.script) else "steps")
    on_screen = o.client != "web" or o.show
    print("run %s: %s\n  build %s\n  package %s\n  out %s" % (run, label, build, package, out), flush=True)

    driver = driver_for(o.client, out, o)
    runner = script.Runner(driver, steps, out)
    driver.note = lambda text: runner.say("  (%s)" % text)
    if on_screen and not o.no_announce:
        common.announce("start", "Client harness, %s." % label)
    began = time.monotonic()
    error = None
    try:
        driver.start(build, package)
        runner.say("client started (%.1f s)" % (time.monotonic() - began))
        runner.run()
    except common.StepFailed as ex:
        error = str(ex)
        runner.failed.append(error)
        runner.say("FAILED  " + error)
    except KeyboardInterrupt:
        error = "stopped by hand"
        runner.failed.append(error)
    except Exception as ex:  # noqa: BLE001  (the harness's own fault: told, and everything still closed)
        import traceback
        traceback.print_exc()
        error = "harness error: %r" % ex
        runner.failed.append(error)
    finally:
        try:
            runner.pull_log()
        except Exception:  # noqa: BLE001  (a client already gone has nothing more to say)
            pass
        driver.close()
        with open(os.path.join(out, "client.log"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(runner.lines) + ("\n" if runner.lines else ""))
        took = time.monotonic() - began
        summary = runner.write({"client": o.client, "build": build, "package": package, "run": run, "error": error,
                                "client_seconds": round(took, 1)})
        verdict = "passed" if not summary["failed"] else "failed: " + "; ".join(summary["failed"])
        print("%s in %.1f s: %s\n  %s" % (run, took, verdict, out), flush=True)
        if on_screen and not o.no_announce:
            common.announce("end", "Client harness %s." % ("passed" if not summary["failed"] else "failed"))
    return 0 if not runner.failed else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
