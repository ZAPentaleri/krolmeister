# The browser client

How to use the browser client, a web page that plays a package from your computer, and the other builds of the page. The
page is `Krolmeister-0.35.12-web.html`, from this repository's Releases page on GitHub (built from source, it is in
`builds/web/`; see [engine.md](engine.md)). It is one file, about 12 MB, with the engine inside it, and it works opened
straight from the disk, with no server. The package is read where it lies; nothing is uploaded and nothing is sent
anywhere.

It plays games in the classic view with a keyboard and mouse.

## Starting

1. Open the file in a browser (Chrome, Edge, Firefox or Safari).
2. Press **Choose a game package** and pick a `.krolpkg` file. In Chrome and Edge you can instead press **Choose a
   folder of games** and pick a folder; its packages are listed to choose from.

## Saved games

By default the browser keeps each game's saves in its own storage for this page. Beside that:

- In Chrome and Edge, saves can be kept in a file of your choosing (**Keep them in a file I choose**), or, with a
  folder of games, beside each package as `NAME.krolsave`. The file is read when the game is opened and written as
  the game goes.
- In Firefox and Safari, **Load saved games from a file** reads such a file for the next game opened, and
  **Download the saved games** saves the latest.

`NAME.krolsave` is the same format as the Windows client's, so a game saved in one goes on in the other. A file
holds the saves of one package, which it names: opening another package with it is refused, and the saves are then
kept in the browser until another file is chosen.

Clearing the browser's data for the page clears the saves it keeps itself; files you chose are not touched.

Each game's row of settings has **Clear saved state**, for a game stuck where it opens. When the game is next opened,
before it starts, it removes only what takes the game back, as it opens, to where it was last left, after a confirmation
that names it: Krolmeister's kept progress (games 1 to 18 and the earliest form of the engine). The scripted games (19
to 32, 01R, the Dossier games) begin at their own start with nobody playing each time they are opened, so for them there
is nothing to clear; their saved games stay. The change reaches a file of yours with the next saves written.

## Bonus Edition Content

The start screen has **Bonus Edition Content in all games** (on by default) and, for each game opened before, a
choice of "As for all games", "On" or "Off". The choice takes effect when a game is begun. These choices are kept by
the browser for the page; if its storage is unavailable (a private window, for one), they last only while the page
is open.

## Text

The start screen has **Text in all games**: *Original* (the default), the games draw their text as the originals did;
*Smoothed*, letters with soft edges at every size; or *Native resolution*, the same words in the same places drawn at
the screen's own resolution (the picture's size on the page times the device's pixel ratio), so that they stay sharp
when the picture is enlarged. Each game opened before can follow that or have its own. The choice takes effect when a
game is begun, and is kept by the browser as the choices above are.

## Keys

The games take their keys as in the originals. A browser keeps some key combinations for itself, though, and never
passes them to the page: Ctrl+Shift+Tab, which turns on the makers' developer or cheat mode in many of the games, is
one. In Chrome and Edge the page asks for those keys while a game is played (keyboard lock), which the browser grants
only while the page is shown full screen. Outside full screen, and in browsers without keyboard lock (Firefox,
Safari), the developer and cheat modes cannot be reached in the browser client; the Windows client has them.

## In the background

**When Krolmeister is in the background** (on the start screen): *Pause the game* (the default), *Pause the sound
only*, or *Keep playing*, while the page is out of sight or the browser is not the window in front. Kept
by the browser as the choices above are.

## Serving it instead

The same page can be served from the build folder, to this computer only:

```sh
python krolmeister-emu/platforms/web/serve.py
```

then open `http://127.0.0.1:8765/`.

## The authoring player

The NEO editor plays a game in the authoring player: the same page, NEO only, with the editor's link to the game
playing (its inspector, breakpoints, jumps, snapshots and hot reload). Build it with
`python krolmeister-emu/tools/build_clients.py web-authoring` and serve it with
`python krolmeister-emu/platforms/web/serve.py --authoring`, at `http://127.0.0.1:8765/`, the address the editor
opens by default. It is for making games, never a release for players: no build for players has the link.

## The web site's player

The project's web site carries the same page, in its folder `play/` (the **Play in your browser** link at the top of
the [README](../README.md)): it plays every package
the downloaded page plays, chosen from your own computer, as well as the demos and the NEO editor's **Play**. The
package is read where it lies, as with the downloaded page: the browser reads only the parts of the file the game
asks for, so a package of 1 GB or more is neither copied into memory nor uploaded. Saves are kept by the browser for
the site, as above.

It is a lighter build to load: it has no data file. The typefaces the games draw in are fetched as the first game
opens, and the engine and the typefaces are fetched from gzip copies where the browser can unpack them. Build it with
`python krolmeister-emu/tools/build_clients.py web-site`. A package can also be opened by its address,
`?package=ADDRESS`, but only from the page's own server; such a package is fetched whole, so the address is for small
packages like the demos.

In its folder `neo/` is the NEO player, the same page with NEO alone, from which the NEO editor's **Export** makes a
game's own site.

The site itself is in `site/`: `python site/preview.py` assembles it (front page, player, editor, demos) and serves
it at `http://127.0.0.1:8770/`; `.github/workflows/pages.yml` builds and publishes it on each push to `main`.

## Known limits

- The browser client takes the classic view, keyboard and mouse only. A touch screen may work as a mouse does, but
  nothing is built for touch.
- There is no control on the page to leave or pause a game other than the game's own menu, and no full-screen
  button.
- Play by hand in a browser window has been limited; most checks of the page are automated.
