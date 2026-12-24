# Part of the Krolmeister Project (2019-2026).

"""Command line. With no arguments, the graphical interface opens instead."""

import argparse
import os
import re
import sys

from . import __version__
from .locate import find_installs, looks_like_install
from .disc import is_disc_image
from . import supplements as supplements_
from .package import PackageError, default_name, engine_of, make_plan, read_manifest, verify_package, write_package, refresh_tables


def _size(n):
    return "%.1f MB" % (n / 1e6) if n < 1e9 else "%.2f GB" % (n / 1e9)


def _progress():
    state = {"last": -1}

    def show(done, total, _path):
        pct = done * 100 // total
        if pct != state["last"]:
            state["last"] = pct
            print("\r  %3d%%" % pct, end="", flush=True)
    return show


def _cmd_scan(args):
    installs = find_installs(args.folders or None, args.depth)
    if not installs:
        print("No installations found.")
        return 1
    # Numbered games first in series order, then the rest by release date.
    installs.sort(key=lambda item: (item[1] is None, not (item[1] and item[1].number),
                                    (item[1].number or 0) if item[1] else 0,
                                    (item[1].released or "%04d" % item[1].year) if item[1] else "", item[0].lower()))
    print("%3s  %-34s %-10s  %s" % ("No.", "Game", "Released", "Folder"))
    for folder, game in installs:
        print("%3s  %-34s %-10s  %s" % (game.number or "" if game else "", game.title if game else "(not recognized)",
                                        (game.released or "") if game else "", folder))
    return 0


def _pack_one(folder, out_dir, args):
    plan = make_plan(folder, executable=args.executable, supplements=args.supplements)
    title = plan.game.title if plan.game else "(not recognized)"
    output = os.path.join(out_dir, default_name(plan))
    print("%s\n  from %s\n  %d files, %s -> %s" % (title, " + ".join(folder) if isinstance(folder, (tuple, list)) else folder, len(plan.files), _size(plan.total_size), output))
    if plan.exe:
        print("  game program %s included for its reply logic (%s)" % (
            plan.exe["source"]["name"], _size(plan.exe["source"]["size"])))
    elif plan.exe_note and "does not contain" not in plan.exe_note and supplements_.replies_from_program(plan.game):
        print("  game program not included: %s" % plan.exe_note)
    for note in getattr(plan, "supplement_notes", []):
        print("  %s" % note)
    form, records, engine_note, _puzzles = engine_of(plan)
    if form is not None:
        from . import engines
        print("  runs on the %s engine (its data of form %s; %d kinds of record named)"
              % (engines.engine_name(form).capitalize(), form, len(records)))
    else:
        print("  original engine not identified, so the app will not be able to run this game: %s" % engine_note)
    for note in getattr(plan, "notes", []):
        print("  note: %s" % note)
    if plan.alternates:
        print("  %d files share a name with a different file; kept under alt/" % len(plan.alternates))
    if args.check_data:
        from .package import check_archives
        problems = check_archives(plan)
        if problems:
            print("  the installation looks damaged:\n    " + "\n    ".join(problems[:20]))
            return 1
        print("  archives read correctly")
    if args.dry_run:
        print("  left out: %s" % (", ".join(plan.excluded) or "nothing"))
        return 0
    if supplements_.needs_supplement(plan):
        print("  not packaged: name the supplement file with --supplements FILE, or keep reply-logic.krolsup beside "
              "the packager")
        return 1
    if os.path.exists(output) and not args.force:
        print("  exists already; use --force to replace it")
        return 1
    write_package(plan, output, None if args.quiet else _progress(), allow_unknown=args.allow_unknown)
    print("\r  written")
    if args.verify:
        problems = verify_package(output, None if args.quiet else _progress())
        print("\r  verified" if not problems else "\r  PROBLEMS:\n    " + "\n    ".join(problems[:20]))
        return 1 if problems else 0
    return 0


# A disc's number in an image's file name: "Disc 2", "disk_2", "CD2", "DISK_2" and the like.
_DISC_NUMBER = re.compile(r"(?i)(disc|disk|cd)[\s_.-]*(\d+)")


def group_discs(sources):
    """Sources as games: a game's several disc images given one by one become one source, a tuple of its images
    in the order of their discs. Images are taken for one game's discs when they lie in one folder and their file
    names are the same but for a disc's number ("... Disc 1.iso", "... Disc 2.iso"). Installation folders,
    archives (which may hold every disc themselves) and an image with no such number are left as they are."""
    out, groups = [], {}
    for source in sources:
        name = os.path.basename(source)
        found = None if os.path.isdir(source) or name.lower().endswith((".zip", ".7z")) else _DISC_NUMBER.search(name)
        if not is_disc_image(source) or found is None:
            out.append(source)
            continue
        key = (os.path.dirname(os.path.abspath(source)).lower(), (name[:found.start()] + "#" + name[found.end():]).lower())
        if key not in groups:
            groups[key] = []
            out.append(key)
        groups[key].append((int(found.group(2)), source))
    result = []
    for item in out:
        if isinstance(item, tuple) and item in groups:
            images = [path for _, path in sorted(groups[item])]
            result.append(images[0] if len(images) == 1 else tuple(images))
        else:
            result.append(item)
    return result


def _cmd_pack(args):
    os.makedirs(args.output, exist_ok=True)
    folders = args.folders
    if args.all:
        folders = [folder for folder, game in find_installs(args.folders or None, args.depth)
                   if game is not None or args.allow_unknown]
    # (A game's discs, named together by --game or found by their names, are one source.)
    sources = [tuple(group) if len(group) > 1 else group[0] for group in (args.game or [])] + group_discs(folders)
    if not sources:
        print("Nothing to package. Give installation folders, or use --all.", file=sys.stderr)
        return 2
    status = 0
    for folder in sources:
        if isinstance(folder, tuple):
            if not all(is_disc_image(image) for image in folder):
                print("%s: several sources for one game must all be disc images" % ", ".join(folder), file=sys.stderr)
                status = 1
                continue
        elif not looks_like_install(folder) and not is_disc_image(folder):
            print("%s is not a game installation folder or a disc image" % folder, file=sys.stderr)
            status = 1
            continue
        try:
            status |= _pack_one(folder, args.output, args)
        except PackageError as ex:
            print("  failed: %s" % ex, file=sys.stderr)
            status = 1
    return status


def _cmd_info(args):
    for package in args.packages:
        manifest = read_manifest(package)
        game = manifest["game"] or {"title": "(not recognized)", "id": "-"}
        size = sum(row["size"] for row in manifest["files"])
        number = (game.get("canonical") or "") and game["canonical"] + " "
        print("%s: %s%s [%s], %d files, %s, made by %s" % (package, number, game["title"], game["id"], len(manifest["files"]),
                                                        _size(size), manifest["created_by"]))
        if args.verify:
            problems = verify_package(package)
            print("  verified" if not problems else "  PROBLEMS:\n    " + "\n    ".join(problems[:20]))
    return 0


def _cmd_refresh(args):
    for package in args.packages:
        changed = refresh_tables(package)
        print("%s: %s" % (package, "brought up to date (%s)" % ", ".join(changed) if changed else "already up to date"))
    return 0


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if not argv:
        from .gui import run
        return run()
    parser = argparse.ArgumentParser(prog="krolmeister-package",
                                     description="Locate game installations and package them for the Krolmeister engine.")
    parser.add_argument("--version", action="version", version=__version__)
    sub = parser.add_subparsers(dest="command", required=True)

    p = sub.add_parser("scan", help="list installations found on this computer")
    p.add_argument("folders", nargs="*", help="folders to search instead of the usual places")
    p.add_argument("--depth", type=int, default=4, help="how many folder levels to search (default 4)")
    p.set_defaults(func=_cmd_scan)

    p = sub.add_parser("pack", help="package installations")
    p.add_argument("folders", nargs="*",
                   help="installation folders or disc images (.iso, .cue, .mds, or a .zip or .7z of the discs) (with --all: folders to search)")
    p.add_argument("-o", "--output", default=".", help="folder to write packages to (default: here)")
    p.add_argument("--game", nargs="+", action="append", metavar="IMAGE",
                   help="the disc images of one game, packaged together as that game (may be given more than once); "
                        "images given among the folders whose names differ only by a disc's number are grouped so too")
    p.add_argument("--all", action="store_true", help="package every installation found")
    p.add_argument("--depth", type=int, default=4)
    p.add_argument("--dry-run", action="store_true", help="show what would be packaged and left out")
    p.add_argument("--verify", action="store_true", help="re-read each package after writing it")
    p.add_argument("--force", action="store_true", help="replace existing packages")
    p.add_argument("--check-data", action="store_true",
                   help="read every archive in the installation first and stop if one is damaged")
    p.add_argument("--allow-unknown", action="store_true", help="package folders that are not recognized")
    p.add_argument("--executable", metavar="FILE",
                   help="take reply logic from this game program instead of the installation's own, "
                        "for example one from an original disc (one installation at a time)")
    p.add_argument("--supplements", metavar="FILE-OR-FOLDER",
                   help="a supplement file (.krolsup), or a folder of them, to take reply logic from when the game "
                        "program gives none (looked in before the packager's own folder)")
    p.add_argument("--quiet", action="store_true")
    p.set_defaults(func=_cmd_pack)

    p = sub.add_parser("refresh", help="bring packages' engine, canonical number and tables up to date, without the installation")
    p.add_argument("packages", nargs="+")
    p.set_defaults(func=_cmd_refresh)

    p = sub.add_parser("info", help="describe packages")
    p.add_argument("packages", nargs="+")
    p.add_argument("--verify", action="store_true")
    p.set_defaults(func=_cmd_info)

    p = sub.add_parser("gui", help="open the graphical interface")
    p.set_defaults(func=lambda _args: __import__("krolmeister_package.gui", fromlist=["run"]).run())

    args = parser.parse_args(argv)
    return args.func(args)
