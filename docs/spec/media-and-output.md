# Pictures, text, sound and video

How the engines draw pictures, lay out and write text with its markup, mix sound and play video; for developers.

## Pictures and drawing

The engine composes every frame in software into a `Surface` (`core/src/game/gfx.h`): 32-bit pixels whose bytes in
memory are red, green, blue, alpha. The chunk engine's screen is 640×480 (800×600 in games 16 to 18), the scripted
engine's 800×600 (1024×768 in games 26 to 32). The client scales the finished picture to its window.

- **Keyed pictures.** The games mark see-through pixels with pure green. A picture drawn keyed has every pixel made
  transparent whose color, reduced to 16-bit color (5 bits red, 6 green, 5 blue), equals green's, as the originals
  compared on a 16-bit screen. A video frame's green comes out of its decoder a shade off, which this comparison
  absorbs. For keyed video frames the rim of plainly green pixels touching a transparent one (where the video's
  half-resolution color bleeds green into the subject's edge) is cleared too, twice over; never for still pictures.
- **Copying.** A part of a picture is copied to a place, clipped to an area: pixels of zero alpha are skipped, others
  blend by their alpha.
- **Darkening** an area by an amount from 0 to 255; **filling** an area with a color.
- **Decoded pictures are kept** for reuse: the chunk engine keeps the 24 most recent; the scripted engine keeps up to
  160 MB, since its scenes draw dozens of pictures every frame.
- **Moved drawing** (scripted engine): a part of a picture drawn into a rectangle that a 2D affine transform then
  moves (a point x, y goes to x·a + y·c + tx, x·b + y·d + ty), tinted by opacity, red, green and blue (255 leaves a
  channel as it is).
- **The scene at its own size** (scripted engine): what a scene draws goes into a picture of the scene's size, which is
  then laid on the frame enlarged by bilinear interpolation (each screen point sampled at its middle).
- **Captures** (scripted engine): a part of the screen kept as a picture under a new name (the phone's camera, a
  brush's strokes, save-list screenshots), at its size or resampled to a size, drawn and read by that name as any
  picture is.

## Text in the chunk games

Bitmap fonts (data-formats.md). `Fonts::wrap` splits a text into lines no wider than a width; the markup:

| Tag | Meaning |
|---|---|
| `<n>` | Break the line |
| `<c1>`, `<c0>` | The font's second color on, and off |
| `<fN>` | Change to font N |
| `<u>` | Underlining on, and the next `<u>` off |
| `<e>` | The end of the text |

Other tags (`<i>`, `<o>` and the like) are dropped. Color, font and underlining are carried in the wrapped lines as
marks `draw` and `width` understand. A line's height is that of the tallest font its letters are in. A character with
no glyph takes no room. Captions and replies use fonts 9 and 8 respectively where the game's text box settings name
them.

## Text in the scripted games

These games ask Windows for typefaces by name and carry none. The engine draws their text with open stand-ins kept in
`core/third_party/fonts` (each with its license), through stb_truetype, by kind (the family the game names in small
letters, then `-bold`, `-italic` or `-bolditalic`):

| Named | Stand-in | Width figure |
|---|---|---|
| Verdana | DejaVu Sans | 0.966 (bold 0.955) |
| Tahoma | Wine's Tahoma (italic: DejaVu Sans Condensed Oblique, 0.944, bold 0.952) | 1 |
| Arial | Arimo | 1 |
| Courier, Courier New | TeX Gyre Cursor | 1.059 (bold 1.19) |

A stand-in's letters are widened or narrowed by its figure (the named face's width of a passage of plain English over
the stand-in's, at the same line height), so that lines break where the original's do. A kind not given falls back to
its family's plain face, then to Verdana's. Text is drawn in a rectangle, aligned left, middle or right across and
top, middle or bottom down, wrapped at the rectangle's width or not, with an opacity and color.

## The mixer

`core/src/game/audio.h`. Sounds play on numbered channels; starting a sound on a channel replaces what was there.

- Each sound is decoded whole (16-bit, its own rate and channels) and kept; the chunk engine keeps the 8 most recent.
- `play(channel, sound, loops, volume)`: loops 0 repeats until stopped; volume 0 to 100.
- Mixing (`mix`, called from the platform's audio thread): every playing channel is stepped through its sound at
  `source rate / output rate` in 32.32 fixed point, nearest sample, mono doubled to both sides, and added with a gain
  of `(volume × kind volume / 100)² / 10000` in 1/256 steps (the games' volume scale is linear in loudness; squaring it
  gives a usable curve for linear sample scaling), clamped to 16 bits.
- That squared gain is the default law; an engine sets its own (`setLaw`, `setChannelLaw`). Games 3 to 18 use their
  sound layer's DirectSound buffer volume (kBuffer, `setBufferLaw`), and a film's own sound track there is played as
  their Bink library plays it (kBinkTrack: the track's Bink volume word, `setTrackWord`).
- Each channel may belong to one of three kinds (voice, music, effects), each with a loudness the player sets; a
  channel of no kind plays in full.
- `holdBelow(n)`: every channel below n is held where it is, silent, until let go (the game's sounds while one of its
  screens is in front).
- `positionMs(channel)`: how far a sound has played (a conversation's speech pictures follow it).
- In fast tests every sound is a silent one of the same length, decoded once at a thousand samples a second.

## Video

`openVideo` judges a file by its first bytes: AVF, Bink or Bink 2 (data-formats.md). A video gives its size, frame
count, frame time and any frame as a picture; decoding in order is fastest. A film's sound track is decoded whole when
the film is opened and played on the mixer. While a film that leads to another scene plays, the next scene's first film
is opened and its sound decoded on another thread, so that the join does not stall (not in the browser build).

A film's frame is shown by time: frame = elapsed time / frame time. A film's last frame is held on the screen past
its record's end (chunk-engine.md).
