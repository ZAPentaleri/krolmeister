// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.content.Intent
import android.graphics.Color
import android.graphics.Rect
import android.graphics.RectF
import android.os.Bundle
import android.os.SystemClock
import android.os.LocaleList
import android.text.InputType
import android.view.Gravity
import android.view.KeyEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.view.WindowManager
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager
import android.widget.Toast
import java.util.Locale
import android.widget.FrameLayout

/**
 * Runs a game full screen, opening at the game's own menu. The engine draws a 640 by 480 picture; the system
 * scales it to the largest 4:3 area that fits. Over it lies the controls layer
 * ([ControlsView]), which passes fingers to the core to be turned into the
 * game's pointer (DD-014).
 */
class GameActivity : Activity(), SurfaceHolder.Callback, ControlsView.Host, ModernView.Host {
    // The modern view (DD-003): its own layer, whether it is in use, and what the engine last said to show.
    private var modern: ModernView? = null
    private var isModern = false
    @Volatile private var sceneOnly = false          // the surface holds the scene picture alone
    // The game's screen: 640 by 480 for the games whose logic is in their data chunks; a Lua game's or a NEO game's is asked of it
    // once it is started.
    private var screenWidth = 640
    private var screenHeight = 480
    // a game on the Lua engine or a NEO game: nothing of a game in play is kept when the screen is built afresh
    private var inPlaceGame = false
    // whether the game has the modern view (every Dossier game has the classic one only; no game of the NEO flavor's)
    private var modernOffered = BuildConfig.KROL_EMULATION

    /** Whether the game is to be shown in the modern view: the player's choice, where the game has it. */
    private fun wantsModern() = BuildConfig.KROL_EMULATION && prefs.modernView && modernOffered
    private var viewRect = Rect(0, 0, screenWidth, screenHeight)  // the scene picture within the game's frame
    private var lastFacts = ""
    private var facts: Facts? = null
    private var questionShown = -1
    private val itemPictures = HashMap<Int, android.graphics.Bitmap?>()
    private lateinit var rootView: FrameLayout
    private var handle = 0L
    // The game's own thread (gameLoop): once it runs, it alone calls into the engine. The screen's thread hands it
    // input, settings and requests through toGame, in order, and takes what comes back when it is posted back; it
    // never waits on a frame of the game.
    private var gameThread: Thread? = null
    @Volatile private var playing = false
    private val forGame = java.util.concurrent.LinkedBlockingQueue<(Long) -> Unit>()
    // The surface the game is shown on while there is one; surfaceLock is held only while a picture is put on it.
    @Volatile private var surface: android.view.Surface? = null
    private val surfaceLock = Any()
    private val pacer = DisplayPacer(TICK_NANOS)  // the game's frames timed to the display's vsyncs
    private val itemsAsked = HashSet<Int>()  // item pictures asked of the game that have not come yet
    private var resumed = false
    // The automatic player's screen (a test aid): a thread of its own, which only shows what the player's thread
    // leaves.
    private var watchThread: Thread? = null
    @Volatile private var running = false
    @Volatile private var boxUp = false  // a program's box is up (see showProgramBox): the game waits for its OK
    // (In the background, as the settings say: the game goes on without its screen, unheard or heard.)
    @Volatile private var inBackground = false
    @Volatile private var goOnInBackground = false
    private lateinit var surfaceView: SurfaceView
    private var typingRow = -1  // the game rows being typed into (top * 1000 + bottom), or -1
    private lateinit var prefs: Prefs
    private lateinit var controls: ControlsView
    private var keyboardAsked = false   // the player called the keyboard up with its button
    private var typingChars: Set<Int>? = null  // what the place being typed into takes; null if the game has not said
    private var toldCannotType = false  // the player has been told, this bout of typing
    private var switchedToOwn = false   // the app's own keyboard has taken over from the device's
    private var pausedByPlayer = false
    @Volatile private var pointerSeconds = 0  // how long the game's pointer stays after use; 0 is for ever
    // The game picture's size on the screen, in pixels (see NativeEngine.gameDraw).
    @Volatile private var pictureWidth = 0
    @Volatile private var pictureHeight = 0

    /** The game picture, which also takes typed text from the on-screen keyboard. */
    private inner class GameView(context: Context) : SurfaceView(context) {
        override fun onCheckIsTextEditor() = true

        override fun onCreateInputConnection(outAttrs: EditorInfo): InputConnection {
            // Plain typing: no suggestions, which would hold letters back until a word is finished.
            outAttrs.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD or
                InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
            // Three hints that plain English letters are wanted; a keyboard follows them if it chooses.
            // (An app cannot force a keyboard's language.)
            outAttrs.imeOptions = EditorInfo.IME_ACTION_DONE or EditorInfo.IME_FLAG_NO_EXTRACT_UI or
                EditorInfo.IME_FLAG_NO_FULLSCREEN or EditorInfo.IME_FLAG_FORCE_ASCII
            outAttrs.hintLocales = LocaleList(Locale.ENGLISH)
            return object : BaseInputConnection(this, false) {
                override fun commitText(text: CharSequence, newCursorPosition: Int): Boolean {
                    for (c in text) sendCharacter(c.code)
                    return true
                }

                override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
                    repeat(beforeLength.coerceAtLeast(1)) { sendCharacter(KEY_BACKSPACE) }
                    return true
                }

                override fun performEditorAction(actionCode: Int): Boolean {
                    sendCharacter(KEY_ENTER)
                    return true
                }

                override fun sendKeyEvent(event: KeyEvent): Boolean {
                    if (event.action == KeyEvent.ACTION_DOWN) keyGoing(event, true)
                    if (event.action == KeyEvent.ACTION_UP) keyGoing(event, false)
                    return true
                }
            }
        }

        // A keyboard's keys (a hardware keyboard's, or keys put in as one's) go to the game before the device's
        // input method sees them: a keyboard app such as Gboard otherwise takes some for itself while the game
        // view is its text field (Ctrl with Shift switches its language, so Ctrl+Shift+Tab would never reach a
        // game; a capital letter's Shift could be lost). Back stays with the system (it closes the on-screen
        // keyboard), and a key the game does not take goes on as usual. What an on-screen keyboard types comes
        // through the input connection above, not here.
        override fun onKeyPreIme(keyCode: Int, event: KeyEvent): Boolean {
            if (keyCode == KeyEvent.KEYCODE_BACK) return super.onKeyPreIme(keyCode, event)
            val taken = when (event.action) {
                KeyEvent.ACTION_DOWN -> keyGoing(event, true)
                KeyEvent.ACTION_UP -> keyGoing(event, false)
                else -> false
            }
            return taken || super.onKeyPreIme(keyCode, event)
        }

        override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean =
            keyGoing(event, true) || super.onKeyDown(keyCode, event)

        override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean =
            keyGoing(event, false) || super.onKeyUp(keyCode, event)
    }

    // ── the modern view ──────────────────────────────────────────────────

    override fun act(what: Int, number: Int) {
        toGame { NativeEngine.gameAct(it, what, number) }
    }

    // (Asked of the game's thread the first time and drawn once it has come: nothing until then.)
    override fun itemPicture(item: Int): android.graphics.Bitmap? {
        if (itemPictures.containsKey(item)) return itemPictures[item]
        if (handle != 0L && itemsAsked.add(item)) toGame { h ->
            val size = IntArray(2)
            val colors = NativeEngine.gameItemPicture(h, item, size)
            val picture = if (colors == null || size[0] <= 0) null
                else android.graphics.Bitmap.createBitmap(colors, size[0], size[1], android.graphics.Bitmap.Config.ARGB_8888)
            onScreen {
                itemsAsked.remove(item)
                itemPictures[item] = picture
                modern?.invalidate()
            }
        }
        return null
    }

    override fun sceneArea(area: android.graphics.Rect, given: android.graphics.Rect): android.graphics.Bitmap? {
        val size = IntArray(4)
        val colors = (if (handle != 0L) NativeEngine.gameSceneArea(handle, area.left, area.top, area.right, area.bottom, size) else null) ?: return null
        given.set(size[0], size[1], size[0] + size[2], size[1] + size[3])
        return android.graphics.Bitmap.createBitmap(colors, size[2], size[3], android.graphics.Bitmap.Config.ARGB_8888)
    }

    override fun passOn(e: android.view.MotionEvent): Boolean = controls.onTouchEvent(e)

    override fun pointing(): Boolean = !(isModern && controls.bare) || controls.mouseActive || debugPointer != null

    // (A test aid of the debug build: `--ez debug_point true` marks where the pointer's click lands with a red dot.)
    override fun markPoint(): Boolean = debugPointer != null && intent.getBooleanExtra("debug_point", false)

    private val debugPointer: IntArray? by lazy {
        val debug = (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0
        val at = (if (debug) intent.getStringExtra("debug_pointer") else null)?.split(",")?.mapNotNull { it.trim().toIntOrNull() }
        if (at != null && at.size == 2) intArrayOf(at[0], at[1]) else null
    }

    /** What the engine says the modern view should show has changed. */
    private fun showFacts(json: String) {
        val f = try {
            Facts(json)
        } catch (e: org.json.JSONException) {
            return
        }
        facts = f
        // The game's set-up page was chosen in its menu: in the modern view the app's own settings stand in its place.
        if (f.wants == "settings") {
            act(5, 0)
            openSettings()
        }
        if (f.view != viewRect) {
            viewRect = f.view
            rootView.requestLayout()
        }
        modern?.facts = f
        if (f.question != questionShown) {
            questionShown = f.question
            if (f.question >= 0) ask(f.question)
        }
    }

    /** One of the game's yes-or-no questions, asked in the app's own words: 0 leaving, 1 a new game, 2 opening a saved
     *  game, 3 replacing one. */
    private fun ask(which: Int) {
        val (text, yes, no) = when (which) {
            0 -> Triple(R.string.ask_leave, R.string.ask_leave_yes, R.string.ask_leave_no)
            1 -> Triple(R.string.ask_new, R.string.ask_new_yes, R.string.ask_new_no)
            2 -> Triple(R.string.ask_load, R.string.ask_load_yes, R.string.ask_back)
            else -> Triple(R.string.ask_replace, R.string.ask_replace_yes, R.string.ask_back)
        }
        val dialog = AlertDialog.Builder(this)
            .setMessage(text)
            .setPositiveButton(yes) { _, _ -> act(3, 0) }
            .setNegativeButton(no) { _, _ -> act(3, 1) }
            .setNeutralButton(android.R.string.cancel) { _, _ -> act(3, 2) }
            .setOnCancelListener { act(3, 2) }
            .create()
        // Shown without taking the focus at first, and with the game's own full-screen setting, so that the
        // system's bars do not come back and squeeze the picture; the bars are put away again when it closes.
        present(dialog)
    }

    /**
     * A program's box over the game, with the hidden DebugOutput setting on (see NativeEngine.gameBox): the program's
     * caption, its mark (a warning's exclamation mark, a fatal error's stop mark) and its text, with OK. The game's
     * frames are not run until it is closed (OK, or Back as a box with OK alone takes Escape).
     */
    private fun showProgramBox(box: String) {
        val parts = box.split('\n', limit = 3)
        val caption = parts.getOrElse(1) { "" }
        val dialog = AlertDialog.Builder(this)
            .setTitle(caption.ifEmpty { null })
            .setIcon(if (parts[0] == "stop") android.R.drawable.ic_delete else android.R.drawable.ic_dialog_alert)
            .setMessage(parts.getOrElse(2) { "" }.replace("\r\n", "\n"))
            .setPositiveButton(android.R.string.ok, null)
            .create()
        present(dialog)
        dialog.setOnDismissListener {
            fullScreen()
            if (handle != 0L) NativeEngine.gameBoxClosed(handle)
            boxUp = false
        }
    }

    private fun present(dialog: AlertDialog) {
        dialog.window?.setFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE, WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE)
        dialog.setOnDismissListener { fullScreen() }
        dialog.show()
        dialog.window?.decorView?.systemUiVisibility = window.decorView.systemUiVisibility
        dialog.window?.clearFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE)
    }

    /**
     * Changes between the classic view and the modern one, there and then: the game is kept, the screen is built
     * afresh in the other view, and the game goes on from where it was.
     */
    override fun switchView() {
        if (!modernOffered) return
        prefs.set(Prefs.VIEW, if (isModern) 1 else 0)
        // (A game on the Lua engine, or a NEO game, keeps nothing of a game in play when the screen is built afresh: it
        // changes view where it stands.)
        if (inPlaceGame) return switchInPlace()
        goOnAfterSwitch = true
        recreate()
    }

    /** Changes the view of a game on the Lua engine without building the screen afresh: the modern view's layer is made
     *  or taken away. */
    private fun switchInPlace() {
        if (handle == 0L) return
        isModern = wantsModern()
        val modernNow = isModern
        toGame { NativeEngine.gamePresentation(it, modernNow) }
        val root = rootView
        modern?.let { root.removeView(it) }
        modern = null
        if (BuildConfig.KROL_EMULATION && isModern) {
            modern = ModernView(this, prefs).also {
                it.host = this
                root.addView(it, FrameLayout.LayoutParams(1, 1))
            }
        } else {
            sceneOnly = false
            viewRect = Rect(0, 0, screenWidth, screenHeight)
        }
        lastFacts = ""
        facts = null
        controls.bare = isModern && prefs.get(Prefs.MODERN_PAD) == 0
        controls.paused = false
        pausedByPlayer = false
        toGame { NativeEngine.pauseGame(it, false) }
        controls.arrange()
        root.requestLayout()
        root.post { placePicture() }
    }

    override fun covered(top: Int, bottom: Int) {
        toGame { NativeEngine.gameCovered(it, top, bottom) }
    }

    override fun gameTitle(): String = getSharedPreferences("library", MODE_PRIVATE).getString(intent.data.toString(), null) ?: getString(R.string.app_name)

    private fun menuDo(what: String, name: String = "") {
        toGame { NativeEngine.gameMenu(it, what, name) }
    }

    /** Asks first if the game being played would be lost unsaved, then does [then]. */
    private fun unlessLost(then: () -> Unit) {
        if (facts?.menu?.unsaved != true) return then()
        present(AlertDialog.Builder(this).setMessage(R.string.ask_lose)
            .setPositiveButton(R.string.ask_lose_yes) { _, _ -> then() }
            .setNegativeButton(android.R.string.cancel, null).create())
    }

    private fun saveAs(name: String) {
        if (facts?.menu?.saves?.contains(name) != true) return menuDo("save", name)
        present(AlertDialog.Builder(this).setMessage(getString(R.string.ask_over, name))
            .setPositiveButton(R.string.ask_over_yes) { _, _ -> menuDo("save", name) }
            .setNegativeButton(android.R.string.cancel, null).create())
    }

    /** A row of the app's own menu was chosen (the modern view's, in place of the game's menu and its Load & Save
     *  screen). */
    override fun menu(what: String, name: String) {
        when (what) {
            "settings" -> openSettings()
            "view" -> switchView()
            "quit" -> {
                // (The modern view's Quit: leaves as the menu's Leave the game does, asking first if the game would be
                // lost unsaved; kept, play goes on.)
                if (facts?.menu?.unsaved != true) return menuDo("exit")
                present(AlertDialog.Builder(this).setMessage(R.string.ask_lose)
                    .setPositiveButton(R.string.ask_lose_yes) { _, _ -> menuDo("exit") }
                    .setNegativeButton(android.R.string.cancel) { _, _ -> menuDo("continue") }
                    .setOnCancelListener { menuDo("continue") }.create())
            }
            "quicksave" -> {
                // (The modern view's quick save: the game kept under one name, over the last quick save, and play goes
                // on.)
                menuDo("save", getString(R.string.quick_save_name))
                menuDo("continue")
                android.widget.Toast.makeText(this, R.string.quick_saved, android.widget.Toast.LENGTH_SHORT).show()
            }
            "new", "exit" -> unlessLost { menuDo(what) }
            "save-new" -> {
                // A name is asked for: letters, figures and spaces, which every game's saved games can be called by.
                val box = android.widget.EditText(this).apply {
                    setSingleLine()
                    filters = arrayOf(android.text.InputFilter.LengthFilter(20), android.text.InputFilter { text, start, end, _, _, _ ->
                        text.subSequence(start, end).filter { it in 'A'..'Z' || it in 'a'..'z' || it in '0'..'9' || it == ' ' }
                    })
                }
                present(AlertDialog.Builder(this).setTitle(R.string.save_name).setView(box)
                    .setPositiveButton(R.string.save_do) { _, _ -> box.text.toString().trim().takeIf { it.isNotEmpty() }?.let { saveAs(it) } }
                    .setNegativeButton(android.R.string.cancel, null).create())
            }
            "saved" -> {
                val builder = AlertDialog.Builder(this).setTitle(name)
                    .setPositiveButton(R.string.saved_open) { _, _ -> unlessLost { menuDo("load", name) } }
                    .setNegativeButton(android.R.string.cancel, null)
                if (facts?.menu?.canContinue == true) builder.setNeutralButton(R.string.saved_over) { _, _ -> saveAs(name) }
                present(builder.create())
            }
            else -> menuDo(what)
        }
    }

    /**
     * Back, in the modern view: as the game's Menu button is not shown there, Back opens the game's own menu during
     * play (so New Game, Credits and the rest stay within reach by touch), and goes back to the game from that menu.
     * While the game's menu cannot be opened (its button reported off, DD-034) Back does nothing during play.
     * Otherwise, and in the classic view, Back leaves the game's screen as the system's Back does.
     */
    @Deprecated("Deprecated in Java")
    @Suppress("DEPRECATION")
    override fun onBackPressed() {
        val f = facts
        val m = modern
        if (m != null && f != null) {
            if (f.menu != null && f.menu.canContinue) return menu("continue", "")
            val menuButton = f.bar.firstOrNull { it.id == ModernView.MENU }
            if (f.inGame && menuButton != null) {
                if (!menuButton.off) act(0, menuButton.engineId)
                return
            }
        }
        super.onBackPressed()
    }

    /** A key that stands for one of the modern view's controls. False if this key is not one, or does not apply now. */
    private fun shortcut(key: Int): Boolean {
        val f = facts ?: return false
        if (!f.inGame) return false
        when (key) {
            KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_M -> modern?.shortcut(ModernView.MENU)
            KeyEvent.KEYCODE_I -> modern?.shortcut(ModernView.INVENTORY)
            KeyEvent.KEYCODE_N -> modern?.shortcut(ModernView.NOTEBOOK)
            KeyEvent.KEYCODE_P -> modern?.shortcut(ModernView.PHONE)
            KeyEvent.KEYCODE_T -> modern?.shortcut(ModernView.TASKS)
            KeyEvent.KEYCODE_S -> modern?.shimmerNow()
            in KeyEvent.KEYCODE_1..KeyEvent.KEYCODE_9 -> {
                if (key - KeyEvent.KEYCODE_1 >= f.replies.size) return false
                act(2, key - KeyEvent.KEYCODE_1)
            }
            KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT -> {
                if (controls.wantsArrows || f.frames <= 1) return false
                act(4, if (key == KeyEvent.KEYCODE_DPAD_LEFT) -1 else 1)
            }
            else -> return false
        }
        return true
    }

    /** Passes a key press on as a typed character, if it is one. */
    /**
     * A key of a hardware keyboard (or one an input method sends) going down or up. The app's own uses of keys
     * come first (V changes the view; the modern view's shortcuts); everything else goes to the engine's shared
     * keyboard by the key's Windows number, which is how the original programs know keys, with the character it
     * types. What each game takes of it is the engine's affair (core/src/input/keyboard). False if the key means
     * nothing here, so that the system may have it.
     */
    private fun keyGoing(event: KeyEvent, down: Boolean): Boolean {
        val keyCode = event.keyCode
        if (down) {
            // V changes the view, in either view, while the game is not taking typed text, no Ctrl or Alt is held and
            // the view can be changed; otherwise it goes to the game (Ctrl+V, the version box of games 1 to 16).
            if (typingRow < 0 && keyCode == KeyEvent.KEYCODE_V && modernOffered && !event.isCtrlPressed && !event.isAltPressed) {
                switchView()
                return true
            }
            if (isModern && typingRow < 0 && shortcut(keyCode)) return true
        }
        val code = windowsKey(keyCode)
        val character = if (down) event.unicodeChar else 0
        if (code == 0 && character < 32) return false
        if (handle == 0L) return false
        // (A scripted game's text box may paste with Ctrl+V or Shift+Insert: it is told what the clipboard holds.)
        val pasted = if (down && ((code == 86 && event.isCtrlPressed) || (code == 45 && event.isShiftPressed))) {
            val clip = getSystemService(Context.CLIPBOARD_SERVICE) as? android.content.ClipboardManager
            clip?.primaryClip?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(this)?.toString() ?: ""
        } else null
        toGame { h ->
            if (pasted != null) NativeEngine.gameClipboard(h, pasted)
            if (NativeEngine.gameKeyEvent(h, code, down, character)) onScreen { toldOfRefusal() }
        }
        return true
    }

    /** A character typed by an on-screen keyboard (the device's or the app's own): 8 rubs out, 13 is Enter. */
    private fun sendCharacter(c: Int) {
        toGame { if (NativeEngine.gameCharacter(it, c)) onScreen { toldOfRefusal() } }
    }

    /**
     * The game has refused a typed character while it wanted typing (the place being typed into does not take
     * it). It is not dropped in silence: the player is told, once for each bout of typing.
     */
    private fun toldOfRefusal() {
        if (typingRow >= 0 && !ownKeyboard && !toldCannotType) {
            toldCannotType = true
            cannotType()
        }
    }

    /** The device's keyboard has typed something the game cannot take. */
    private fun cannotType() {
        if (prefs.keyboard == Prefs.KEYBOARD_AUTOMATIC) {
            useOwnKeyboard()
            Toast.makeText(this, R.string.switched_keyboard, Toast.LENGTH_LONG).show()
            return
        }
        AlertDialog.Builder(this)
            .setTitle(R.string.cannot_type_title)
            .setMessage(R.string.cannot_type)
            .setPositiveButton(R.string.use_app_keyboard) { _, _ -> useOwnKeyboard() }
            .setNegativeButton(R.string.keep_my_keyboard, null)
            .show()
    }

    /** Changes over to the app's own keyboard for as long as this game is open. */
    private fun useOwnKeyboard() {
        val up = keyboardAsked || typingRow >= 0
        showKeyboard(false)
        switchedToOwn = true
        showKeyboard(up)
    }

    /** Whether the app's own keyboard is the one in use. */
    private val ownKeyboard get() = prefs.keyboard == Prefs.KEYBOARD_BUILT_IN || switchedToOwn

    /** Shows or hides the keyboard as the game starts or stops waiting for typed text. */
    // A picture of the screen the player took (game 18's cheat-mode P), kept as a PNG in Downloads: through the
    // media store from Android 10 on, and in the app's own Downloads folder before that (no permission needed).
    private fun keepPicture(png: ByteArray) {
        val name = "Screenshot" + System.currentTimeMillis() + ".png"
        val kept = try {
            if (android.os.Build.VERSION.SDK_INT >= 29) {
                val values = android.content.ContentValues().apply {
                    put(android.provider.MediaStore.MediaColumns.DISPLAY_NAME, name)
                    put(android.provider.MediaStore.MediaColumns.MIME_TYPE, "image/png")
                    put(android.provider.MediaStore.MediaColumns.RELATIVE_PATH, android.os.Environment.DIRECTORY_DOWNLOADS)
                }
                val uri = contentResolver.insert(android.provider.MediaStore.Downloads.EXTERNAL_CONTENT_URI, values)
                uri != null && contentResolver.openOutputStream(uri)?.use { it.write(png); true } == true
            } else {
                val folder = getExternalFilesDir(android.os.Environment.DIRECTORY_DOWNLOADS)
                folder != null && run { java.io.File(folder, name).writeBytes(png); true }
            }
        } catch (e: Exception) {
            false
        }
        runOnUiThread { Toast.makeText(this, if (kept) name else "The picture could not be kept", Toast.LENGTH_SHORT).show() }
    }

    /** An award's picture (DD-037): kept in Pictures/Krolmeister/<the game's title>, where
     *  the player and other apps can see and share it, one of the same name there replaced (as the original replaces
     *  its file). */
    private fun keepAwardPicture(name: String, bytes: ByteArray) {
        val folder = gameTitle().replace(Regex("[\\\\/:*?\"<>|]"), "_").trim().ifEmpty { "Krolmeister" }
        // (Its type from its name's ending, as the engine names it by the form it is written in.)
        val kind = when (name.substringAfterLast('.', "").lowercase()) {
            "jpg", "jpeg" -> "image/jpeg"
            "bmp" -> "image/bmp"
            else -> "image/png"
        }
        val kept = try {
            if (android.os.Build.VERSION.SDK_INT >= 29) {
                val where = android.os.Environment.DIRECTORY_PICTURES + "/Krolmeister/" + folder + "/"
                val pictures = android.provider.MediaStore.Images.Media.EXTERNAL_CONTENT_URI
                contentResolver.delete(pictures, android.provider.MediaStore.MediaColumns.DISPLAY_NAME + "=? AND " +
                    android.provider.MediaStore.MediaColumns.RELATIVE_PATH + "=?", arrayOf(name, where))
                val values = android.content.ContentValues().apply {
                    put(android.provider.MediaStore.MediaColumns.DISPLAY_NAME, name)
                    put(android.provider.MediaStore.MediaColumns.MIME_TYPE, kind)
                    put(android.provider.MediaStore.MediaColumns.RELATIVE_PATH, where)
                }
                val uri = contentResolver.insert(pictures, values)
                uri != null && contentResolver.openOutputStream(uri)?.use { it.write(bytes); true } == true
            } else {
                val base = getExternalFilesDir(android.os.Environment.DIRECTORY_PICTURES)
                base != null && run { java.io.File(base, "Krolmeister/$folder").apply { mkdirs() }.resolve(name).writeBytes(bytes); true }
            }
        } catch (e: Exception) {
            false
        }
        runOnUiThread { Toast.makeText(this, if (kept) name else "The award picture could not be kept", Toast.LENGTH_SHORT).show() }
    }

    private fun setTyping(row: Int) {
        if (row == typingRow) return
        val was = typingRow
        typingRow = row
        controls.wantsKeyboard = row >= 0
        if (row >= 0 && was < 0) {
            toldCannotType = false
            // With a hardware keyboard the player types on it: no on-screen keyboard is called up over the game
            // (the keyboard button still calls one up), as Android's own text fields leave it.
            if (!hardwareKeyboard) showKeyboard(true)
        } else if (row < 0 && !keyboardAsked) {
            showKeyboard(false)
        }
        placePicture()
    }

    /** Whether a hardware keyboard is attached and open. */
    private val hardwareKeyboard get() =
        resources.configuration.hardKeyboardHidden == android.content.res.Configuration.HARDKEYBOARDHIDDEN_NO

    private fun showKeyboard(show: Boolean) {
        val keyboard = getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager
        if (ownKeyboard) {
            keyboard.hideSoftInputFromWindow(surfaceView.windowToken, 0)
            controls.keyboardShown = show
            placePicture()
            return
        }
        controls.keyboardShown = false
        if (show) {
            surfaceView.requestFocus()
            keyboard.showSoftInput(surfaceView, 0)
        } else {
            keyboard.hideSoftInputFromWindow(surfaceView.windowToken, 0)
        }
    }

    // ── what the controls layer asks of the game ─────────────────────────

    /**
     * Hands [work] to the game's own thread, which does it before its next frame, after everything handed before it,
     * and is given the game's handle; before that thread runs (as the game starts) it is done there and then. False
     * if there is no game to do it.
     */
    private fun toGame(work: (Long) -> Unit): Boolean {
        if (handle == 0L) return false
        if (gameThread == null) work(handle) else forGame.add(work)
        return true
    }

    /** Runs [work] on the screen's thread, unless the screen has been closed by then. */
    private fun onScreen(work: () -> Unit) = runOnUiThread { if (!isDestroyed) work() }

    override fun touch(id: Int, action: Int, x: Float, y: Float, timeMs: Long) {
        toGame { NativeEngine.gameTouch(it, id, action, x, y, timeMs) }
    }

    override fun mouse(x: Int, y: Int, buttons: Int) {
        toGame { NativeEngine.gamePointer(it, x, y, buttons) }
    }

    override fun wheel(units: Int) {
        toGame { NativeEngine.gameWheel(it, units) }
    }

    override fun pointerLeft() {
        toGame { NativeEngine.gamePointerLeft(it) }
    }

    // (The window's focus, for a game that asks whether its window has just become the active one: game 32.)
    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) focusGame()
        toGame { NativeEngine.gameWindowActive(it, hasFocus) }
    }

    /**
     * The game's view takes the keyboard's focus: as the game screen shows, and whenever the window has the focus
     * again (a dialog closed, the settings left). In touch mode nothing has the focus by itself, and the system
     * would spend a player's first Tab or arrow key on giving it.
     */
    private fun focusGame() {
        if (!surfaceView.isFocused) surfaceView.requestFocus()
    }

    override fun slide(share: Float) {
        toGame { NativeEngine.gameSlide(it, share) }
    }

    // An arrow of the on-screen controls (0 left, 1 right, 2 up, 3 down): pressed and let go, as a key.
    override fun arrow(key: Int) {
        val code = when (key) { 0 -> 37; 1 -> 39; 2 -> 38; else -> 40 }
        toGame { h ->
            NativeEngine.gameKeyEvent(h, code, true, 0)
            NativeEngine.gameKeyEvent(h, code, false, 0)
        }
    }

    // A step of the view's scroll from the on-screen scroll arrows or a drag (1 left, 2 right, 3 up, 4 down).
    override fun scroll(way: Int) = act(6, way)

    override fun pauseToggled() {
        pausedByPlayer = !pausedByPlayer
        if (isModern) modern?.paused = pausedByPlayer else controls.paused = pausedByPlayer
        val paused = pausedByPlayer
        toGame { NativeEngine.pauseGame(it, paused) }
    }

    override fun openSettings() = startActivity(Intent(this, SettingsActivity::class.java)
        .putExtra(SettingsActivity.GAME, intent.data.toString())
        .putExtra(SettingsActivity.GAME_TITLE, getSharedPreferences("library", MODE_PRIVATE).getString(intent.data.toString(), null))
        .putExtra(SettingsActivity.IS_MODERN, isModern)
        .putExtra(SettingsActivity.AWARD_FORM, facts?.awardForm.orEmpty())
        .putExtra(SettingsActivity.SOUND_LIBRARY, soundLibrary))

    // Games 1, 2 and V01: whether the game mixes its sound through its own library (so has the settings of
    // Prefs.SOUND_LIBRARY), as the engine says once the game has started.
    private var soundLibrary = false

    /** Games 1, 2 and V01: the game's own set-up page drift and audio quality, as the settings now stand. */
    private fun applyLibrarySettings() {
        if (handle == 0L || !soundLibrary) return
        val game = intent.data.toString()
        val drift = prefs.setupDrift(game)
        val original = prefs.libraryOriginal(game)
        toGame { NativeEngine.gameLibrarySettings(it, drift, original) }
    }

    /**
     * In the modern view: sets the game's loudness for voices, music and effects as the player has chosen them
     * for every game, or for this one if it has its own. One left "as each game sets it" is not touched.
     */
    private fun applyGameChoices() {
        // (the classic view keeps each game's own set-up page, as the originals did)
        if (handle == 0L || !isModern) return
        val game = intent.data.toString()
        val chosen = Prefs.VOLUMES.map { prefs.get(it, game) }
        toGame { h ->
            val now = NativeEngine.gameSettings(h) ?: return@toGame
            val wanted = now.clone()
            for ((i, value) in chosen.withIndex()) {
                if (value >= 0) wanted[i] = value
            }
            if (!wanted.contentEquals(now)) NativeEngine.gameSetSettings(h, wanted)
        }
    }

    override fun toggleKeyboard() {
        keyboardAsked = !keyboardAsked
        showKeyboard(keyboardAsked || typingRow >= 0)
    }

    override fun typed(code: Int) = sendCharacter(code)

    override fun keyboardHidden() {
        keyboardAsked = false
        showKeyboard(false)
    }

    override fun padModeChanged() = applySettings()

    override fun arranged(layout: ScreenLayout, pad: RectF?, leftButton: RectF?, rightButton: RectF?) {
        if (handle == 0L) return
        fun box(r: RectF?) = if (r == null) FloatArray(0) else floatArrayOf(r.left, r.top, r.right, r.bottom)
        val content = FloatArray(layout.content.size * 8)
        layout.content.forEachIndexed { i, a ->
            box(a.screen).copyInto(content, i * 8)
            box(a.game).copyInto(content, i * 8 + 4)
        }
        val padBox = box(pad)
        val leftBox = box(leftButton)
        val rightBox = box(rightButton)
        toGame { NativeEngine.gameLayout(it, content, padBox, leftBox, rightBox) }
    }

    /** Passes the player's settings to the core and the controls layer. */
    private fun applySettings() {
        pointerSeconds = prefs.pointerSeconds
        val mode = prefs.padMode
        val trackpad = prefs.trackpadSpeed
        val stick = prefs.stickSpeed
        toGame { NativeEngine.gameTouchSettings(it, mode, trackpad, stick) }
        // (The game's text, DD-033: changed in the settings while the game plays, it takes effect at once.)
        val look = prefs.textLook(intent.data.toString())
        toGame { NativeEngine.gameTextLook(it, look) }
        // (The game's own award pictures setting: changed in the settings while the game plays, it takes effect at once.)
        val awardPictures = prefs.awardPictures(intent.data.toString())
        toGame { NativeEngine.gameAwardPictures(it, awardPictures) }
    }

    /**
     * Describes the screen to the controls layer: where the game picture is now, and the
     * bars left free beside where it normally sits. This is the exact-replica layout.
     */
    private fun describeScreen() {
        val w = controls.width.toFloat()
        val h = controls.height.toFloat()
        if (w <= 0 || surfaceView.width <= 0) return
        val scale = surfaceView.scaleX
        val left = surfaceView.left + surfaceView.width * (1 - scale) / 2
        val top = surfaceView.top + surfaceView.translationY
        val picture = RectF(left, top, left + surfaceView.width * scale, top + surfaceView.height * scale)
        val free = listOf(RectF(0f, 0f, surfaceView.left.toFloat(), h), RectF(surfaceView.right.toFloat(), 0f, w, h))
        val shown = if (sceneOnly) RectF(viewRect) else RectF(0f, 0f, screenWidth.toFloat(), screenHeight.toFloat())
        modern?.place(picture, sceneOnly)
        // A shaped target is never smaller than a finger can find: 40 dp on the screen, in the picture's own measure.
        if (isModern && handle != 0L && picture.width() > 0) {
            val least = (40 * resources.displayMetrics.density * shown.width() / picture.width()).toInt().coerceIn(8, 200)
            val shaped = prefs.get(Prefs.SHAPED_TARGETS) == 1
            toGame { NativeEngine.gameTargets(it, shaped, least) }
        }
        controls.layout = ScreenLayout(w, h, listOf(ContentArea(picture, shown)),
            free.filter { !it.isEmpty })
    }

    /**
     * Keeps what is being typed into in view while the keyboard is up: slides the picture
     * up if that is enough, and shrinks it if the part needed is taller than the room left.
     */
    private fun placePicture() {
        var shift = 0f
        var scale = 1f
        if (typingRow >= 0 && surfaceView.height > 0) {
            val visible = Rect()
            window.decorView.getWindowVisibleDisplayFrame(visible)
            // (The rows are the game frame's; the surface may hold the scene picture alone.)
            val firstRow = if (sceneOnly) viewRect.top else 0
            val perRow = surfaceView.height.toFloat() / (if (sceneOnly) viewRect.height() else screenHeight)
            val top = maxOf((typingRow / 1000 - firstRow) * perRow, 0f)
            val bottom = minOf((typingRow % 1000 - firstRow + TYPING_MARGIN) * perRow, surfaceView.height.toFloat())
            // The app's own keyboard takes room from the bottom just as the device's does.
            val lowest = minOf(visible.bottom.toFloat(), controls.keyboardTop)
            val room = lowest - surfaceView.top
            if (surfaceView.top + bottom > lowest && room > 0) {
                if (bottom - top <= room) {
                    shift = room - bottom
                } else {
                    scale = room / (bottom - top)
                    shift = -top * scale
                }
            }
        }
        surfaceView.pivotX = surfaceView.width / 2f
        surfaceView.pivotY = 0f
        surfaceView.scaleX = scale
        surfaceView.scaleY = scale
        surfaceView.translationY = shift
        describeScreen()
    }

    // A watched run of the automatic player (a test aid of the debug build).
    private var watchSeconds = 0
    private var watchLine: android.widget.TextView? = null
    private var watchStarted = 0L
    private var watchEnded = 0L

    /** The game takes the whole screen: the system's bars are put away, and come back only briefly on a swipe. */
    private fun fullScreen() {
        window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_FULLSCREEN or
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        fullScreen()

        prefs = Prefs(this)
        prefs.game = intent.data?.toString()
        controls = ControlsView(this, prefs)
        controls.host = this
        surfaceView = GameView(this)
        surfaceView.isFocusable = true
        surfaceView.isFocusableInTouchMode = true
        surfaceView.holder.addCallback(this)
        val root = object : FrameLayout(this) {
            // Keep the game picture at 4:3, centered, whatever the screen's shape.
            override fun onLayout(changed: Boolean, l: Int, t: Int, r: Int, b: Int) {
                val w = r - l
                val h = b - t
                // (Never nothing: a game not yet drawn may report a size of nothing, which laid out nothing and divided
                // by it.)
                val cw = (if (sceneOnly) viewRect.width() else screenWidth).coerceAtLeast(1)
                val ch = (if (sceneOnly) viewRect.height() else screenHeight).coerceAtLeast(1)
                var gw = w
                var gh = w * ch / cw
                if (gh > h) {
                    gh = h
                    gw = h * cw / ch
                }
                val x = (w - gw) / 2
                val y = (h - gh) / 2
                surfaceView.layout(x, y, x + gw, y + gh)
                pictureWidth = gw
                pictureHeight = gh
                controls.layout(0, 0, w, h)
                modern?.layout(0, 0, w, h)
                watchLine?.let { it.layout(0, 0, w, it.measuredHeight) }
            }
        }
        root.setBackgroundColor(Color.BLACK)
        root.addView(surfaceView, FrameLayout.LayoutParams(1, 1, Gravity.CENTER))
        root.addView(controls, FrameLayout.LayoutParams(1, 1))
        inPlaceGame = try {
            intent.data?.let { contentResolver.openFileDescriptor(it, "r") }?.let { NativeEngine.gameKind(it.detachFd()) != NativeEngine.KIND_CHUNKS } ?: false
        } catch (e: Exception) {
            false
        }
        isModern = BuildConfig.KROL_EMULATION && prefs.modernView
        if (BuildConfig.KROL_EMULATION && isModern) {
            // The modern view's layer lies over everything; touches that are not its own go on to the layer beneath.
            controls.bare = prefs.get(Prefs.MODERN_PAD) == 0
            modern = ModernView(this, prefs).also {
                it.host = this
                root.addView(it, FrameLayout.LayoutParams(1, 1))
            }
            root.setBackgroundColor(Color.BLACK)
        }
        rootView = root
        setContentView(root)
        focusGame()
        // The keyboard coming and going changes how much of the window can be seen.
        root.viewTreeObserver.addOnGlobalLayoutListener { placePicture() }

        val uri = intent.data
        val debuggable = (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0
        // (The automatic player plays the games whose logic is in their data chunks: none in the NEO flavor.)
        watchSeconds = if (BuildConfig.KROL_EMULATION && debuggable) intent.getIntExtra(WATCH_SECONDS, 0) else 0
        try {
            val descriptor = uri?.let { contentResolver.openFileDescriptor(it, "r") }
                ?: throw RuntimeException(getString(R.string.cannot_open_file))
            if (BuildConfig.KROL_EMULATION && watchSeconds > 0) {
                // A test aid: the automatic player has the game. No controls, no sound, no saved games;
                // the screen stays on, and a line across the top says how far it has got.
                window.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                controls.visibility = View.GONE
                watchLine = android.widget.TextView(this).apply {
                    textSize = 11f
                    setTextColor(Color.WHITE)
                    setBackgroundColor(0xB0000000.toInt())
                    setPadding(12, 4, 12, 4)
                }
                root.addView(watchLine, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT))
                val folder = java.io.File(filesDir, "watch").apply { mkdirs() }
                watchStarted = SystemClock.elapsedRealtime()
                handle = NativeEngine.startWatch(descriptor.detachFd(), intent.getIntExtra("watch_seed", 1), watchSeconds,
                    intent.getIntExtra("watch_tries", 0), folder.path)
                return
            }
            // The game starts from what was saved as it was last left: a save of it still being written (the game
            // left a moment ago, or this screen built afresh) is waited for, without holding the screen's thread.
            Saves.whenWritten(uri!!) { if (!isDestroyed) startPlaying(descriptor, uri, debuggable) }
        } catch (e: Exception) {
            cannotStart(e)
        }
    }

    private fun cannotStart(e: Exception) {
        AlertDialog.Builder(this)
            .setTitle(R.string.engine_error)
            .setMessage(e.message ?: e.toString())
            .setPositiveButton(android.R.string.ok) { _, _ -> finish() }
            .setOnCancelListener { finish() }
            .show()
    }

    /** Starts the game (see onCreate), then its own thread. */
    private fun startPlaying(descriptor: android.os.ParcelFileDescriptor, uri: android.net.Uri, debuggable: Boolean) {
        try {
            // A package with unrecognized content opens only once the player has said to, once for each package.
            val unrecognized = NativeEngine.unrecognizedContent(descriptor.dup().detachFd())
            if (unrecognized.isNotEmpty() && !prefs.openAnyway(unrecognized)) {
                AlertDialog.Builder(this)
                    .setTitle(R.string.unrecognized_content)
                    .setMessage(R.string.unrecognized_content_text)
                    .setPositiveButton(R.string.open_anyway) { _, _ ->
                        prefs.setOpenAnyway(unrecognized)
                        if (!isDestroyed) startPlaying(descriptor, uri, debuggable)
                    }
                    .setNegativeButton(android.R.string.cancel) { _, _ -> descriptor.close(); finish() }
                    .setOnCancelListener { descriptor.close(); finish() }
                    .show()
                return
            }
            NativeEngine.openAnywaySetting(unrecognized)
            val saved = if (Saves.exists(this, uri)) Saves.read(this, uri) else null
            if (saved != null) android.util.Log.i("krolmeister", "the game goes on from its kept progress (${saved.size} bytes)")
            // (A game's web links open through the application; the makers' hidden switches, off unless set by hand.)
            NativeEngine.appContext = applicationContext
            NativeEngine.hiddenSettings(prefs.hidden("debugoutput"), prefs.hidden("testingmode"), prefs.hidden("sidecar"))
            // (The games' own clock switch, set by hand as in the original: "hidden.clockformat24" 1 gives games 17
            // and 18 their twenty-four-hour clock.)
            NativeEngine.clockSetting(if (prefs.hidden("clockformat24")) 24 else 12)
            // (Games 10 to 13's own brightness switch, set by hand as in the original: "hidden.enablegamma" 1 or 0,
            // unset as each game's INI has it.)
            NativeEngine.gammaSetting(prefs.hiddenValue("enablegamma", -1))
            // (The game's own award pictures setting, off unless chosen for it.)
            NativeEngine.awardPicturesSetting(Prefs(this).awardPictures(intent.data.toString()))
            // (The game's text, DD-033: its own choice or the one for all games.)
            NativeEngine.textLookSetting(prefs.textLook(intent.data.toString()))
            // (Games 1, 2 and V01: the game's own set-up page drift and audio quality, DD-032.)
            NativeEngine.librarySettings(prefs.setupDrift(intent.data.toString()), prefs.libraryOriginal(intent.data.toString()))
            handle = NativeEngine.startGame(descriptor.detachFd(), saved, Saves.folder(this, uri).path,
                Prefs(this).bonusEdition(intent.data.toString()))
            NativeEngine.gameSize(handle)?.let {
                screenWidth = it[0]
                screenHeight = it[1]
                viewRect = Rect(0, 0, screenWidth, screenHeight)
            }
            NativeEngine.gameFonts(handle, assets)
            // A game without the modern view (a Dossier game) is shown in the classic one whatever the setting.
            modernOffered = prefs.modernAllowed && NativeEngine.gameUses(handle, "modern")
            controls.viewOffered = modernOffered
            soundLibrary = NativeEngine.gameUses(handle, "soundlibrary")
            if (isModern && !modernOffered) switchInPlace()
            rootView.requestLayout()
            if (isModern) NativeEngine.gamePresentation(handle, true)
            // (The least size of a shaped target is set again, to the screen's measure, when the picture is laid out.)
            if (isModern) NativeEngine.gameTargets(handle, prefs.get(Prefs.SHAPED_TARGETS) == 1, 40)
            // A test aid of the build for tests (-PkrolTestTools=true; the engine of any other build does nothing with it):
            // `--ei debug_scene N [--es debug_items "4,23"]` opens a new game at that scene.
            if (debuggable && intent.getIntExtra("debug_scene", -1) >= 0) {
                NativeEngine.gameDebugScene(handle, intent.getIntExtra("debug_scene", 0), intent.getStringExtra("debug_items") ?: "")
            }
            prefs.gameSettings(uri.toString())?.let { NativeEngine.gameSetSettings(handle, it) }
            applyGameChoices()
            // After a change of view the game goes straight on, without stopping at the menu it would open at.
            if (goOnAfterSwitch) {
                goOnAfterSwitch = false
                NativeEngine.gameMenu(handle, "continue", "")
            }
            controls.gameUsesArrows = NativeEngine.gameUses(handle, "arrows")
            controls.gameUsesKeyboard = NativeEngine.gameUses(handle, "keyboard")
            playing = true
            val h = handle
            gameThread = Thread { gameLoop(h) }.also { it.start() }
            if (resumed) {
                // (The screen was shown before the game could start: what showing it does for the game is done now.)
                applySettings()
                applyGameChoices()
                applyLibrarySettings()
                controls.arrange()
                val paused = pausedByPlayer
                toGame { NativeEngine.pauseGame(it, paused) }
            }
        } catch (e: Exception) {
            cannotStart(e)
        }
    }

    /** The automatic player's numbers (see the bridge's watchRun), as a line to read. */
    private fun watchText(numbers: String): String {
        val done = numbers.startsWith("done|")
        val n = numbers.removePrefix("done|").split('|').mapNotNull { it.toLongOrNull() }
        if (!done) watchEnded = SystemClock.elapsedRealtime()
        val real = (watchEnded - watchStarted) / 1000
        if (n.size < 12) return if (done) "Finished" else "Starting"
        val speed = if (real > 0) n[0] / real else 0
        val plan = if (n[11] == 0L && n[5] == 0L) "no plan yet"
        else "plan: ${(n[5] - n[6]).coerceAtLeast(0)} of ${n[5]} steps done, ${(n[7] - n[8]).coerceAtLeast(0)} of ${n[7]} scenes"
        return (if (done) "FINISHED  " else "") +
            "game ${n[0] / 3600}h${"%02d".format(n[0] / 60 % 60)}m  real ${real / 3600}:${"%02d".format(real / 60 % 60)}:${"%02d".format(real % 60)}  " +
            "${speed}x  scene ${n[2]}  tries ${n[1]}  states ${n[3]}  scenes reached ${n[4]}  $plan  problems ${n[10]}"
    }

    private fun watchLoop(holder: SurfaceHolder) {
        var frames = 0
        while (running) {
            val began = System.nanoTime()
            val numbers = NativeEngine.watchFrame(handle, holder.surface) ?: ""
            if (frames++ % 15 == 0) {
                val text = watchText(numbers)
                runOnUiThread { watchLine?.text = text }
                if (frames % 300 == 1) android.util.Log.i("krolwatch", text)
            }
            val spent = (System.nanoTime() - began) / 1_000_000
            if (spent < FRAME_MS) Thread.sleep(FRAME_MS - spent)
        }
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        if (BuildConfig.KROL_EMULATION && watchSeconds > 0) {
            if (handle == 0L) return
            running = true
            watchThread = Thread { watchLoop(holder) }.also { it.start() }
            return
        }
        synchronized(surfaceLock) { surface = holder.surface }
        pacer.start()
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {}

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        // (What is waited for here is a picture being put on the surface, never a frame of the game.)
        synchronized(surfaceLock) { surface = null }
        pacer.stop()
        running = false
        watchThread?.join()
        watchThread = null
    }

    /**
     * The game's own thread, from the game's start until its screen is closed. Between frames it does what the
     * screen's thread has handed it (toGame), in order; it runs a frame and puts it on the surface while there is
     * one (in the background without it, as the settings say), and posts back what the screen is to show. Once the
     * screen is closed it does what is still handed to it (the save asked as the game left among it) and lets the
     * game go.
     */
    private fun gameLoop(h: Long) {
        var last = System.nanoTime()
        var carried = 0L  // the part of a millisecond the game's clock has not yet been given, in nanoseconds
        // arrows wanted, pointer used, pointer across and down in thousandths, leave asked, scene picture alone, slider
        // wanted, space wanted, the ways the view can scroll now (see ControlsView.scrollWays)
        val state = IntArray(9)
        var scrollWays = 0
        var slider = 0
        var arrows = false
        var space = false
        var shareX = -1
        var shareY = -1
        var usedAt = 0L
        var pointerShown = false
        var frames = 0
        val game = intent.data.toString()
        var settingsKept = prefs.gameSettings(game)
        var leaving = false  // the player has left from the game's own menu: no more frames
        // (The longest frame of each ten seconds, logged when over a tenth of a second: how long the game was busy.)
        var longest = 0L
        var longestSince = SystemClock.uptimeMillis()
        while (playing) {
            while (true) handOver(forGame.poll() ?: break, h)
            if (!playing) break
            val shown = surface != null
            if (leaving || (!shown && !(inBackground && goOnInBackground))) {
                // Nothing to show or to run: the game waits for what the screen's thread hands it.
                forGame.poll(100, java.util.concurrent.TimeUnit.MILLISECONDS)?.let { handOver(it, h) }
                last = System.nanoTime()
                carried = 0L
                continue
            }
            // On the screen, a frame begins on a vsync (see DisplayPacer) and the clock steps by the time between
            // the frames' vsyncs; unseen, it begins once the last frame's tick is over.
            val now = if (shown) pacer.awaitFrame(last) else System.nanoTime()
            val passed = (now - last).coerceAtLeast(0L) + carried
            // (No more than a tenth of a second at a time, as in every client: see the clients specification.)
            val delta = (passed / 1_000_000).coerceAtMost(100L).toInt()
            carried = if (passed >= 100_000_000L) 0L else passed % 1_000_000
            last = now
            if (shown) {
                // (What came while the frame waited for its vsync is done before it, as it would have been after a sleep.)
                while (true) handOver(forGame.poll() ?: break, h)
                if (!playing) break
            }
            val began = System.nanoTime()
            val clock = SystemClock.uptimeMillis()  // the clock finger events are stamped with
            if (!shown) {
                // (In the background without its screen, as the settings say: the game goes on unseen.)
                NativeEngine.gameFrame(h, delta, clock, null)
                Thread.sleep(FRAME_MS)
                continue
            }
            val typing = NativeEngine.gameFrame(h, delta, clock, state)
            synchronized(surfaceLock) { surface?.let { NativeEngine.gameDraw(h, it, pictureWidth, pictureHeight) } }
            longest = maxOf(longest, (System.nanoTime() - began) / 1_000_000)
            if (clock - longestSince >= 10_000) {
                if (longest > 100) android.util.Log.i("krolmeister", "longest frame of the last ${(clock - longestSince) / 1000} s: $longest ms")
                longest = 0
                longestSince = clock
            }
            if (typing != typingRow) onScreen { setTyping(typing) }
            // (A program's box the frame showed, with DebugOutput on: shown over the game, whose frames wait for its
            // OK.)
            NativeEngine.gameBox(h)?.let { box ->
                boxUp = true
                onScreen { showProgramBox(box) }
            }
            NativeEngine.gameCopied(h)?.let { copied ->
                onScreen {
                    val clip = getSystemService(Context.CLIPBOARD_SERVICE) as? android.content.ClipboardManager
                    clip?.setPrimaryClip(android.content.ClipData.newPlainText("Krolmeister", copied))
                }
            }
            // (A picture of the screen the player took, kept in Downloads.)
            if (frames % 10 == 0) NativeEngine.gameTakePicture(h)?.let { keepPicture(it) }
            // (An award's picture, where the player chose to have this game's written, kept in Pictures.)
            if (frames % 10 == 5) {
                val name = arrayOfNulls<String>(1)
                NativeEngine.gameTakeAwardPicture(h, name)?.let { keepAwardPicture(name[0] ?: "Award.png", it) }
            }
            if (BuildConfig.KROL_EMULATION && isModern) {
                val only = state[5] != 0
                if (only != sceneOnly) {
                    sceneOnly = only
                    onScreen {
                        rootView.requestLayout()
                        rootView.post { placePicture() }
                    }
                }
                if (frames % 2 == 0) {
                    val json = NativeEngine.gameFacts(h)
                    if (json != null && json != lastFacts) {
                        lastFacts = json
                        onScreen { showFacts(json) }
                    }
                }
            }
            // What may be typed is asked for afresh while typing goes on: it changes with the place.
            if (typing >= 0 && frames % 10 == 0) {
                val chars = NativeEngine.gameTypingChars(h)?.map { it.toInt() and 0xFF }?.toSet()
                if (chars != typingChars) onScreen {
                    typingChars = if (chars.isNullOrEmpty()) null else chars
                    controls.keyboard.allowed = typingChars
                    controls.invalidate()
                }
            }
            // The player's choices on the game's set-up page are kept as soon as they change,
            // so that they survive however the app is closed.
            if (++frames % 30 == 0) {
                val settings = NativeEngine.gameSettings(h)
                if (settings != null && !settings.contentEquals(settingsKept)) {
                    settingsKept = settings
                    prefs.setGameSettings(game, settings)
                }
            }
            if (state[4] != 0 && !boxUp) {
                // "Exit Game" in the game's own menu: leave as if the player had gone back. (Where the game's
                // program ended with a message of its own, it is shown first; a program's box up now is closed
                // first.)
                leaving = true
                val ended = NativeEngine.gameEndMessage(h)
                onScreen {
                    if (ended == null) finish() else {
                        val caption = ended.substringBefore('\n')
                        AlertDialog.Builder(this).setTitle(caption.ifEmpty { null }).setMessage(ended.substringAfter('\n'))
                            .setPositiveButton(android.R.string.ok) { _, _ -> finish() }
                            .setOnCancelListener { finish() }
                            .show()
                    }
                }
            }
            // The game's pointer stays on screen for a while after it was last used.
            if (state[1] != 0) usedAt = clock
            val seconds = pointerSeconds
            // In the modern view the picture is touched directly: the pointer shows only for a mouse, or with the pad
            // on.
            val direct = isModern && controls.bare
            var show = (!direct || controls.mouseActive) && (seconds == 0 || (usedAt != 0L && clock - usedAt < seconds * 1000L))
            // A test aid of the debug build: `--es debug_pointer "X,Y"` holds the pointer at that place of the game's
            // frame.
            debugPointer?.let {
                NativeEngine.gamePointer(h, it[0], it[1], 0)
                show = true
            }
            if (show != pointerShown) {
                pointerShown = show
                NativeEngine.gameShowPointer(h, show)
            }
            if ((state[0] != 0) != arrows || state[2] != shareX || state[3] != shareY || state[6] != slider || (state[7] != 0) != space) {
                arrows = state[0] != 0
                space = state[7] != 0
                val spaceWanted = space
                slider = state[6]
                val slide = slider
                shareX = state[2]
                shareY = state[3]
                val (wanted, x, y) = Triple(arrows, shareX / 1000f, shareY / 1000f)
                onScreen {
                    controls.wantsArrows = wanted
                    controls.wantsSpace = spaceWanted
                    controls.wantsSlider = slide != 0
                    controls.sliderShare = (slide - 1).coerceAtLeast(0) / 1000f
                    controls.setPointerShare(x, y)
                }
            }
            if (state[8] != scrollWays) {
                scrollWays = state[8]
                val ways = scrollWays
                onScreen { controls.scrollWays = ways }
            }
        }
        while (true) handOver(forGame.poll() ?: break, h)
        NativeEngine.stopGame(h)
    }

    private fun handOver(work: (Long) -> Unit, h: Long) {
        try {
            work(h)
        } catch (e: Exception) {
            android.util.Log.e("krolmeister", "handed to the game: $e")
        }
    }

    override fun onPause() {
        super.onPause()
        resumed = false
        if (handle == 0L) return
        inBackground = true
        val background = prefs.get(Prefs.BACKGROUND)
        goOnInBackground = background != 0
        // Keep the player's progress whenever the game leaves the screen: made on the game's own thread as the frame
        // it is running ends, and written there; opening the game again waits for it (Saves.whenWritten).
        val uri = intent.data
        val game = uri.toString()
        val context = applicationContext
        if (uri != null) Saves.writing(uri)
        val asked = toGame { h ->
            try {
                when (background) {
                    0 -> NativeEngine.pauseGame(h, true)
                    1 -> NativeEngine.quietGame(h, true)
                    else -> {}
                }
                NativeEngine.gameSettings(h)?.let { prefs.setGameSettings(game, it) }
                val bytes = NativeEngine.saveGame(h)
                if (uri != null && bytes != null) {
                    Saves.write(context, uri, bytes)
                    android.util.Log.i("krolmeister", "progress kept as the game left the screen (${bytes.size} bytes)")
                }
            } finally {
                if (uri != null) Saves.written(uri)
            }
        }
        if (!asked && uri != null) Saves.written(uri)
    }

    override fun onResume() {
        super.onResume()
        resumed = true
        inBackground = false
        if (wantsModern() != isModern && handle != 0L) {
            // The view was changed in the settings: the screen is built afresh in the other (a game on the Lua
            // engine changes where it stands, see switchInPlace).
            if (inPlaceGame) switchInPlace() else {
                recreate()
                return
            }
        }
        applySettings()
        applyGameChoices()
        applyLibrarySettings()
        controls.bare = isModern && prefs.get(Prefs.MODERN_PAD) == 0
        controls.arrange()  // a setting may have changed which controls show, and where
        modern?.settingsChanged()
        focusGame()
        val paused = pausedByPlayer
        toGame { NativeEngine.pauseGame(it, paused) }
    }

    override fun onDestroy() {
        running = false
        watchThread?.join()
        if (gameThread != null) {
            // The game's thread ends by itself once it has done what it was handed (the save asked as the game left
            // among it) and lets the game go; nothing here waits for it.
            playing = false
            forGame.add { }
        } else if (handle != 0L) {
            NativeEngine.stopGame(handle)
        }
        handle = 0L
        super.onDestroy()
    }

    companion object {
        /** Set across a change of view: the game is to go on at once when the screen is built again. */
        private var goOnAfterSwitch = false
        const val WATCH_SECONDS = "watch_seconds"  // a test aid: see MainActivity
        private const val FRAME_MS = 33L
        private const val TICK_NANOS = 1_000_000_000L / 30  // a frame of the game: the same 30 a second on every platform
        private const val KEY_BACKSPACE = 8
        private const val KEY_ENTER = 13

        /**
         * A key's Windows number from Android's number for it, 0 for keys with none here. (The one table each
         * platform keeps for itself: every platform numbers keys its own way.)
         */
        fun windowsKey(keyCode: Int): Int = when (keyCode) {
            in KeyEvent.KEYCODE_A..KeyEvent.KEYCODE_Z -> 65 + (keyCode - KeyEvent.KEYCODE_A)
            in KeyEvent.KEYCODE_0..KeyEvent.KEYCODE_9 -> 48 + (keyCode - KeyEvent.KEYCODE_0)
            in KeyEvent.KEYCODE_NUMPAD_0..KeyEvent.KEYCODE_NUMPAD_9 -> 96 + (keyCode - KeyEvent.KEYCODE_NUMPAD_0)
            in KeyEvent.KEYCODE_F1..KeyEvent.KEYCODE_F12 -> 112 + (keyCode - KeyEvent.KEYCODE_F1)
            KeyEvent.KEYCODE_DEL -> 8
            KeyEvent.KEYCODE_TAB -> 9
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER -> 13
            KeyEvent.KEYCODE_SHIFT_LEFT, KeyEvent.KEYCODE_SHIFT_RIGHT -> 16
            KeyEvent.KEYCODE_CTRL_LEFT, KeyEvent.KEYCODE_CTRL_RIGHT -> 17
            KeyEvent.KEYCODE_ALT_LEFT, KeyEvent.KEYCODE_ALT_RIGHT -> 18
            KeyEvent.KEYCODE_ESCAPE -> 27
            KeyEvent.KEYCODE_SPACE -> 32
            KeyEvent.KEYCODE_PAGE_UP -> 33
            KeyEvent.KEYCODE_PAGE_DOWN -> 34
            KeyEvent.KEYCODE_MOVE_END -> 35
            KeyEvent.KEYCODE_MOVE_HOME -> 36
            KeyEvent.KEYCODE_DPAD_LEFT -> 37
            KeyEvent.KEYCODE_DPAD_UP -> 38
            KeyEvent.KEYCODE_DPAD_RIGHT -> 39
            KeyEvent.KEYCODE_DPAD_DOWN -> 40
            KeyEvent.KEYCODE_FORWARD_DEL -> 46
            KeyEvent.KEYCODE_GRAVE -> 192
            else -> 0
        }
        private const val TYPING_MARGIN = 12  // game rows kept clear under the text being typed
    }
}
