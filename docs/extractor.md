# The extractor

How to use the extractor, `krolmeister-extract`: a Python library, with a command line, that takes the Nancy Drew games'
own data files apart and puts them back together. Putting a file back together gives the original file byte for byte.
The packager uses it; you can also use it directly to look inside a game, or to change a file and rebuild it.

It needs Python 3.9 or later and nothing else.

## Running it

From the `krolmeister-extract` folder:

```powershell
$env:PYTHONPATH = "src"
python -m krolmeister_extract info    <file>...
python -m krolmeister_extract unpack  <file> <directory>
python -m krolmeister_extract pack    <directory> <file>
python -m krolmeister_extract verify  <file or directory>...
python -m krolmeister_extract records <game folder or folder of games>... [--type N] [--name TEXT] [--dump]
```

Or install it with `pip install -e .` to get a `krolmeister-extract` command.

| Command | What it does |
|---|---|
| `info` | Says what a file is and what it holds |
| `unpack` | Writes a file's contents into a directory, with a `manifest.json` that records everything else needed to rebuild it |
| `pack` | Reads such a directory and writes the original file |
| `verify` | Rebuilds every file it recognizes under the paths given and reports any that differ. By default it recompresses every payload, which is the strict check and is slow. `--no-recompress` checks only the container; `--via-disk` also goes through an unpacked directory |
| `records` | Lists the action records in a game's scenes, without interpreting them: counts per record type, or with `--type` or `--name` the matching records, and with `--dump` their bytes. For games whose scenes are chunk files (through game 18) |

Bink video is taken apart only when asked: `info` and `unpack` with `--bink`, `verify` with `--only bink`. Only its
container is handled; frames are not decoded.

## What it reads

| Format | Files | Taken apart to |
|---|---|---|
| LZSS compression | inside archives, CIF files, AVF | raw bytes; the compressor reproduces the original tools' output exactly |
| CIF tree, hashed (2.0 to 2.3) | `CIFTREE.DAT`, `PROMOTREE.DAT`, `PUI_*.DAT`, `*.CAL` | one file per entry |
| CIF tree, flat (3) | `Ciftree.dat`, `PUI_*.dat` | one file per entry |
| Standalone CIF file | `*.cif` | its payload |
| HIS sound, and the "Her Interactive Sound" form | `*.his`, Secrets Can Kill's sounds | `.ogg` or `.wav` |
| AVF video 2.0 | `*.avf` | one file per frame |
| Bink video, both generations (on request) | `*.bik`, `*.bk2` | one file per frame |
| Chunk files | `BOOT`, scenes, `AUTOTEXT`, `FONT` inside archives | one file per chunk |
| Images in hashed trees | picture entries | PNG, or TGA as stored |

Kept whole and not taken apart: scene action records, boot data chunks, animation sheets, interactive video, and
compiled Lua scripts. Bink, Ogg Vorbis, PNG, BMP and AVI are other people's formats and are left as they are.

## From Python

```python
from krolmeister_extract.ciftree import CifTree

with open("CIFTREE.DAT", "rb") as f:
    tree = CifTree.parse(f.read())

for entry in tree.entries:
    print(entry.name, entry.info["type"], len(entry.data))

tree.entries[0].data = new_bytes      # replace a payload
rebuilt = tree.build()
```

| Module | Contents |
|---|---|
| `lzss.py` | decompressor and exact compressor |
| `ciftree.py` | hashed and flat CIF trees |
| `cif.py` | standalone CIF files |
| `his.py`, `dwd.py` | sound |
| `avf.py`, `bink.py` | video containers |
| `iff.py` | chunk files |
| `image.py` | raw pixel rows to PNG and back |
| `png.py` | PNG files written and read (also used by the engine's and clients' test tools) |
| `formats.py` | telling formats apart, and one unpack and pack for all |
| `verify.py` | the round-trip check |

## Known limits

- **New entries in later hashed archives.** From Curse of Blackmoor Manor on, an archive's hash table cannot be
  worked out from the names alone. An unchanged archive rebuilds exactly; a new or renamed entry needs its place in
  the table chosen by hand.
- **Untested games.** The Secret of Shadow Ranch, Ghost of Thornton Hall, The Shattered Medallion and Sea of
  Darkness have not been checked. (Stay Tuned for Danger through The Final Scene: their main archives, with entries in
  the rects-first field order and, in the second game, 70-byte entries, read and rebuild byte for byte.)
- **Speed.** The compressor is pure Python, about 100 KB a second per core; packing a large archive takes minutes.

## Tests

```sh
python -m unittest discover -s tests
```

The tests make their own small files and need no game. Real games are checked with `verify`.
