# Input and presentation

How the pointer and keys reach the engines, how touch is turned into a mouse, and how the classic view and the
modern view present a game; for developers.

## What the engines take

Both engines know only a pointer with two buttons and a keyboard.

- **The pointer**: a position in screen pixels (of the game's 640×480, 800×600 or 1024×768 frame) and which buttons are
  down (left 1, right 2). With no button down the pointer is hovering. Clicks are worked out from the button's changes
  between frames: a press is a button going down, a click (release) one coming up.
- **Keys**, through the shared keyboard layer (`core/src/input/keyboard.h`): a platform hands over each key going down
  or up by the number Windows gives it (letters are their capitals 65 to 90, figures 48 to 57, F1 to F12 112 to 123;
  backspace 8, tab 9, enter 13, shift 16, control 17, escape 27, space 32, the arrows 37 to 40), with the character it
  types, and text typed by an input method or an on-screen keyboard. Turning a platform's own key numbers into
  Windows ones stays with each platform.
  - The chunk engine takes typed characters (Latin-1; 8 rubs out, 13 is Enter) only while something on screen wants
    typing, and only those the place being typed into takes (by what its font can write, and its own rule); and the
    four arrow keys while a record reads them; and the space bar where a record asks (the driving puzzle). A refused
    character while typing is wanted lets a platform offer a keyboard that can type it.
  - The scripted engine takes every key by its number, going down and up, and typed text ("\b" and "\n" within it).

The chunk engine tells the platform what it wants each frame: `wantsKeyboard()` with the screen area being typed into
and `typingChars()`, `wantsArrows()`, `wantsSpace()`. A platform shows its on-screen keyboard, arrows or space bar
while one is wanted; the picture slides up if the keyboard would cover the typing area, or shrinks to fit above it
when the whole picture is needed.

The scripted engine says when a record follows the pointer from side to side (`wantsSlider()`), and over what width
of the picture; a platform without a mouse shows a slider for it, and `slide(share)` puts the pointer that far along.

## Touch turned into a mouse

`core/src/input/touch.cpp`, which has no platform code and is tested without a game. The platform describes the screen
(the areas showing game content, each with the game pixels it stands for; a steering pad; a left and a right mouse
button area), passes every finger's down, move, up and cancel with times, and calls `tick` once a frame.

| On a touch screen | What the game gets |
|---|---|
| Tap on game content | The pointer goes there and clicks (the button held for a couple of frames, then let go) |
| Press, move, lift on game content | A drag with the left button held (a finger may wander 12 screen pixels and still tap) |
| A second finger within 120 ms of the first, both lifted | A right click midway between them |
| A finger on the steering pad | The pointer moves with no button held: as a trackpad (1.5 game pixels per unit of finger travel by default), as an absolute pad (the pad stands for the whole picture; a finger rolls as it lifts, so the pointer goes back to where it rested just before), or as a thumbstick (up to 500 game pixels a second at full deflection, with a dead zone of 15% of its reach) |
| A finger on a mouse button area | That button is held for as long as the finger is down |

The first finger to land owns the pointer until it lifts. The pointer is kept within the game's picture.

## The classic view

The whole frame as the original drew it, scaled to the window (aspect kept, with bars beside it). This is the only
view of the browser client and the Windows client, and of the Dossier games everywhere.

## The modern view (the Android client)

The same game, playing the same way, adapted to a phone. In a scripted game the engine reports the script's interface by
role and the app draws its own controls for it (see [modern-ui-interface.md](../modern-ui-interface.md)); games 26 to 32
keep the whole screen as the game draws it, with the app's controls beside it. In a chunk game the engine draws the
scene picture only (no bar, text box, inventory pop-up or question box); the platform draws those itself from the
engine's description of the moment (`presentationFacts`, see [chunk-engine.md](chunk-engine.md)) and acts through the
engine's calls (`pressBarButton`, `takeItem`, `choose`, `answerQuestion`, `menuDo`, `turnView`). The game's set-up page
is replaced by the platform's settings.

**The menu only when the classic view's would open.** The modern view's menu, its saved games and its quick
save, and Back or Escape opening the menu, act only while the classic view's own way into the game's menu would take a
click now (`Engine::gameMenuOpenable`; the scripted games' `KrolBoot.menuOpenable`): the bar's or frame's menu button
within reach and live, or in games 16 to 25 and 01R the strips' save button. Otherwise the menu is reported off, shown
switched off, and pressing it does nothing.

**Marks over what can be touched.** The engine tells, for each live place, what kind it is: a way to move (by the
pointer shape the place shows, which the package names as arrows and their directions), someone to speak to, or a
thing. The platform marks them. Scenes that are the face of a device (a screen, a telephone; named in the package)
get no marks.

**Outlines and shimmer** (`core/src/chunk/outline.h`, `outline.cpp`). A thing is known to the game only by a rectangle.
Its outline is traced exactly round the solid part of pictures placed in the scene inside that rectangle; otherwise it
is estimated from the scene's picture by telling what is in the rectangle from what surrounds it, with a confidence. An
estimate is used for the shimmer only from a confidence of 0.5; below that an oval is drawn. Outlines are worked out one
per frame so that entering a scene does not stall, and a place whose pictures keep changing (a clip over it) is given up
on. All of this is the project's own design.

**Shaped targets** (off unless asked for): where a thing's outline is trusted, a touch counts on the outline rather than
the rectangle, unless the shape would be smaller than a least size across and down.

**Captions.** Where the platform's captions cover rows of the scene picture, every way to move whose area lies more
than half within those rows is moved clear of them (up from captions along the bottom, down from captions along the
top), its mark with it.

Touch targets are changed only by general rules like these, never one control at a time.
