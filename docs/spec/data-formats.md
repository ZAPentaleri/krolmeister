# The games' data formats

The games' own file formats, for developers: archives, compression, chunk files, pictures, sound, video, fonts and
text tables. Everything here is read by the core (`core/src/`) and, for archives and chunk files, read and written byte
for byte by the extractor (`krolmeister-extract/`). Offsets are in bytes; numbers are little-endian unless stated.

## Finding a resource by name

Resources are found by name, with ASCII case ignored (`core/src/game/resources.cpp`):

1. every archive under `ciftree/` (`*.dat`, `*.cal`) is indexed, the main archive (`ciftree.dat`) last, so that its
   entries win over another archive's of the same name;
2. every standalone CIF file under `ciftree/` is indexed under its file name without its ending, and wins over
   every archive;
3. videos are found in `video/` and sounds in `sound/` by file name without its ending.

An empty name finds nothing (one game's archive has an entry with no name). A "loose" file (an interactive film's
`.iv` place list) is looked for in `ciftree/` by its whole file name. Where two archives hold entries of one name, a
caller may ask for one archive by its file name (`pui_default` for `PUI_Default.dat`).

## CIF trees: hashed archives (versions 2.0 to 2.3)

Used by every chunk game. Magic `CIF TREE WayneSikes` (2.0, 2.1) or `CIF TREE HerInteractive` (2.2, 2.3).

| Offset | Size | Field |
|---|---|---|
| 0 | 24 | Magic, NUL-padded (bytes after the NUL are kept by the extractor) |
| 24 | 2 | Major version (2) |
| 26 | 2 | Minor version (0 to 3) |
| 28 | 2 | Entry count |
| 30 | 2 | Flags (not in 2.0) |
| 32 (30 in 2.0) | 2048 | Hash table: 1024 × u16, the first entry of each bucket, 0xFFFF for none |
| then | count × 94 (38 in 2.0) | Info records |
| then | — | Payloads, in record order, each straight after the one before |

Info record, versions 2.1 to 2.3 (94 bytes):

| Offset | Size | Field |
|---|---|---|
| 0 | 33 | Name, NUL-padded |
| 33 | 2 | Index (normally the record's own number) |
| 35 | 4 | Offset of the stored payload in the file |
| 39 | 2 | Next entry in the same hash bucket, 0xFFFF for none |
| 41 | 16 | Source rectangle (4 × s32): where the picture sits in its source image |
| 57 | 16 | Destination rectangle (4 × s32): where it is shown |
| 73 | 2 | Width |
| 75 | 2 | Pitch (bytes per row) |
| 77 | 2 | Height |
| 79 | 1 | Depth in bits (16, 24, 32) |
| 80 | 1 | Compression kind |
| 81 | 4 | Unpacked size |
| 85 | 4 | A second size (usually 0) |
| 89 | 4 | Stored size |
| 93 | 1 | Type: 2 image, 3 script (a chunk file), 4 overlay marker (no data), 6 an animation sheet |

Version 2.0's record (38 bytes): name[9], u16 index, u16 width, u16 pitch, u16 height, u8 depth, u8 compression,
u32 offset, u32 unpacked size, u32 second size, u32 stored size, u8 type, u16 next. It has no rectangles.

Hash buckets are, in the games seen, the sum of the name's bytes modulo 1024, with each chain in entry order; the
extractor keeps any other arrangement as found. The engine finds entries through its own index and never uses the
hash.

A payload is LZSS-compressed (below) unless its stored size equals its unpacked size and it is not a valid stream of
that length, in which case it is stored raw. An entry with both sizes zero has no data.

Images in trees before 2.3 are bare pixel rows, top to bottom, described by the record: 16 bits per pixel as
little-endian words with five bits each of red, green and blue from the high end (top bit unused); 24 bits as blue,
green, red; 32 bits as blue, green, red, alpha. Version 2.3 trees hold images as uncompressed true-color TGA.

## CIF trees: flat archives (version 3)

Used by the scripted games. The file begins with a 28-byte magic, `CIF FILE HerInteractive\0` and the bytes
`03 00 00 00`. Then whole standalone CIF files of version 3 (below), one after another; then a u32 entry count; a
table of entries, each a NUL-padded name followed by a u32 offset (the name's width is the table's size divided by the
count, less 4); and last a u32 that is the table's size plus 4. Bytes after an entry's body and before the next are
kept by the extractor.

## Standalone CIF files

A `*.cif` file holds one entry and overrides an archive entry of the same name.

- **Version 2**: magic[24] (`CIF FILE WayneSikes` or `CIF FILE HerInteractive`), u16 major, u16 minor, then the info
  record's fields from the source rectangle on (source and destination rectangles, width, pitch, height, depth,
  compression, unpacked size, second size, stored size, type), then the LZSS payload.
- **Version 3**: the 28-byte flat magic, then five u32 (type, three numbers kept as found, body size), then the raw
  body. For pictures the body is PNG.

## LZSS

The compression of CIF payloads and AVF frames is Haruhiko Okumura's 1989 LZSS with one change:

- a 4096-byte ring buffer filled with spaces, written from position 4078;
- a flag byte is read before every eight items, its bits taken lowest first: a set bit is a literal byte (written
  out and into the ring); a clear bit is a match of two bytes, `lo` and `hi`: position `lo | ((hi & 0xF0) << 4)`,
  length `(hi & 0x0F) + 3`, copied from the ring one byte at a time (so a match may overlap what it writes);
- **the change**: every byte of the compressed stream has a running counter added to it. Byte number *i* of the
  stream is stored as `(plain + i) mod 256`; to decode, subtract `i mod 256` from byte *i* first.

The extractor's compressor ports Okumura's encoder exactly, binary search trees included, so that repacked archives
are byte-identical to the originals.

## Chunk files

Boot data, scenes, text tables and fonts of the chunk games are chunk files, laid out like IFF with big-endian sizes:

```text
"DATA" <u32 BE size> <4-byte form id> { <4-byte tag> <u32 BE size> <data> [one pad byte if size is odd] }*
```

A chunk whose tag is `DATA` holds a nested form (its data begins with a form id). The engine reads a file into a flat
list of chunks in order, nested forms opened in place, with each tag's trailing spaces and NULs removed
(`parseChunks`, `core/src/game/data.cpp`). Later games wrap each scene in an outer form holding an `EVNT` chunk and a
nested scene form. What each chunk holds is in [chunk-engine.md](chunk-engine.md).

### Text tables

The autotext file and the conversation text file named in the boot summary are chunk files. Each chunk holds a
u16 count and that many entries: a key (name[33]), a u16 size, and the text in a field of that size whose
NUL-separated pieces are joined. Keys are compared with case ignored. A key may be looked up from any record that
names a text, and a sound's name is the key of its words.

### Fonts

The font file named in the boot summary is a chunk file whose `FONT` chunks hold one or more fonts of 2,035 bytes
each:

| Size | Field |
|---|---|
| 33 | The name of the picture holding the letters |
| 30 | A description |
| 8 | Where the first color's letters are (always the picture's start) |
| 4, 4 | Where the second color's letters are, from the first's (x, y) |
| 2 | The width of a space |
| 2 | Spacing between letters (signed) |
| 56 × 2 | The first glyph of each character class |
| 115 × 16 | Every glyph's rectangle in the picture |

Character classes, by their place in the table: 0 capitals A to Z, 1 small letters a to z, 2 digits 0 to 9, then
one glyph each for `. , = : - ? ! % & * ( ) +`, the apostrophe (which also serves `"`, the backquote and the curly
quotes 0x91 to 0x94), `; /`, then `_` at 46, `#` at 49, `$ < > { }` at 50 to 54. A character with no glyph is not
drawn.

## Pictures

A picture entry is decoded by its content: PNG (by its signature, via stb_image), TGA (type 2, 16, 24 or 32 bits,
bottom-up unless its descriptor says top-down; the pixels follow the header and the ID field whose length is the first
byte, which most of The White Wolf of Icicle Creek's pictures fill with a name), or bare pixel rows described by the
entry (above). Pure green (0, 255, 0), compared as 16-bit color as the originals compare it, is the see-through key
color of every picture drawn keyed. See [media-and-output.md](media-and-output.md).

## Sound: HIS

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | `HIS\0` |
| 4 | 4 | Version |
| 8 | 16 | WAVEFORMAT: format tag, channels, sample rate, byte rate, block align, bits per sample |
| 24 | 4 | The sound's size as PCM, in bytes |
| 28 | 2 | Codec: 1 raw PCM, 2 Ogg Vorbis |
| 30 | — | The sound data; some builds put two bytes before it |

The form of Secrets Can Kill, `Her Interactive Sound\x1a`, is a WAV file whose first 22 bytes were overwritten
with that text: u16 channels at 22, u32 rate at 24, u32 (file length less 8) at 28, u16 block align at 32, u16 bits at
34, then `data`, a u32 size and the samples (8-bit samples unsigned). Bytes after the samples are ignored.

The engine decodes PCM directly and Ogg Vorbis with stb_vorbis, into 16-bit interleaved samples at the file's rate
(each decoded value times 32768, rounded to nearest, held to the 16-bit range).

## Video: AVF 2.0

Magic `AVF WayneSikes` or `AVF HerInter`, NUL-terminated in 16 bytes.

| Offset | Size | Field |
|---|---|---|
| 16 | 4 | Format: u16 major (2), u16 minor (0) |
| 20 | 1 | Not used |
| 21 | 2 | Frame count |
| 23 | 2 | Width |
| 25 | 2 | Height |
| 27 | 1 | Bits per pixel (16) |
| 28 | 4 | Frame time in milliseconds |
| 32 | 1 | Compression: 1 none, 2 LZSS |
| 33 | 19 × count | Frames: u16 index, u32 offset, u32 stored size, u32 unpacked size, u8 type, u32 not used |

A frame of type 0 is a whole picture (16-bit pixels as above). Any other type patches the picture before it, with
commands whose offsets and lengths count pixels:

| Command | Followed by | Effect |
|---|---|---|
| `0x20` | u32 at, u32 length, then length pixels | Copy the pixels to `at` |
| `0x40` | one pixel (2 bytes), u32 at, u32 length | Fill `length` pixels from `at` with it |
| `0x80` | u8 length, u32 count, length pixels, then count × u32 at | Stamp the block at each place |

A frame of stored size 0 repeats the picture before it. Going backward restarts from the first frame.

## Video: Bink and Bink 2

The engine decodes both with its own decoders, written from the public descriptions of the formats and using no
other library:

- **Bink** (files beginning `BIK`), revision i, with or without a transparency plane (`core/src/media/bink1.cpp`), and
  its first sound track when coded with the cosine transform. A picture is three planes (brightness, and two of color at
  half size), coded in 8×8 blocks, with what each row of blocks needs read ahead into nine separately coded lists.
- **Bink 2** (files beginning `KB2`), revisions f and g (`core/src/media/bink2.cpp`). Three planes and an optional
  transparency plane, coded in 32×32 squares in two bands; each square coded afresh, unchanged, moved, or moved and
  corrected; f uses a floating-point transform, g a whole-number one.

Seeking goes back to the nearest key frame before the frame asked for. A video's file is identified by its first
bytes (`openVideo`).

## Interactive film place lists

A film whose places can be clicked as it plays has a list of places per frame:

- **Games 10, 11 and 13** (`NAME.iv`, a loose file): the clip's name (name[33]), u32 frame count, then per frame: u16
  frame, u16 place count, u8 whether the rest of the picture is a "miss" place, s16 that place's flag set, s16 its
  pointer, then per place: s32 set, rect, s16 flag, s16 pointer.
- **Game 14** (`IVDataHI`, kept in the archive under the bare name): strings are a length in 7-bit groups (low
  group first, high bit set while more follow) and that many bytes. The tag `IVDataHI`, s32 1, s32 1, s32 set count,
  then each set's name and an s32 old number; s32 last frame; then frames until the last: s32 frame, s32 place count,
  and per place s32 set and rect. A place's rectangle is in the scene's own coordinates. Sets are matched to the
  record's sets by name.

## Talk sheets (games 15 and 16)

A conversation line's pictures are an archive entry under the line's sound name, beginning `XSHEET`. The header is
238 bytes: u16 frame count at 34; names (name[33]) at 38, the second the head's film; two rectangles at 170, the
body's place and the head's; u16 milliseconds a frame at 234. The head's film is shown frame by frame with the line.

- **Game 15** (The Creature of Kapu Cave): the first name is the body's picture archive; each frame is 140 bytes,
  room for four names, of which the first is the body's picture (drawn where its archive places it).
- **Game 16** (The White Wolf of Icicle Creek): the first name is the body's film; each frame is 24 bytes, the
  first an s32 frame of the body's film.

Earlier games' sheets (games 12 to 14) name four pictures a frame, after their picture archives' names.

## Compiled Lua

The scripted games' logic is Lua 5.1 bytecode (entries beginning `\x1bLua`, version byte 0x51). The engine's Lua is
5.1.5 with marked changes so that it loads these chunks as the games built them and uses the shared math (see
[scripted-engine.md](scripted-engine.md)).
