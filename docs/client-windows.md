# The Windows client

How to use the Windows client: one program file, `Krolmeister-0.35.14-windows.exe`, from this repository's Releases page
on GitHub (built from source, it is in `builds/windows/`; see [engine.md](engine.md)). It needs nothing beside it and
nothing installed. It plays games in the classic view with a keyboard and mouse.

## Starting

Run the program. It opens on a window with:

- **Games:** the games you have played or added, with each one's package path.
- **Open game package...:** adds a `.krolpkg` file to the list: a supported game's package, or a NEO game's
  ([neo-package-format.md](spec/neo-package-format.md)) in the MONO and NEO flavors. A NEO game keeps only the games
  saved in it, in its file of saves as any game's.
- **Remove from list:** takes the chosen game off the list. The package and its saved games stay where they are.
- **Saved games of the chosen game:** where its saves go, with **Beside the package** and **Elsewhere...**, and **Clear
  saved state...**, for a game stuck where it opens. From the game's file of saves it removes only what takes the game
  back, as it opens, to where it was last left, after a confirmation that names it: Krolmeister's kept progress (games 1
  to 18 and the earliest form of the engine). The scripted games (19 to 32, 01R, the Dossier games) begin at their own
  start with nobody playing each time they are opened, so for them there is nothing to clear; their saved games stay.
- **Bonus Edition Content for the chosen game:** "As for all games", "On" or "Off".
- **Settings...**, **Play** and **Close**, and the version in small type.

Double-click a game, or choose it and press **Play**. `Krolmeister.exe PACKAGE` on a command line goes straight into
a game.

## While playing

- **Alt+Enter** or **F11** changes between full screen and a window.
- The game's own menu leaves the game, as in the original; closing the window does too. In Shadow at the Water's Edge,
  leaving either way first asks whether to save, as the original does, if anything has happened since the last save.
- A game's own option of full screen or a window (Shadow at the Water's Edge has one) switches the window as Alt+Enter
  does.
- Your saves are written whenever something new is in them and when the game is left.

## Settings

| Setting | Choices |
|---|---|
| Full screen | On or off (Alt+Enter changes it while playing) |
| Window size | Fitted to the screen, or one, two or three times the game's own size |
| Smooth the picture when it is enlarged | On or off |
| Sound | On or off |
| Pointer | The game's own, or the system's |
| Saved games, unless chosen otherwise for a game | Beside the game's package, or in a folder you choose |
| Bonus Edition Content in all games | On (the default) or off; a game's own choice in the main window takes its place |
| Text in all games | Original (the default), Smoothed, or Native resolution (the letters drawn again at the window's resolution, so they stay sharp when the picture is enlarged); a game's own choice in the main window ("As for all games", "Original", "Smoothed", "Native resolution") takes its place. Takes effect when a game is begun |
| When Krolmeister is in the background | Pause the game (the default), Pause the sound only, or Keep playing: while the window is without the focus or made small |

Settings are kept in `%APPDATA%\Krolmeister\krolmeister.ini`.

## Saved games

By default a game's saves go into one file beside its package, `NAME.krolsave`. You can choose another place and
name for one game (in the main window) or for all (in Settings). It is the same format as the browser client's, so
a game saved in one goes on in the other.

While a game is played its saves are worked on in `%LOCALAPPDATA%\Krolmeister\work\`, and packed into the file as
they change and when the game is left.

## For testing

```powershell
.\Krolmeister.exe --play PACKAGE SECONDS --shot FILE.png [--saves FOLDER]
```

runs a game unseen for so long and keeps its last picture. Only a build with the test tools (KROL_TEST_TOOLS) has
it; a client for players does not.

## Known limits

- The Windows client takes the classic view, keyboard and mouse only.
- The client has been run mostly by its test mode; play by hand has been limited.
