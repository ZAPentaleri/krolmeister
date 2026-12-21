# krolmeister-extract

A Python library, with a command line, that breaks down and reassembles the proprietary data files of HeR Interactive's
Nancy Drew games, for contributors; the guide for users is [docs/extractor.md](../docs/extractor.md). Reassembly is
byte-exact: unpacking a file and packing it again gives the original file.

It has no dependencies beyond the Python standard library (3.9 or later).

## Formats

What each format is broken down to, and how far it has been checked.

| Format | Files | Broken down to | Status |
|---|---|---|---|
| LZSS compression | inside trees, CIF files, AVF | raw bytes | Done. The compressor reproduces the original tools' output exactly. |
| CIF tree, hashed (2.1–2.3) | `CIFTREE.DAT`, `PROMOTREE.DAT`, `PUI_*.DAT`, `*.CAL` | one file per entry + manifest | Done. See [Known limits](#known-limits) for the hash table. |
| CIF tree, flat (3) | `Ciftree.dat`, `PUI_*.dat` | one file per entry + manifest | Done. |
| CIF tree 2.0 (9-byte names, 38-byte records) | Secrets Can Kill | directory + manifest | Done. Checked on Secrets Can Kill's archive (632 entries): rebuilds byte for byte, with fresh compression and through the unpacked form. |
| Standalone CIF file | `*.cif` | payload + manifest | Done. |
| HIS sound (`HIS\0`) | `*.his` | `.ogg` or `.wav` + manifest | Done. |
| `Her Interactive Sound` | Secrets Can Kill | `.wav` + manifest | Done. A WAV file with its first 22 bytes overwritten; all 716 of the game's sounds rebuild byte for byte. |
| AVF video 2.0 | `*.avf` | one file per frame + manifest | Container done; a sample of 22 of Secrets Can Kill's 605 videos rebuilds byte for byte, the rest unchecked. Frames are not converted to images. |
| Bink video, first and second generation | `*.bik`, `*.bk2` | one file per frame + manifest | Optional, and off unless asked for (`--bink`). Container only: every Bink file of The Silent Spy and Labyrinth of Lies (2,500, of which 2,419 are Bink 2) rebuilds byte for byte. Frames are not decoded to pictures, and a frame's sound packets are not split from it. None of the files checked has a sound track, so that part of the header is untested. |
| Chunk files | `BOOT`, scenes, `AUTOTEXT`, `FONT` (inside trees) | one file per chunk + manifest | Chunk level done. Chunk contents are not interpreted. |
| Scene action records | `ACT` chunks | — | Kept whole; not interpreted. |
| Boot data chunks | `BSUM`, `INV`, `CURS`, … | — | Kept whole; not interpreted. |
| Images in hashed trees | type-2 entries | PNG (2.1, 2.2) or TGA as stored (2.3) | Done for 16, 24 and 32-bit pixels. Falls back to raw bytes if a PNG would not be exact. |
| XSheet animation sheets | `*_XS`, type-6 entries | kept whole | Not interpreted. |
| Interactive video | `*.iv`, `IVD` entries | kept whole | Not interpreted. |
| Lua bytecode | type-3 entries in flat trees | kept whole (`.luac`) | Not interpreted. Standard Lua 5.1 bytecode with 32-bit sizes. |

Bink video (`.bik`, `.bk2`), Ogg Vorbis, PNG, BMP and AVI are third-party formats and are left as they are. The games
keep their Bink videos as loose files, not inside archives, so there is nothing to take them out of. Bink alone can be
taken apart on request: `info` and `unpack` do so with `--bink`, and `verify` with `--only bink`. A Bink file's
generation is told by its signature, not its extension: many Bink 2 files are named `.bik`.

## Known limits

- **Hash table in 2.2 and 2.3 trees.** Trees up to Curse of Blackmoor Manor hash a name by summing its bytes modulo
  1024, and the library regenerates the table. Later hashed trees cannot be regenerated from names alone. Most entries
  use a base-31 polynomial over the name, seeded with a number that follows the folder the file was built from, and
  scenes numbered 1000 and up use the scene number modulo 1024. The folder is not recorded in the tree, so the manifest
  stores each entry's bucket as read. An unchanged tree rebuilds exactly. A new or renamed entry needs a bucket chosen
  by hand, and whether the games consult the table at all has not been tested.
- **Untested games.** The Secret of Shadow Ranch, Ghost of Thornton Hall, The Shattered Medallion and Sea of Darkness
  have not been checked with `verify`. Stay Tuned for Danger through The Final Scene: their main archives, with entries
  in the rects-first field order and, in the second game, 70-byte entries, read and rebuild byte for byte.
- **Speed.** The LZSS compressor is pure Python and handles roughly 100 KB of input per second per core. Packing a large
  tree takes minutes.

## Running it

```sh
python -m krolmeister_extract info    <file>...
python -m krolmeister_extract unpack  <file> <directory>
python -m krolmeister_extract pack    <directory> <file>
python -m krolmeister_extract verify  <file or directory>...
python -m krolmeister_extract records <game folder or folder of games>... [--type N] [--name TEXT] [--dump]
```

Run these from this folder with the environment variable `PYTHONPATH` set to `src`, or install the package with `pip
install -e .` to get a `krolmeister-extract` command.

- `unpack` writes the file's contents to a directory together with a `manifest.json` that records everything else needed
  to rebuild it.
- `pack` reads such a directory and writes the original file.
- `records` lists the action records in a game's scenes without interpreting them. With no options it counts every
  record type per game; `--type` or `--name` lists matching records, and `--dump` shows their bytes. It is for comparing
  one kind of record across games. It reads games whose scenes are chunk files (through game 18 of the series).
- `verify` rebuilds every file it recognizes under the given paths and reports any that differ. By default it
  recompresses every payload, which is the strict check and is slow. `--no-recompress` only checks the container
  structure. `--via-disk` also round-trips each file through its unpacked directory.

From Python:

```python
from krolmeister_extract.ciftree import CifTree

with open("CIFTREE.DAT", "rb") as f:
    tree = CifTree.parse(f.read())

for entry in tree.entries:
    print(entry.name, entry.info["type"], len(entry.data))

tree.entries[0].data = new_bytes      # replace a payload
rebuilt = tree.build()
```

## Layout

| Module | Contents |
|---|---|
| `lzss.py` | Decompressor and exact compressor |
| `ciftree.py` | Hashed and flat CIF trees |
| `cif.py` | Standalone CIF files |
| `his.py` | HIS sound |
| `dwd.py` | DiamondWare sound |
| `avf.py` | AVF video container |
| `bink.py` | Bink video container, both generations (optional) |
| `iff.py` | Chunk files |
| `image.py` | Raw pixel rows to PNG and back |
| `png.py` | PNG files written and read (also used by the engine's and clients' test tools) |
| `formats.py` | Format detection and a uniform unpack/pack interface |
| `verify.py` | Round-trip verification |
| `cli.py` | Command line |

## Tests

```sh
python -m unittest discover -s tests
```

The tests build synthetic files, so they need no game data. Checking against real games is done with `verify`.
