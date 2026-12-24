// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

/**
 * Entry points into the native engine library.
 *
 * Every call may throw [RuntimeException] carrying a message from the engine.
 * Handles returned by the open functions must be closed with the matching close function.
 */
object NativeEngine {
    init {
        System.loadLibrary("krolmeister")
    }

    external fun version(): String

    /** Opens a game package. Takes ownership of [fd] and closes it with the package. */
    external fun openPackage(fd: Int): Long
    external fun closePackage(handle: Long)

    /** Returns id, title, series number, year and canonical number ("" if the package gives none). */
    external fun gameInfo(handle: Long): Array<String>

    /** The game's icon the package names (a NEO game's), as ARGB pixels, its width and height written into [outSize]; null if none. */
    external fun packageIcon(handle: Long, outSize: IntArray): IntArray?

    /**
     * Clear saved state (DD-035): what in the game's [folder] of saves takes it back to where it was last left, as
     * kind and name ("" kind when nothing does; see LuaGame::KeptState); with [remove], those files are removed too.
     */
    external fun keptState(handle: Long, folder: String, remove: Boolean): Array<String>

    /** Paths of the files directly inside a package folder such as "ciftree". */
    external fun listFolder(handle: Long, folder: String): Array<String>

    /** One row per archive entry: name, kind, width, height and size, separated by tabs. */
    external fun listTree(handle: Long, path: String): Array<String>

    /** Returns ARGB pixels and writes width and height into [outSize]. */
    external fun decodeTreeImage(handle: Long, path: String, index: Int, outSize: IntArray): IntArray
    external fun describeTreeEntry(handle: Long, path: String, index: Int): String

    /** Returns interleaved 16-bit samples and writes sample rate and channel count into [outFormat]. */
    external fun decodeSound(handle: Long, path: String, outFormat: IntArray): ShortArray

    /** Opens an AVF video and writes width, height, frame count and frame time (ms) into [outInfo]. */
    external fun openVideo(handle: Long, path: String, outInfo: IntArray): Long
    external fun videoFrame(handle: Long, frame: Int): IntArray
    external fun closeVideo(handle: Long)

    /**
     * Starts a game from a package: a new one, or the one in [saved] (from [saveGame]).
     * Takes ownership of [fd]. Stop it with [stopGame]. [saveFolder] is where the games the player
     * saves by name, on the game's own Load & Save screen, are kept. [bonusEdition]: whether the game shows its
     * Special or Bonus Edition content (DD-025; only the games that have such content take notice).
     */
    external fun startGame(fd: Int, saved: ByteArray?, saveFolder: String, bonusEdition: Boolean): Long

    /** The player's progress, to pass to [startGame] another time. */
    external fun saveGame(handle: Long): ByteArray?
    external fun stopGame(handle: Long)
    /** Stops or restarts the game's clock and sound. */
    external fun pauseGame(handle: Long, paused: Boolean)
    /** The game's sound held (or let go) while the game goes on: the background setting's second choice. */
    external fun quietGame(handle: Long, quiet: Boolean)

    /** A real mouse: where it is in game screen pixels (640 by 480) and its buttons (1 left, 2 right). */
    external fun gamePointer(handle: Long, x: Int, y: Int, buttons: Int)

    /** A real mouse's wheel turned: 120 a notch, more than zero turned away from the player. */
    external fun gameWheel(handle: Long, units: Int)

    /** A real mouse left the game's window (games 26 to 32's MouseLeave). */
    external fun gamePointerLeft(handle: Long)

    /** The game's window gained or lost the focus (game 32's "window just activated"). */
    external fun gameWindowActive(handle: Long, active: Boolean)

    /** The makers' hidden switches (see [Prefs.hidden]), for the next game started. */
    external fun hiddenSettings(debugOutput: Boolean, testingMode: Boolean, sidecar: Boolean)

    /** The games' own INI switch for their clock, ClockFormat (24 or 12), for the next game started. */
    external fun clockSetting(format: Int)

    /** The games' own INI switch for their brightness, EnableGamma (games 10 to 13): 1 on, 0 off, -1 as installed. */
    external fun gammaSetting(value: Int)

    /** The next game's own award pictures setting (see [Prefs.AWARD_PICTURES]): 0 off, 1 JPEG, 2 PNG, 3 PNG made
     *  larger. */
    external fun awardPicturesSetting(kind: Int)

    /** The next game's text (see [Prefs.TEXT_LOOK], DD-033): 0 the original look, 1 smoothed, 2 native resolution. */
    external fun textLookSetting(look: Int)

    /** Games 1, 2 and V01: the next game's own set-up page drift (see [Prefs.SETUP_DRIFT]) and audio quality
     *  (see [Prefs.AUDIO_QUALITY]; [original] the sound library's own output). */
    external fun librarySettings(drift: Boolean, original: Boolean)

    /** The same two settings for the game being played. */
    external fun gameLibrarySettings(handle: Long, drift: Boolean, original: Boolean)

    /** An award's picture waiting to be kept, its bytes, its file's name put in [name] first; null when none waits. */
    external fun gameTakeAwardPicture(handle: Long, name: Array<String?>): ByteArray?

    /** The message the game's program showed as it ended (caption, a line break, the text), or null for none. */
    external fun gameEndMessage(handle: Long): String?

    /**
     * A program's box to show over the game, with the hidden DebugOutput setting on: its mark ("stop" or "warning"), a
     * line break, its caption, a line break, its text; null when none waits or one is up. The game's frames are not run
     * until [gameBoxClosed] says it was closed with OK.
     */
    external fun gameBox(handle: Long): String?
    external fun gameBoxClosed(handle: Long)

    /** The application, for opening a game's web links (set by the game's screen before a game starts). */
    @Volatile var appContext: android.content.Context? = null

    /**
     * Opens a web link a game asks for (games 26 to 32's Game:ShowLink), from the engine's thread: true if the system
     * took it (a browser was found).
     */
    @JvmStatic
    fun openLink(url: String): Boolean {
        val context = appContext ?: return false
        val uri = android.net.Uri.parse(url)
        if (uri.scheme?.lowercase() !in setOf("http", "https", "mailto")) return false
        return try {
            context.startActivity(android.content.Intent(android.content.Intent.ACTION_VIEW, uri)
                .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK))
            true
        } catch (e: Exception) {
            false
        }
    }

    /** The clipboard, for a scripted game's text boxes: what it holds, told as a paste may be asked; and what the
     *  game copied since last asked, or null. */
    external fun gameClipboard(handle: Long, text: String)
    external fun gameCopied(handle: Long): String?

    /** One finger's news (0 down, 1 move, 2 up, 3 cancel) in screen pixels; the core works out what it means. */
    external fun gameTouch(handle: Long, id: Int, action: Int, x: Float, y: Float, timeMs: Long)

    /**
     * The screen as it is laid out now. [content] holds eight numbers for each area showing game
     * content: its screen box, then the game pixels it stands for. The others are boxes (left, top,
     * right, bottom), or empty arrays where that control is not shown.
     */
    external fun gameLayout(handle: Long, content: FloatArray, pad: FloatArray, left: FloatArray, right: FloatArray)

    /** How the steering pad behaves (0 trackpad, 1 absolute pad, 2 thumbstick) and its speeds. */
    external fun gameTouchSettings(handle: Long, mode: Int, trackpadSpeed: Float, stickSpeed: Float)

    /** Whether the game's own pointer is drawn into the picture. */
    external fun gameShowPointer(handle: Long, shown: Boolean)

    /** The running game's text (see [Prefs.TEXT_LOOK], DD-033), changed while it plays: as [textLookSetting]. */
    external fun gameTextLook(handle: Long, look: Int)

    /** The running game's own award pictures setting (see [Prefs.AWARD_PICTURES]), changed while it plays. */
    external fun gameAwardPictures(handle: Long, kind: Int)

    /** The pointer slider's news: how far across the picture the pointer goes, 0 to 1. */
    external fun gameSlide(handle: Long, share: Float)

    /** Whether the package says this game ever uses a control ("arrows", "keyboard"), or has the modern view
     *  ("modern"). */
    external fun gameUses(handle: Long, control: String): Boolean

    /** A key that is not a typed character: 0 left, 1 right, 2 up, 3 down. */
    external fun gameKeyDown(handle: Long, key: Int)

    /**
     * The player's choices on the game's own set-up page: voice, music and effects loudness (0 to 100),
     * closed captioning (0 or 1), auto move (0 or 1). They are the player's, not a saved game's, so the
     * app keeps them between runs.
     */
    external fun gameSettings(handle: Long): IntArray?
    external fun gameSetSettings(handle: Long, values: IntArray)

    /**
     * A key going down or up, by its Windows number (see [GameActivity.windowsKey]), and the character it types
     * going down (0 if none). The engine's shared keyboard makes of it what the game takes. True if a typed
     * character was refused while the game wanted typing.
     */
    external fun gameKeyEvent(handle: Long, code: Int, down: Boolean, character: Int): Boolean

    /** A character typed by other means (an on-screen keyboard): 8 rubs out, 13 is Enter. True if refused. */
    external fun gameCharacter(handle: Long, character: Int): Boolean

    /**
     * The characters the place being typed into will take just now, one byte each in the game's own
     * encoding (Enter and backspace are always taken and are not among them); empty when nothing is
     * being typed. It differs from game to game and from place to place.
     */
    external fun gameTypingChars(handle: Long): ByteArray?

    /**
     * Advances the game by [deltaMs]. Returns -1, or, while the game is waiting for typed text, the screen rows that
     * must stay in view: the top row times 1000 plus the row just under the bottom. [state] receives whether the
     * game wants the arrow keys now, whether the pointer was used since the last frame, where the pointer is across
     * and down the picture in thousandths, and whether the player has chosen to leave from the game's own menu.
     * [nowMs] is the time on the clock that stamps finger events.
     */
    external fun gameFrame(handle: Long, deltaMs: Int, nowMs: Long, state: IntArray?): Int

    /** Puts the screen as the last [gameFrame] left it on [surface], which is [width] by [height] pixels on the screen
     *  (the size native-resolution text is drawn at, see [textLookSetting]). */
    external fun gameDraw(handle: Long, surface: android.view.Surface, width: Int, height: Int)
    // A picture of the screen the player took (game 18's cheat-mode P), as PNG bytes; null when none waits.
    external fun gameTakePicture(handle: Long): ByteArray?

    /** A test aid: begins a new game at [scene], carrying the items numbered in [items] ("4,23"). */
    external fun gameDebugScene(handle: Long, scene: Int, items: String)

    /** Chooses how the game is presented: the classic view (the whole frame) or the modern one. */
    external fun gamePresentation(handle: Long, modern: Boolean)

    /** Whether a thing is touched on its outline where that is trusted; [least] is the smallest such a target may be,
     *  in the scene picture's measure. */
    external fun gameTargets(handle: Long, shaped: Boolean, least: Int)

    /** What the modern view shows in place of the game's own bar and text box, as JSON (see the engine's
     *  presentationFacts). */
    external fun gameFacts(handle: Long): String?

    /**
     * Something done from the modern view's own controls. [what]: 0 a bar button, 1 take an item in hand
     * (-1 puts it back), 2 pick a reply, 3 answer the question on screen (0 yes, 1 no, 2 cancel),
     * 4 turn the view (-1 left, 1 right).
     */
    external fun gameAct(handle: Long, what: Int, number: Int)

    /**
     * A part of the scene picture as it was last drawn, as bitmap colors (from a copy each frame keeps: it never waits
     * on the game). The area is in the scene picture's own measure; [size] receives the left, top, width and height
     * of what is given. Null if there is none.
     */
    external fun gameSceneArea(handle: Long, left: Int, top: Int, right: Int, bottom: Int, size: IntArray): IntArray?

    /** The rows of the scene picture the modern view's captions cover now ([top] to just before [bottom]); -1, -1 for
     *  none. Ways to move there are moved clear. */
    external fun gameCovered(handle: Long, top: Int, bottom: Int)

    /** Does one of the things the modern view's own menu offers: see the engine's menuDo. [name] is a saved game's, for
     *  "load" and "save". */
    external fun gameMenu(handle: Long, what: String, name: String)

    /** An item's small picture as bitmap colors; [size] receives its width and height. Null if it has none. */
    external fun gameItemPicture(handle: Long, item: Int, size: IntArray): IntArray?

    /**
     * A test aid: begins a new game that the automatic player plays by itself, with no sound and no
     * saved games, for [seconds] (and at most [tries] tries, if not 0), writing what it found into
     * [folder]. The handle is for [watchFrame] and [stopGame] only.
     */
    /**
     * The kind of game the package behind fd (which is taken) holds: [KIND_CHUNKS] (or a package that cannot be read),
     * [KIND_LUA] or [KIND_NEO].
     */
    external fun gameKind(fd: Int): Int

    /**
     * Compiled scripts are checked against the fingerprints of the released games' scripts: the key of the package's
     * unrecognized content behind fd (which is taken), by which the player's choice to open it anyway is remembered;
     * empty for none.
     */
    external fun unrecognizedContent(fd: Int): String

    /** The key of the next game's unrecognized content the player chose to open anyway ([unrecognizedContent]); empty
     *  for none. */
    external fun openAnywaySetting(key: String)
    const val KIND_CHUNKS = 0
    const val KIND_LUA = 1
    const val KIND_NEO = 2

    /** The width and height of the game's screen. */
    external fun gameSize(handle: Long): IntArray?

    /** Gives a Lua game its stand-in typefaces from the app's own files; does nothing for other games. */
    external fun gameFonts(handle: Long, assets: android.content.res.AssetManager)

    external fun startWatch(fd: Int, seed: Int, seconds: Int, tries: Int, folder: String): Long

    /** Draws the automatic player's latest picture; returns its numbers, after "done|" once it has ended. */
    external fun watchFrame(handle: Long, surface: android.view.Surface?): String?
}
