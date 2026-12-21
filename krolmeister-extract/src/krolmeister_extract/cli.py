# Part of the Krolmeister Project (2019-2026).

"""Command line: `python -m krolmeister_extract <command>`."""

import argparse
import os
import sys

from . import formats
from .util import read_file, write_file
from .verify import detect_file, verify


def _cmd_info(args):
    for path in args.paths:
        fmt = detect_file(path, bink=args.bink)
        if fmt is None:
            print("%s: not a known format" % path)
            continue
        obj = formats.parse(fmt, read_file(path))
        meta = getattr(obj, "meta", None) or {"format": "iff", "form": obj.form.ident}
        extra = ""
        if hasattr(obj, "entries"):
            extra = "  entries=%d" % len(obj.entries)
        elif hasattr(obj, "frames"):
            extra = "  frames=%d" % len(obj.frames)
        print("%s: %s%s" % (path, {k: v for k, v in meta.items() if k != "chains"}, extra))
    return 0


def _cmd_unpack(args):
    if not os.path.isfile(args.source):
        print("%s: no such file" % args.source, file=sys.stderr)
        return 2
    fmt = detect_file(args.source, bink=args.bink)
    if fmt is None:
        print("%s: not a known format" % args.source, file=sys.stderr)
        return 2
    obj = formats.parse(fmt, read_file(args.source))
    stem = os.path.splitext(os.path.basename(args.source))[0]
    formats.unpack(obj, args.directory, stem)
    return 0


def _cmd_pack(args):
    obj = formats.pack(args.directory)
    write_file(args.output, formats.build(obj, jobs=args.jobs))
    return 0


def _cmd_verify(args):
    failures = verify(args.paths, recompress=not args.no_recompress, via_disk=args.via_disk, jobs=args.jobs,
                      only=args.only)
    return 1 if failures else 0


def _cmd_spot_check(args):
    from . import spotcheck
    _, failures = spotcheck.spot_check(args.root, games=args.game, per_stratum=args.per_stratum,
                                       videos_per_game=args.videos, frames_per_video=args.frames, jobs=args.jobs,
                                       seed=spotcheck.SEED if args.seed is None else args.seed)
    return 1 if failures else 0


def _cmd_records(args):
    from . import records
    records.report(args.paths, record_type=args.type, contains=args.name, dump=args.dump)
    return 0


_BINK_HELP = "also take Bink video apart (a third-party format, left as it is otherwise)"


def main(argv=None):
    parser = argparse.ArgumentParser(prog="krolmeister-extract",
                                     description="Break down and reassemble HeR Interactive game data files.")
    sub = parser.add_subparsers(dest="command", required=True)
    cores = os.cpu_count() or 1

    p = sub.add_parser("info", help="describe files")
    p.add_argument("paths", nargs="+")
    p.add_argument("--bink", action="store_true", help=_BINK_HELP)
    p.set_defaults(func=_cmd_info)

    p = sub.add_parser("unpack", help="break a file down into a directory")
    p.add_argument("source")
    p.add_argument("directory")
    p.add_argument("--bink", action="store_true", help=_BINK_HELP)
    p.set_defaults(func=_cmd_unpack)

    p = sub.add_parser("pack", help="reassemble a file from an unpacked directory")
    p.add_argument("directory")
    p.add_argument("output")
    p.add_argument("-j", "--jobs", type=int, default=cores)
    p.set_defaults(func=_cmd_pack)

    p = sub.add_parser("verify", help="rebuild every recognized file and check it is byte-identical")
    p.add_argument("paths", nargs="+")
    p.add_argument("-j", "--jobs", type=int, default=cores)
    p.add_argument("--only", action="append", choices=("ciftree", "cif", "his", "dwd", "avf", "iff", "bink"),
                   help="limit to one format (repeatable); Bink video is checked only if named here")
    p.add_argument("--no-recompress", action="store_true",
                   help="reuse stored compressed payloads instead of compressing again (fast, weaker check)")
    p.add_argument("--via-disk", action="store_true", help="also round-trip through the unpacked directory form")
    p.set_defaults(func=_cmd_verify)

    p = sub.add_parser("spot-check", help="verify a stratified random sample of every game folder under a directory")
    p.add_argument("root")
    p.add_argument("--game", action="append", help="limit to this game folder (repeatable)")
    p.add_argument("--per-stratum", type=int, default=150, help="items sampled per game and kind (default 150)")
    p.add_argument("--videos", type=int, default=40, help="videos sampled per game (default 40)")
    p.add_argument("--frames", type=int, default=4, help="frames recompressed per sampled video (default 4)")
    p.add_argument("--seed", type=int, default=None)
    p.add_argument("-j", "--jobs", type=int, default=cores)
    p.set_defaults(func=_cmd_spot_check)

    p = sub.add_parser("records", help="list the action records in the scenes of one game or a folder of games")
    p.add_argument("paths", nargs="+", help="a game folder, or a folder of game folders")
    p.add_argument("--type", type=int, help="only records of this type number (numbers differ between games)")
    p.add_argument("--name", help="only records whose description contains this text")
    p.add_argument("--dump", action="store_true", help="show each listed record's bytes")
    p.set_defaults(func=_cmd_records)

    args = parser.parse_args(argv)
    return args.func(args)
