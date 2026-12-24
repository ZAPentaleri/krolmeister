# The Android client

How to install and use the Android client, the Krolmeister app for Android 9 and later, and how to build it. It keeps a
library of your packages and plays them with touch, or with a mouse and keyboard if one is connected. It is the MONO
flavor: it plays the packages made from the original games and NEO games
([neo-package-format.md](spec/neo-package-format.md)) alike.

## Installing

Download `Krolmeister-0.35.18-android.apk` from this repository's Releases page on GitHub (built from source, it is in
`builds/android/`; see [Building](#building)) and install it (allow installing from that source when Android asks). It
is the signed release build, for 64-bit ARM devices. A `Krolmeister-X.Y.Z-android-debug.apk` beside it, when there is
one, is a build for tests only (see [Building](#building)); it cannot be installed over the release, nor the release
over it, without uninstalling first, which removes the app's saves.

## Adding games

1. Make a package on your computer with the packager (see [packager.md](packager.md)).
2. Copy the `.krolpkg` file to the phone or tablet, anywhere you can reach in its Files app.
3. In the app, choose **Add game package** and pick the file, or several at once (long-press one file, then tap the
   others). Each package is read where it lies and is not copied.

Adding only puts a game in the library: nothing starts. A single game added is noted briefly; for several, a list
says which were added, which were in the library already (left as they were) and which could not be added, and why.
Tap a game in the library to play it.

The library lists your games in the order of their numbers (`#11`, `D.1`). A NEO game is listed by its own title,
with its icon in place of a number, before the numbered games. Long-press a game to remove it from the
library; the file itself stays. If a package is moved or deleted, its game is shown as missing and can be located
again.

A package the engine cannot play can still be opened to browse its **Archives**, **Sounds** and **Videos**: tap a
picture to view it, a sound to play it, a video to watch it.

## The two views

The modern view is off until **Modern view (experimental)** is turned on in the settings. Until then every game is
played in the classic view, and neither the library's view switch nor the control that changes the view is shown.
The library's switch appears as soon as the setting is turned on, and goes again as soon as it is turned off.

- **Classic view** (the default): the game as it was, with its own interface and menus, and the app's controls
  around or over it.
- **Modern view** (experimental): the same game adapted to a phone, with the app's own menu (Continue, Second chance,
  New game, Saved games, Settings, Credits, Leave the game), captions drawn in the app's type, and marks over what can
  be touched. The games after The Creature of Kapu Cave get squarer controls on plain black, with drawn icons in the
  manner of their own bars (a leather rucksack, a leather-bound notebook and pen, a clipboard and pencil, a smartphone
  of about 2010). The earlier games' phone is a handset of their own time (a flip phone; the Hardy brothers' candybar,
  and their controls' wooden faces, which the engine names as the look to use). Where the game keeps money, its control
  is always on the bar with the amount written on it; it does what the game's own money button does, or nothing where
  the game has none. By default captions are written in the game's own colors, each shifted to the nearest color of one
  shared palette, so that every game's captions look alike. Every game's words reach the app in one form (the facts'
  `captions`, [modern-ui-interface.md](modern-ui-interface.md)): words the game's own captions setting would take away
  are drawn only with the app's captions on; notes, conversation lines the game always writes, and the replies always.
  The games' own Menu and Help buttons are not shown in this view. In their place, in every game, are the later games'
  own Options (a gear; the settings), Load (a manila folder; opens straight to the saved games) and Save (a floppy disk;
  keeps the game as "Quick Save", over the last one, and play goes on) at the head of the bar, and Quit (a red power
  mark; asks first if the game would be lost unsaved) at its end. Load, Save and Quit work whenever the game's own menu
  could be opened. The full menu opens with the device's Back during play (Back again returns to the game) or the
  keyboard's Escape.

The Dossier games (Lights, Camera, Curses! and Resorting to Danger) are played in the classic view only. Of the
scripted games, Trail of the Twister, Shadow at the Water's Edge, The Captive Curse, Alibi in Ashes and Secrets Can
Kill Remastered have the modern view too: the scene alone, the app's controls for
the inventory, journal, task list and phone, the app's menu for saving and loading, and the game's own panels
inside the scene. A scripted game changes view where it stands, as it keeps nothing of a game in play when the
screen is built afresh. The Haunting of Castle Malloy, Ransom of the Seven Ships, Warnings at Waverly Academy and games
26 to 32 offer the modern view as well (games 26 to 32 keep the whole screen as the game draws
it, with the app's controls beside it).

The modern view's controls follow the game's own: each of the game's buttons, dialogs and counters is reported by its
role in one vocabulary shared by every game (see [modern-ui-interface.md](modern-ui-interface.md)), shown, hidden,
enabled and disabled as the original does, and the money appears only once the game shows it.

## NEO games

A NEO game's package (a `.krolpkg` whose manifest has the format `krolmeister-neo`) is added and opened as any other. It
is shown in the classic view only, whatever the view setting: the whole of its screen, scaled to fit the device with its
own proportions kept and black beside it. Touch reaches it as it reaches the other games (the table below): a tap
clicks; a press held still or moved is the left button held, so the game's drags, holds and slides work by touch; two
fingers together are a right click; the pad and the mouse buttons work as for any game. A real mouse, its wheel and a
keyboard work as themselves; the app's keyboard button shows for every NEO game, and its arrow keys when they are set to
always show. A NEO game keeps only the games saved in it; the app keeps no progress of its own for it, so **Clear saved
state** finds nothing to clear, and the game's saved games stay.

## Controls

The games expect a mouse and, in places, a keyboard. The app turns touch into that:

| On the screen | What the game sees |
|---|---|
| Tap the picture | The pointer goes there and clicks. On the next frame it settles two game pixels beside the point, as a mouse never lands without moving, and the click follows a frame later, so a game that tells what is under the pointer by its movement sees the right thing |
| Press the picture, move, lift | A drag with the left button held |
| Two fingers on the picture together, then lift | A right click between them |
| A finger on the steering pad | The pointer moves with no button held, so you can see what it points at |
| A finger on a mouse button | That button is held while the finger is down; steer with the other hand to drag |

The steering pad sits in one bottom corner and the two mouse buttons in the other. Three small buttons above the pad
switch how it steers: a **trackpad** (the pointer moves as far as the finger does), an **absolute pad** (the pad
stands for the whole picture, or, while the game holds the pointer to a part of it, for that part), or a **thumbstick** (push further to move faster). While a puzzle follows the
pointer across a width of its own, a **pointer slider** shows above the pad for it.

The app's other buttons are pause, settings, swap sides, keyboard, and the arrow keys. The keyboard and arrows show
when the game asks for them or when the game is known to use them; each can be set to always or never. In the games
whose originals move the view by the arrow keys (Secrets Can Kill and Stay Tuned for Danger), the arrows also show as
**scroll arrows** while the game is played: only those for the ways the view can turn or scroll just then, each step
one of the arrow keys' steps. In the modern view the same scenes **scroll by holding and dragging** on the picture.

**A real mouse and keyboard** work as themselves: hovering, both buttons, the arrow keys and typing. While a mouse
is in use the pad and mouse buttons step aside.

## Settings

Open **Settings** from the library, or from the button in a game. From a game you see that view's settings; from
the library, both views' on two tabs.

| Section | What it holds |
|---|---|
| View | Whether the modern view can be chosen (off at first), and, once it can, classic or modern |
| Sound and captions (modern view) | Voice, music and effects levels and captions, for all games or for one game on its own |
| The view, Captions, Marks over what can be touched, Keyboard shortcuts (modern view) | How the modern view lays out the picture, draws captions and marks things |
| Pointer | How long the game's pointer stays after it is used |
| Steering pad | Its starting mode, speeds and side |
| Controls drawn over the picture, Which controls show, Where the controls sit | How the controls look and where (classic view) |
| Typing | When the on-screen keyboard shows |
| Bonus Edition Content | On or off for all games; opened from a game, also "As for all games", "On" or "Off" for that game. Takes effect when a game is begun |
| Text | Original (the default), Smoothed, or Native resolution (the letters drawn again at the screen's resolution, so they stay sharp when the picture is enlarged) for all games; opened from a game, also "As for all games" or one of the three for that game. Takes effect at once |
| When Krolmeister is in the background | Pause the game (the default), Pause the sound only, or Keep playing (the game goes on without its screen) while another app is in front |

In the classic view, a game's own sound, caption and text-size options are set from the game's own menu, as in the
original, and the app keeps them for each game.

## Saved games

The app keeps each game's saves in its own storage: the game as it was when you left it (offered as Continue Game),
the games you save by name on the game's own Load & Save screen, and the second chance. Uninstalling the app removes
them.

A long press on a game in the library offers **Clear saved state**, for a game stuck where it opens. It removes only
what takes the game back, as it opens, to where it was last left, after a confirmation that names it: Krolmeister's kept
progress (games 1 to 18 and the earliest form of the engine). The scripted games (19 to 32, 01R, the Dossier games)
begin at their own start with nobody playing each time they are opened, so for them there is nothing to clear; their
saved games stay. Kept progress that cannot be read is set aside, and the game starts new.

## Building

From the repository folder: `python krolmeister-emu/tools/build_clients.py android` raises the shared version once and
builds the signed release, `builds/android/Krolmeister-X.Y.Z-android.apk` (`builds/` is beside the repository folder).
With `--android-debug` the debug build is made beside it. `build_clients.py android --scratch FOLDER` makes both at the
current version, not raised, into FOLDER, for a trial.

The release build:

- is signed with the project's release key. Gradle reads a properties file outside the repository (`storeFile`,
  `storePassword`, `keyAlias`, `keyPassword`), named by the environment's `KROL_SIGNING_PROPS` or, failing that, by
  the Gradle property `krolSigningProps` (for example in the Gradle user home's `gradle.properties`). Without one, a
  release build stops with a message; it is never left unsigned. Nothing in the repository holds the key, its
  password or the path to them.
- has the test tools left out (`KROL_TEST_TOOLS` off) and 64-bit ARM only.
- is shrunk by R8; the native bridge's class and its native methods keep their names
  (`platforms/android/app/proguard-rules.pro`), as the native library finds them by name.

The debug build is for tests (`-PkrolTestTools=true` adds the test tools and the emulator's x86_64).
Both are MONO: the Android CMake file leaves the core's `KROL_EMULATION` and `KROL_NEO` on.

### Flavors

The app is built in one of the three flavors by Gradle's `-PkrolFlavor`: `MONO` (the default), `EMU` (the
emulation engines alone) or `NEO` (NEO alone). One set of sources serves all three, with the flavor's switches:

| Flavor | Application id | Builds | Native library | App code |
|---|---|---|---|---|
| MONO | `net.zoetrophy.krolmeister` | `builds/android/Krolmeister-X.Y.Z-android.apk` | both sides | all |
| EMU | `net.zoetrophy.krolmeister.emu` | `builds/android-emu/Krolmeister-X.Y.Z-android-emu.apk` | the emulation engines alone (`-DKROL_NEO=OFF`) | all |
| NEO | `net.zoetrophy.krolmeister.neo` | `builds/android-neo/Krolmeister-X.Y.Z-android-neo.apk` (`build_clients.py android-neo`) | NEO alone (`-DKROL_EMULATION=OFF`) | the original games' parts never reached |

Each flavor builds in its own folder (`build-dirs/android`, `android-emu`, `android-neo`), so the three can be built
in turn without rebuilding each other. In the NEO flavor the bridge (`game_bridge.cpp`, `jni_bridge.cpp`) builds with
`KROL_EMULATION` off: every function the app calls is still there, and what only the emulation engines answer (the
set-up page, the modern view, kept progress, the automatic player, the package browser's readers) answers nothing.
The app's own code asks `BuildConfig.KROL_EMULATION`: the modern view and its switch, the "Which view" settings and the
automatic player are never reached, and the package browser is left out of the manifest
(`app/src/neo-flavor/AndroidManifest.xml`), so R8 leaves all of it out of the release build (a debug build, not
shrunk, still carries that code, unreached). A game's own app (`neo_export.py android`) is the NEO flavor.
`krolmeister-emu/tools/check_flavors.py` proves a build's flavor: `--neo` that a build has NEO and nothing of the
emulation engines (in an Android release, nothing of the app's code for the original games either), `--emu` the
reverse, `--mono` that both are found. `build_clients.py` runs it on every NEO build it makes.

`build_clients.py android-neo --scratch FOLDER --debug-only` makes a trial NEO debug build at the current version, not
raised, without the release key.

The release key is the app's identity: every later version must be signed with the same key to install over an
earlier one. Keep the keystore and its password backed up away from the build machine.

## Known limits

- The modern view is experimental.
- How the controls feel in the hand has been tried mostly on the emulator.
- A copy the packager cannot identify is packaged, but only its files can be browsed; see the Games table in
  [krolmeister-engine/README.md](../krolmeister-engine/README.md#games) for the games that are played.
