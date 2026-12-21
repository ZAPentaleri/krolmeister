// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapShader
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Rect
import android.graphics.RectF
import android.graphics.Shader
import android.graphics.Typeface
import android.os.SystemClock
import android.text.Layout
import android.text.StaticLayout
import android.text.TextPaint
import android.view.MotionEvent
import android.view.View
import org.json.JSONObject
import java.util.Random

/**
 * The modern view's own layer (DD-003), drawn over the whole screen: the margins' texture, the controls
 * that stand in for the game's bar, the caption band and replies, and the inventory.
 *
 * The controls go in the margin beside the picture when the screen leaves room there; otherwise along
 * the top of the picture, see-through, in places a survey of the game found to cover nothing that can
 * be touched for the most part (tests/survey_places.py). A touch that lands on nothing of this layer's
 * is passed on to the layer beneath, which turns it into the game's pointer.
 */
class ModernView(context: Context, private val prefs: Prefs) : View(context) {
    interface Host {
        /** See NativeEngine.gameAct. */
        fun act(what: Int, number: Int)
        fun itemPicture(item: Int): Bitmap?
        /** A part of the scene picture as it is drawn now ([area] in the picture's own measure); [given] receives what
         *  part was given. */
        fun sceneArea(area: Rect, given: Rect): Bitmap?
        /** Whether the game is being played with a pointer (a mouse, or the steering pad) and not by touching the
         *  picture. */
        fun pointing(): Boolean
        /** The title of the game being played. */
        fun gameTitle(): String
        /** The rows of the scene picture (in its own measure) that the captions cover now; -1, -1 for none. */
        fun covered(top: Int, bottom: Int)
        /** A row of the app's menu was chosen: "continue", "new", "second", "settings", "help", "credits", "more",
         *  "exit", "save-new", or "saved" with a saved game's [name]. */
        fun menu(what: String, name: String)
        /** A test aid: whether the pointer's point (where a click lands) is to be marked. */
        fun markPoint(): Boolean
        fun pauseToggled()
        fun openSettings()
        fun switchView()
        fun toggleKeyboard()
        /** A character typed by one of this layer's own controls (the space bar). */
        fun typed(code: Int)
        /** A touch that is not this layer's. */
        fun passOn(e: MotionEvent): Boolean
    }

    lateinit var host: Host
    // (The controls' look the game asks for.)
    val theme: ModernTheme get() = when {
        facts?.theme == "wood" -> ModernTheme.wood  // (a character's own look, as the engine names it)
        facts?.squareOnBlack == true -> ModernTheme.squareOnBlack
        facts?.controls == "violetOnPlum" -> ModernTheme.violetOnPlum
        else -> ModernTheme.roundOnBlue
    }
    var paused = false
        set(value) {
            field = value
            invalidate()
        }
    var facts: Facts? = null
        set(value) {
            field = value
            // (Where the game keeps its own inventory pop-up up, the inventory shown follows it, an item in hand
            // or not; otherwise it is the app's, put away as an item is taken.)
            val wasGames = gamesInventory
            gamesInventory = value?.inGame == true && value.inventoryClose >= 0
            if (gamesInventory) inventoryOpen = true
            else if (wasGames || value?.inGame != true || value.held != -1) inventoryOpen = false
            if (value?.menu != null && SystemClock.uptimeMillis() - menuAskedMs < 2000) {
                // (The game's menu, opened for one of the stand-ins: straight to its saved games, or a quick save.)
                when (menuAsked) {
                    SAVES -> { menuSaves = true; menuPage = 0; savesOnly = true }
                    QUICKSAVE -> { menuHidden = true; host.menu("quicksave", "") }
                    QUIT -> { menuHidden = true; host.menu("quit", "") }
                }
                menuAsked = -1
            }
            if (value?.menu == null) {
                savesOnly = false
                menuHidden = false
            }
            arrange()
        }
    // (A stand-in pressed: the game's menu is asked for, and acted on when it comes.)
    private var menuAsked = -1
    private var menuAskedMs = 0L
    private var savesOnly = false     // the saved games were opened from the bar: Back goes back to the game
    private var menuHidden = false    // the menu is up only for a quick save or leaving: it is not drawn
    /** Where the picture is on screen, and whether it is the scene picture alone (not one of the game's whole
     *  screens). */
    private val picture = RectF()
    private var sceneOnly = false
    private var style = CaptionStyle(prefs)

    private class Control(val id: Int, val box: RectF, val overPicture: Boolean)

    private val controls = ArrayList<Control>()
    private val replyBoxes = ArrayList<RectF>()
    private val itemBoxes = ArrayList<Pair<Int, RectF>>()
    private val panel = RectF()
    private var inventoryOpen = false
    private var gamesInventory = false  // the inventory shown is the game's own pop-up (Facts.inventoryClose)
    private var owns = false           // the gesture under way began on something of this layer's
    private var pressed: Control? = null
    private var pressedReply = -1
    private var lastTouchMs = SystemClock.uptimeMillis()
    private var expandedUntilMs = 0L    // while a puzzle runs with the controls over the picture, they are folded away
    private val density = resources.displayMetrics.density
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val path = Path()
    private var texture: BitmapShader? = null
    private var faceFor: ModernTheme? = null
    private var face: BitmapShader? = null
    private val faceMatrix = android.graphics.Matrix()

    /** The round controls' patterned face for the theme now in use, made once per theme; null for a plain face. */
    private fun faceShader(): BitmapShader? {
        val t = theme
        if (faceFor !== t) {
            faceFor = t
            face = t.faceTexture()?.let { BitmapShader(it, Shader.TileMode.REPEAT, Shader.TileMode.REPEAT) }
        }
        return face
    }

    fun place(pictureOnScreen: RectF, sceneOnly: Boolean) {
        picture.set(pictureOnScreen)
        this.sceneOnly = sceneOnly
        arrange()
    }

    /** The player's settings may have changed. */
    fun settingsChanged() {
        style = CaptionStyle(prefs)
        arrange()
    }

    private fun folded() = (facts?.puzzle == true || facts?.screen == "phone" || facts?.screen == "notebook") && controls.any { it.overPicture } && SystemClock.uptimeMillis() > expandedUntilMs

    private fun arrange() {
        controls.clear()
        val f = facts
        if (width == 0 || picture.isEmpty) {
            invalidate()
            return
        }
        // (made smaller only if the bar cannot fit otherwise: see balanced)
        var size = prefs.get(Prefs.MODERN_SIZE) * density
        val pad = MARGIN_DP * density
        val gap = 10 * density
        // (The game's own Menu and Help are not shown in this view: Options, Load and Save stand in their place at the
        // bar's head, and Quit at its end, in every game, as on the later games' own bars. The menu itself is still
        // opened by the keyboard's Escape.)
        val inBar = sceneOnly && f != null
        val bar = if (inBar) listOf(SETTINGS, SAVES, QUICKSAVE) + gameBar(f!!) + QUIT else emptyList()
        val asked = prefs.get(Prefs.SHIMMER) == 1 && prefs.get(Prefs.SHIMMER_EVERY) == 0 && sceneOnly
        val own = (if (asked) listOf(SHIMMER_NOW) else emptyList()) + listOf(PAUSE) + (if (inBar) emptyList() else listOf(SETTINGS)) + listOf(VIEW) +
            (if (f?.typing == true || prefs.showKeyboard == Prefs.SHOW_ALWAYS) listOf(KEYBOARD) else emptyList()) +
            (if (f?.space == true) listOf(SPACE) else emptyList())
        val where = prefs.get(Prefs.MODERN_WHERE)
        val sideRoom = picture.left >= size + 2 * pad && width - picture.right >= size + 2 * pad
        val topRoom = picture.top >= size + 2 * pad
        // (A rule for every bar too long for its side's height, as game 16's: the controls that do not fit move, in
        // their order, to the head of the other side's column, at the same size; only if both are then too long are all
        // the controls made smaller alike, just enough to fit.)
        fun fits(n: Int, s: Float, g: Float) = n * s + (n - 1) * g <= height - 2 * pad
        fun balanced(bar: List<Int>, own: List<Int>): Pair<List<Int>, List<Int>> {
            if (fits(bar.size, size, gap)) return bar to own
            val most = maxOf(1, ((height - 2 * pad + gap) / (size + gap)).toInt())
            val left = bar.take(most)
            val right = bar.drop(most) + own
            if (!fits(right.size, size, gap)) {
                val n = maxOf(left.size, right.size)
                size = ((height - 2 * pad - (n - 1) * gap) / n).coerceAtLeast(1f)
            }
            return left to right
        }
        fun column(ids: List<Int>, cx: Float) {
            val total = ids.size * size + (ids.size - 1) * gap
            var y = (height - total) / 2
            for (id in ids) {
                controls.add(Control(id, RectF(cx - size / 2, y, cx + size / 2, y + size), false))
                y += size + gap
            }
        }
        fun row(ids: List<Int>, cy: Float, fromRight: Boolean) {
            val total = ids.size * size + (ids.size - 1) * gap
            var x = if (fromRight) width - pad - total else pad
            for (id in ids) {
                controls.add(Control(id, RectF(x, cy - size / 2, x + size, cy + size / 2), false))
                x += size + gap
            }
        }
        if (where != WHERE_TOP && sideRoom) {
            val (left, right) = balanced(bar, own)
            column(left, picture.left / 2)
            column(right, (picture.right + width) / 2)
        } else if (where != WHERE_TOP && topRoom) {
            row(bar, picture.top / 2, false)
            row(own, picture.top / 2, true)
        } else if (where == WHERE_BESIDE && picture.left >= size * 0.6f) {
            // Asked for beside the picture although the margin is narrow: they overlap its edge a little.
            val (left, right) = balanced(bar, own)
            column(left, maxOf(picture.left / 2, size / 2 + 2 * density))
            column(right, minOf((picture.right + width) / 2, width - size / 2 - 2 * density))
        } else if (sceneOnly) {
            // Along the top of the picture, where the survey of the game found room (shares of the picture's size).
            fun over(ids: List<Int>, start: Float) = ids.forEachIndexed { i, id ->
                val l = picture.left + (start + i * TOP_STEP) * picture.width()
                val t = picture.top + TOP_Y * picture.height()
                controls.add(Control(id, RectF(l, t, l + TOP_W * picture.width(), t + TOP_H * picture.height()), true))
            }
            over(bar, TOP_BAR_START)
            over(own, maxOf(TOP_OWN_START, TOP_BAR_START + bar.size * TOP_STEP))  // (never over a long bar's end)
        }
        invalidate()
    }

    // The game's own bar buttons as the modern bar shows them: not its Menu and Help; and, where the game keeps money,
    // the money always, with its amount on it (DD-026), in the place of the game's own button
    // for it where the bar has one (the purse of the games whose logic is in their data chunks, game 22's and game
    // 24's coin button), otherwise at the
    // bar's end. (Game 15's Nancy and the pachinko balls of game 23 have no button of their own: the amount is
    // the game's own count, kept where its bar does not show it.)
    private fun gameBar(f: Facts): List<Int> {
        // (Nor the game's own save, load, options and quit buttons, whose places the app's own stand-ins take; nor its
        // money's button while the game does not show its money.)
        val ids = f.bar.filter { it.id != MENU && it.id != HELP && it.role !in OWN_STAND_INS }
        if (f.money == null) return ids.filter { !isMoneyButton(it) }.map { it.id }
        val at = ids.indexOfFirst { isMoneyButton(it) }
        if (at < 0) return ids.map { it.id } + MONEY
        return ids.filterIndexed { i, b -> i == at || !isMoneyButton(b) }.map { if (isMoneyButton(it)) MONEY else it.id }
    }
    private fun isMoneyButton(b: Facts.Button) = b.id == PURSE || b.role == "money"
    /** The game's own button for its money, if the bar has one. */
    private fun moneyButton(f: Facts?) = f?.bar?.firstOrNull { isMoneyButton(it) }
    /** Whether the money's control only shows the money: pressing it does nothing in the game, as where the game has no
     *  button for it, or its button is not on its bar now (games 22 and 24 show theirs only once there are coins). */
    private fun moneyShowOnly(f: Facts?) = (f?.money?.button ?: -1) < 0 || moneyButton(f) == null

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) = arrange()

    // ── touch ────────────────────────────────────────────────────────────

    private fun controlAt(x: Float, y: Float): Control? {
        val all = if (folded()) controls.filter { it.id == FOLD_HANDLE } else controls
        return all.lastOrNull { it.box.contains(x, y) }
    }

    // While paused, the game carries on only from a press on its Play mark (PlayOverlay).
    private val playOverlay = PlayOverlay(this, markDp = 34f, back = 0.5f, high = 0.7f, tip = 0.8f) { host.pauseToggled() }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        lastTouchMs = SystemClock.uptimeMillis()
        if (facts?.menu != null) return touchMenu(e)
        if (paused) {
            playOverlay.touch(e)
            return true
        }
        if (e.actionMasked == MotionEvent.ACTION_DOWN) {
            val x = e.x
            val y = e.y
            pressed = controlAt(x, y)
            pressedReply = if (pressed == null && sceneOnly && facts?.inGame == true && !inventoryOpen) replyBoxes.indexOfFirst { it.contains(x, y) } else -1
            owns = pressed != null || pressedReply >= 0 || inventoryOpen
            invalidate()
            if (!owns) return host.passOn(e)
            return true
        }
        if (!owns) return host.passOn(e)
        if (e.actionMasked == MotionEvent.ACTION_UP) {
            val x = e.x
            val y = e.y
            val c = pressed
            if (inventoryOpen && c == null && gamesInventory) {
                // (The game's pop-up: a tap in it is its own click, on an item or on none (-1); a tap off it closes it
                // as its own close control does. The game says when it is up.)
                val item = itemBoxes.firstOrNull { it.second.contains(x, y) }?.first
                val close = facts?.inventoryClose ?: -1
                if (item != null || panel.contains(x, y)) host.act(1, item ?: -1)
                else if (close >= 0) host.act(0, close)
            } else if (inventoryOpen && c == null) {
                itemBoxes.firstOrNull { it.second.contains(x, y) }?.let { host.act(1, it.first) }
                inventoryOpen = false
            } else if (c != null && c.box.contains(x, y)) {
                press(c.id)
            } else if (pressedReply >= 0 && pressedReply < replyBoxes.size && replyBoxes[pressedReply].contains(x, y)) {
                host.act(2, pressedReply)
            }
        }
        if (e.actionMasked == MotionEvent.ACTION_UP || e.actionMasked == MotionEvent.ACTION_CANCEL) {
            pressed = null
            pressedReply = -1
            owns = false
        }
        invalidate()
        return true
    }

    private fun press(id: Int) {
        if (folded()) {
            expandedUntilMs = SystemClock.uptimeMillis() + 4000
            postInvalidateDelayed(4100)
            return
        }
        if (id == VIEW) return host.switchView()
        if (id != PAUSE && id != SETTINGS && id != KEYBOARD && id != SHIMMER_NOW && id != SPACE && facts?.inGame != true) return
        if (id == HELP) return  // switched off for now: see drawControl
        when (id) {
            SHIMMER_NOW -> shimmerNow()
            PAUSE -> host.pauseToggled()
            SETTINGS -> host.openSettings()
            KEYBOARD -> host.toggleKeyboard()
            SPACE -> host.typed(' '.code)
            // (The money: pressed, it does what the game's own button for it does; where that only shows the money,
            // it does nothing.)
            MONEY -> {
                val f = facts
                val m = f?.money ?: return
                if (moneyShowOnly(f) || moneyButton(f)?.off == true) return
                if (!gamesInventory) inventoryOpen = false
                host.act(0, m.button)
            }
            SAVES, QUICKSAVE, QUIT -> {
                // (Only when the game's own menu could be opened now.)
                val menu = facts?.bar?.firstOrNull { it.id == MENU }
                if (menu == null || menu.off) return
                inventoryOpen = false
                menuAsked = id
                menuAskedMs = SystemClock.uptimeMillis()
                host.act(0, menu.engineId)
            }
            INVENTORY -> {
                val f = facts
                // (The game's pop-up up: its button closes it, as the pop-up's own close control.)
                if (gamesInventory && f != null && f.inventoryClose >= 0) return host.act(0, f.inventoryClose)
                if (f != null && f.held == -1 && f.bar.firstOrNull { it.id == INVENTORY }?.off != true) inventoryOpen = !inventoryOpen
                // puts back what is in hand, clears the "something new" mark, or makes the switched-off remark
                host.act(0, INVENTORY)
            }
            else -> {
                // (The game's pop-up stays as the game keeps it: the game says whether the press is taken.)
                if (!gamesInventory) inventoryOpen = false
                host.act(0, facts?.bar?.firstOrNull { it.id == id }?.engineId ?: id)
            }
        }
    }

    /** A press of one of the bar's stand-ins from the keyboard. */
    fun shortcut(id: Int) {
        if (sceneOnly && facts?.bar?.any { it.id == id } == true) press(id)
        invalidate()
    }

    // ── drawing ──────────────────────────────────────────────────────────

    private fun strength(): Float {
        val least = minOf(prefs.get(Prefs.MODERN_LEAST), prefs.get(Prefs.MODERN_MOST)) / 100f
        val most = prefs.get(Prefs.MODERN_MOST) / 100f
        val seconds = prefs.get(Prefs.MODERN_SECONDS)
        if (seconds == 0 || pressed != null) return most
        val idle = SystemClock.uptimeMillis() - lastTouchMs
        val hold = seconds * 1000L
        if (idle < hold) {
            postInvalidateDelayed(hold - idle)
            return most
        }
        if (prefs.get(Prefs.LESS_MOVEMENT) == 1) return least
        val t = ((idle - hold) / FADE_MS).coerceIn(0f, 1f)
        if (t < 1f) postInvalidateOnAnimation()
        return most + (least - most) * t
    }

    private fun shade(argb: Int, share: Float) = (argb and 0x00FFFFFF) or ((((argb ushr 24) * share).toInt().coerceIn(0, 255)) shl 24)

    override fun onDraw(canvas: Canvas) {
        facts?.let { f ->
            if (f.menu != null) {
                if (!menuHidden) drawMenu(canvas, f)
                return
            }
        }
        menuSaves = false  // (the menu opens at its first page each time)
        if (picture.isEmpty) return
        // The margins: the look's texture, or black (always with square controls); and a fine edge where they meet the
        // picture.
        if (prefs.get(Prefs.MARGIN_TEXTURE) == 1 && facts?.squareOnBlack != true) {
            val shader = texture ?: BitmapShader(theme.texture(), Shader.TileMode.REPEAT, Shader.TileMode.REPEAT).also { texture = it }
            paint.shader = shader
            paint.style = Paint.Style.FILL
            paint.alpha = 255
            canvas.drawRect(0f, 0f, picture.left, height.toFloat(), paint)
            canvas.drawRect(picture.right, 0f, width.toFloat(), height.toFloat(), paint)
            canvas.drawRect(picture.left, 0f, picture.right, picture.top, paint)
            canvas.drawRect(picture.left, picture.bottom, picture.right, height.toFloat(), paint)
            paint.shader = null
            paint.style = Paint.Style.STROKE
            paint.strokeWidth = 3 * density
            paint.color = theme.edge
            canvas.drawRect(picture.left - 1.5f * density, picture.top - 1.5f * density, picture.right + 1.5f * density, picture.bottom + 1.5f * density, paint)
        }
        val f = facts
        if (sceneOnly && f != null && f.inGame && !inventoryOpen && !paused) drawMarks(canvas, f)
        if (sceneOnly && f != null && f.inGame && !inventoryOpen) {
            val all = f.captions
            if (all != null) {
                // (Through the common interface: every word the game shows now, each drawn the same way whatever the
                // game, in the app's caption style; one the game's captions setting would take away only with the app's
                // captions on. The replies in their order, each chosen by its number.)
                val lines = all.filter { it.kind != "reply" && it.shown && (!it.gated || style.on) }
                val answers = all.filter { it.kind == "reply" && it.shown && it.action >= 0 }.sortedBy { it.action }
                val caption = lines.joinToString("\n") { Facts.plain(it.text) }.trim()
                CaptionPainter.draw(canvas, picture, style, caption, answers.map { Facts.plain(it.text) }, theme.reply, density, replyBoxes, captionArea,
                    style.inkFor(lines.firstOrNull()?.ink ?: "", style.color), answers.map { style.inkFor(it.ink, theme.reply) })
            } else {
                val shows = f.kind == "notice" || style.on
                val caption = if (shows) Facts.plain(f.text) else ""
                CaptionPainter.draw(canvas, picture, style, caption, f.replies.map { Facts.plain(it) }, theme.reply, density, replyBoxes, captionArea,
                    style.inkFor(f.ink, style.color), f.replies.indices.map { style.inkFor(f.replyInks.getOrElse(it) { "" }, theme.reply) })
            }
        } else {
            replyBoxes.clear()
            captionArea.setEmpty()
        }
        // The rows covered, in the scene picture's own measure, are told to the engine whenever they change.
        var rowsTop = -1
        var rowsBottom = -1
        if (!captionArea.isEmpty && f != null && picture.height() > 0) {
            val perRow = f.view.height() / picture.height()
            rowsTop = ((captionArea.top - picture.top) * perRow).toInt().coerceAtLeast(0)
            rowsBottom = kotlin.math.ceil((captionArea.bottom - picture.top) * perRow).toInt().coerceAtMost(f.view.height())
        }
        if (rowsTop != coveredTop || rowsBottom != coveredBottom) {
            coveredTop = rowsTop
            coveredBottom = rowsBottom
            host.covered(rowsTop, rowsBottom)
        }
        val floating = strength()
        val fold = folded()
        for (c in controls) {
            if (fold && c.id != FOLD_HANDLE) continue
            drawControl(canvas, c, if (c.overPicture) (if (fold) floating * 0.6f else floating) else 1f, f)
        }
        if (inventoryOpen && f != null) drawInventory(canvas, f)
        if (sceneOnly && f != null && f.pointerShape.isNotEmpty()) drawPointer(canvas, f)
        if (paused) playOverlay.draw(canvas, paint)
    }

    // ── marks over what can be touched ───────────────────────────────────

    private var shimmerAskedMs = -1_000_000L
    private val markBox = RectF()
    private val captionArea = RectF()
    private var coveredTop = -1
    private var coveredBottom = -1
    private val redraw = Runnable { invalidate() }

    /** Makes the things in the scene shimmer once, now. */
    fun shimmerNow() {
        shimmerAskedMs = SystemClock.uptimeMillis()
        invalidate()
    }

    /**
     * The marks: an arrow, always showing, where the scene can be left or the view turned; a question mark
     * fading in and out over someone who can be spoken to; and over each thing a shimmer, every so often
     * for a moment. Touches go through them to the picture. With less movement asked for, the question mark
     * and the shimmer are steady, faint marks instead.
     */
    private fun drawMarks(canvas: Canvas, f: Facts) {
        if (f.places.isEmpty() || f.view.width() <= 0 || f.view.height() <= 0) return
        val now = SystemClock.uptimeMillis()
        val still = prefs.get(Prefs.LESS_MOVEMENT) == 1
        var again = Long.MAX_VALUE  // how soon the marks must be drawn again
        var phase = -1f  // how far through a shimmer it is, from 0 to 1; below 0 when there is none
        var style = prefs.get(Prefs.SHIMMER_STYLE).coerceIn(0, 2)
        var turn = 0L    // which shimmer this is, so that what is fetched for one is fetched once
        if (prefs.get(Prefs.SHIMMER) == 1 && f.places.any { it.kind == "thing" }) {
            val lasts = prefs.get(Prefs.SHIMMER_MS).toLong()
            val every = prefs.get(Prefs.SHIMMER_EVERY) * 100L
            if (still) {
                // With less movement asked for: the thing is held a little brightened, and nothing moves.
                if (every > 0 || now - shimmerAskedMs < 3000) {
                    phase = 0.5f
                    style = STYLE_LIFT
                    turn = now / 2000
                    again = if (every == 0L) 3000 - (now - shimmerAskedMs) else 2000 - now % 2000
                }
            } else {
                var into = now - shimmerAskedMs
                turn = shimmerAskedMs
                if (every > 0 && now % every < into) {
                    into = now % every
                    turn = now / every
                }
                if (into in 0 until lasts) {
                    phase = into.toFloat() / lasts
                    again = 16
                } else if (every > 0) {
                    again = every - now % every
                }
            }
        }
        // While a mouse or the steering pad is in use the pointer itself says what it is over, so the shimmer and
        // the question marks are left out (unless they are asked for then too).
        val pointing = host.pointing() && prefs.get(Prefs.MARKS_POINTING) == 0
        if (pointing) phase = -1f
        val arrows = prefs.get(Prefs.ARROWS) == 1
        val people = !pointing && prefs.get(Prefs.QMARKS) == 1 && f.places.any { it.kind == "person" }
        var asking = 0.75f
        if (people && !still) {
            val period = longArrayOf(5000, 3200, 1800)[prefs.get(Prefs.QMARK_SPEED).coerceIn(0, 2)]
            asking = 0.12f + 0.78f * (0.5f - 0.5f * kotlin.math.cos(2 * Math.PI * (now % period) / period).toFloat())
            again = minOf(again, 33)
        }
        // Each style's usual strength (sweep 50%, lift 80%, twinkles 45%), made
        // fainter or stronger by the setting.
        val strength = floatArrayOf(0.5f, 0.8f, 0.45f)[style] * floatArrayOf(0.6f, 0.8f, 1f, 1.25f, 1.5f)[prefs.get(Prefs.SHIMMER_STRENGTH).coerceIn(0, 4)] *
            (if (still) 0.5f else 1f)
        val glint = intArrayOf(theme.line, 0xFFFFFFFF.toInt(), 0xFFE8C860.toInt())[prefs.get(Prefs.SHIMMER_COLOR).coerceIn(0, 2)]
        val sx = picture.width() / f.view.width()
        val sy = picture.height() / f.view.height()
        canvas.save()
        canvas.clipRect(picture)
        for (p in f.places) {
            markBox.set(picture.left + p.area.left * sx, picture.top + p.area.top * sy, picture.left + p.area.right * sx, picture.top + p.area.bottom * sy)
            when (p.kind) {
                "go" -> if (arrows) drawArrow(canvas, p.way, markBox)
                "person" -> if (people) {
                    // Over the head where the engine could find it: a small place about that point stands in for the
                    // person's.
                    p.head?.let { h -> markBox.set(picture.left + h[0] * sx, picture.top + h[1] * sy, picture.left + h[0] * sx, markBox.bottom) }
                    drawAsking(canvas, markBox, asking)
                }
                else -> if (phase >= 0f) drawShimmer(canvas, glowOf(p, f, sx, sy), style, phase, strength, glint, sx, sy, f, turn)
            }
        }
        canvas.restore()
        paint.shader = null
        paint.alpha = 255
        removeCallbacks(redraw)
        if (again != Long.MAX_VALUE) postDelayed(redraw, maxOf(again, 16))
    }

    /** A see-through arrow in the middle of a way to move, pointing the way it leads. */
    private fun drawArrow(canvas: Canvas, leads: String, box: RectF, wanted: Float = prefs.get(Prefs.ARROW_SIZE) * density,
                          share: Float = prefs.get(Prefs.ARROW_ALPHA) / 100f, slim: Boolean = false) {
        // Which drawing each way gets: a move to the left or right is the bent arrow, and a
        // turn of the view at its edge is the plain one. Below, "turn-left" and "turn-right" name the bent drawing.
        val way = when (leads) {
            "left" -> "turn-left"
            "right" -> "turn-right"
            "turn-left" -> "left"
            "turn-right" -> "right"
            // (The view turned up, down or to a corner at its edge: the plain arrow that way.)
            "turn-up" -> "up"
            "turn-down" -> "down"
            "turn-up-left" -> "up-left"
            "turn-up-right" -> "up-right"
            "turn-down-left" -> "down-left"
            "turn-down-right" -> "down-right"
            else -> leads
        }
        val u = minOf(wanted, maxOf(minOf(box.width(), box.height()) * 0.9f, wanted * 0.6f)) / 2
        var cx = box.centerX().coerceIn(picture.left + u, picture.right - u)
        var cy = box.centerY().coerceIn(picture.top + u, picture.bottom - u)
        if (slim) {
            // As a pointer: its tip is at the point (the middle of the box), so the arrow lies back from there.
            cx = box.centerX()
            cy = box.centerY()
            when (way) {
                "left" -> cx += 0.8f * u
                "forward", "up" -> cy += 0.8f * u
                "back", "down" -> cy -= 0.8f * u
                "turn-left" -> { cx += 0.8f * u; cy += 0.25f * u }
                "turn-right" -> { cx -= 0.8f * u; cy += 0.25f * u }
                "around" -> { cx -= 0.39f * u; cy -= 0.85f * u }
                "up-left" -> { cx += 0.57f * u; cy += 0.57f * u }
                "up-right" -> { cx -= 0.57f * u; cy += 0.57f * u }
                "down-left" -> { cx += 0.57f * u; cy -= 0.57f * u }
                "down-right" -> { cx -= 0.57f * u; cy -= 0.57f * u }
                else -> cx -= 0.8f * u
            }
        }
        path.rewind()
        var lines = false  // drawn in lines, not as a filled shape
        when (way) {
            "turn-left", "turn-right" -> {
                // The view turns that way: the plain arrow's own make again, its tail coming up from below and
                // bending round to the side the head points to.
                val t = if (slim) 0.15f else 0.2f  // half the tail's width
                val head = if (slim) 0.42f else 0.52f
                val leg = -0.4f    // the middle of the tail's rising part
                val line = -0.25f  // the height of the head and of the tail's level part
                val r = 0.4f       // the bend
                path.moveTo((leg - t) * u, 0.8f * u)
                path.lineTo((leg - t) * u, (line + r) * u)
                path.arcTo((leg + r - (r + t)) * u, (line + r - (r + t)) * u, (leg + r + (r + t)) * u, (line + r + (r + t)) * u, 180f, 90f, false)
                path.lineTo(0.2f * u, (line - t) * u)
                path.lineTo(0.2f * u, (line - head) * u)
                path.lineTo(0.8f * u, line * u)
                path.lineTo(0.2f * u, (line + head) * u)
                path.lineTo(0.2f * u, (line + t) * u)
                path.lineTo((leg + r) * u, (line + t) * u)
                path.arcTo((leg + r - (r - t)) * u, (line + r - (r - t)) * u, (leg + r + (r - t)) * u, (line + r + (r - t)) * u, 270f, -90f, false)
                path.lineTo((leg + t) * u, 0.8f * u)
                path.close()
                turn.reset()
                if (way == "turn-left") turn.setScale(-1f, 1f)
                turn.postTranslate(cx, cy)
                path.transform(turn)
            }
            "around" -> {
                // Turn round: the plain arrow's own make (a filled shape, its tail straight-sided), with the tail
                // bent up and over so that the head points back down.
                val t = if (slim) 0.15f else 0.2f  // half the tail's width
                val a = -0.48f                    // the middle of the tail's rising part
                val b = 0.3f                      // the middle of its falling part, and of the head
                val bend = -0.12f                 // the height of the bend's center
                val head = if (slim) 0.42f else 0.52f
                val mid = (a + b) / 2
                val outer = (b - a) / 2 + t
                val inner = (b - a) / 2 - t
                path.moveTo((a - t) * u, 0.8f * u)
                path.lineTo((a - t) * u, bend * u)
                path.arcTo((mid - outer) * u, (bend - outer) * u, (mid + outer) * u, (bend + outer) * u, 180f, 180f, false)
                path.lineTo((b + t) * u, 0.22f * u)
                path.lineTo((b + head) * u, 0.22f * u)
                path.lineTo(b * u, 0.85f * u)
                path.lineTo((b - head) * u, 0.22f * u)
                path.lineTo((b - t) * u, 0.22f * u)
                path.lineTo((b - t) * u, bend * u)
                path.arcTo((mid - inner) * u, (bend - inner) * u, (mid + inner) * u, (bend + inner) * u, 0f, -180f, false)
                path.lineTo((a + t) * u, 0.8f * u)
                path.close()
                path.offset(cx + 0.09f * u, cy)
            }
            else -> {  // a plain arrow, turned the way it leads
                // (It fills a square: as long from tail to tip as its head is wide, so that it weighs the same
                // whichever way it points. The tail's sides are straight and parallel.)
                // (The pointer's arrow is the same, narrower: three fifths as wide as it is long.)
                val tail = if (slim) 0.2f else 0.4f
                val head = if (slim) 0.5f else 0.8f
                path.moveTo(-u * 0.8f, -u * tail)
                path.lineTo(-u * 0.15f, -u * tail)
                path.lineTo(-u * 0.15f, -u * head)
                path.lineTo(u * 0.8f, 0f)
                path.lineTo(-u * 0.15f, u * head)
                path.lineTo(-u * 0.15f, u * tail)
                path.lineTo(-u * 0.8f, u * tail)
                path.close()
                turn.reset()
                turn.setRotate(when (way) {
                    "left" -> 180f; "forward", "up" -> 270f; "back", "down" -> 90f
                    "up-left" -> 225f; "up-right" -> 315f; "down-left" -> 135f; "down-right" -> 45f; else -> 0f
                })
                turn.postTranslate(cx, cy)
                path.transform(turn)
            }
        }
        paint.shader = null
        paint.strokeJoin = Paint.Join.ROUND
        paint.strokeCap = Paint.Cap.ROUND
        paint.style = Paint.Style.STROKE
        // (Every corner is rounded, a little: more would eat into the tail's straight sides.)
        paint.pathEffect = android.graphics.CornerPathEffect(u * 0.09f)
        paint.strokeWidth = (if (lines) 0.5f * u else 0f) + 2 * density
        paint.color = shade(theme.fill, share * 0.6f)
        canvas.drawPath(path, paint)
        paint.color = shade(theme.icon, share)
        if (lines) {
            paint.strokeWidth = 0.5f * u
        } else {
            paint.style = Paint.Style.FILL
        }
        canvas.drawPath(path, paint)
        paint.pathEffect = null
        paint.strokeCap = Paint.Cap.BUTT
        paint.strokeJoin = Paint.Join.MITER
    }
    private val turn = android.graphics.Matrix()

    /** A question mark over the head of someone who can be spoken to: just above their place, or at its top if there is
     *  no room above. */
    private fun drawAsking(canvas: Canvas, box: RectF, share: Float) {
        val size = prefs.get(Prefs.QMARK_SIZE) * density
        // (a regular weight)
        glyph.typeface = android.graphics.Typeface.create("sans-serif", android.graphics.Typeface.NORMAL)
        glyph.textSize = size
        glyph.getTextPath("?", 0, 1, 0f, 0f, path)
        path.computeBounds(extent, true)
        val gap = 6 * density
        val top = if (box.top - gap - extent.height() >= picture.top + gap) box.top - gap - extent.height() else maxOf(box.top, picture.top) + gap
        path.offset(box.centerX() - extent.centerX(), top - extent.top)
        paint.shader = null
        paint.style = Paint.Style.STROKE
        paint.strokeJoin = Paint.Join.ROUND
        paint.strokeWidth = 3 * density
        paint.color = shade(theme.fill, share)
        canvas.drawPath(path, paint)
        paint.style = Paint.Style.FILL
        paint.color = shade(theme.accent, share)
        canvas.drawPath(path, paint)
        paint.strokeJoin = Paint.Join.MITER
    }

    /**
     * What the shimmer needs to know of a thing: where it is on the screen, a soft mask of its shape (solid in
     * its middle, already faint at its edge, gone a little way outside), and points well inside it. No style
     * draws a line round the thing, and the light fades toward its edge: a shape that is only roughly right is
     * not given away.
     */
    private class Glow(val left: Float, val top: Float, val l: Float, val t: Float, val r: Float, val b: Float, val pad: Float, val mask: Bitmap,
                       val inner: List<FloatArray>) {
        var own: Bitmap? = null       // the thing's part of the scene picture, for the lift
        val ownAt = RectF()           // where that part lies on the screen
        var ownTurn = Long.MIN_VALUE  // the shimmer it was fetched for
    }

    private val glows = HashMap<String, Glow>()
    private val markOval = RectF()
    private val markPath = Path()

    private fun glowOf(p: Facts.Place, f: Facts, sx: Float, sy: Float): Glow {
        val shape = if (prefs.get(Prefs.SHIMMER_SHAPE) == 0) p.outline else null
        val key = "${f.view}/${p.area}/${shape?.contentHashCode()}/${picture.left},${picture.top},${picture.width()}"
        glows[key]?.let { return it }
        if (glows.size > 48) glows.clear()
        // The shape on the screen: the outline with its corners eased, or an oval a little larger than the place.
        val path = Path()
        if (shape != null) {
            val n = shape.size / 2
            fun x(i: Int) = picture.left + (shape[(i % n) * 2] + 0.5f) * sx
            fun y(i: Int) = picture.top + (shape[(i % n) * 2 + 1] + 0.5f) * sy
            path.moveTo((x(0) + x(1)) / 2, (y(0) + y(1)) / 2)
            for (i in 0 until n) path.quadTo(x(i + 1), y(i + 1), (x(i + 1) + x(i + 2)) / 2, (y(i + 1) + y(i + 2)) / 2)
            path.close()
        } else {
            markOval.set(picture.left + p.area.left * sx, picture.top + p.area.top * sy, picture.left + p.area.right * sx, picture.top + p.area.bottom * sy)
            markOval.inset(-markOval.width() * 0.08f, -markOval.height() * 0.08f)
            path.addOval(markOval, Path.Direction.CW)
        }
        val box = RectF()
        path.computeBounds(box, true)
        val feather = (minOf(box.width(), box.height()) * 0.14f).coerceIn(5 * sx, 14 * sx)
        val pad = kotlin.math.ceil(feather * 2.5f)
        // (Set on whole dots of the screen, so that the mask covers its layer exactly and leaves no hairline at its
        // edge.)
        val left = kotlin.math.floor(box.left - pad)
        val top = kotlin.math.floor(box.top - pad)
        val w = (kotlin.math.ceil(box.right + pad) - left).toInt().coerceAtLeast(2)
        val h = (kotlin.math.ceil(box.bottom + pad) - top).toInt().coerceAtLeast(2)
        // The mask: the shape blurred, and its falloff then sharpened inward (the cube of how solid it is).
        val blurred = Bitmap.createBitmap(w, h, Bitmap.Config.ALPHA_8)
        val soft = Paint(Paint.ANTI_ALIAS_FLAG)
        soft.maskFilter = android.graphics.BlurMaskFilter(feather * 1.73f, android.graphics.BlurMaskFilter.Blur.NORMAL)
        val drawn = Canvas(blurred)
        drawn.translate(-left, -top)
        drawn.drawPath(path, soft)
        val bytes = java.nio.ByteBuffer.allocate(blurred.rowBytes * h)
        blurred.copyPixelsToBuffer(bytes)
        val row = blurred.rowBytes
        blurred.recycle()
        val colors = IntArray(w * h)
        for (yy in 0 until h) {
            for (xx in 0 until w) {
                val a = bytes.get(yy * row + xx).toInt() and 0xFF
                colors[yy * w + xx] = ((a * a * a / 65025) shl 24) or 0xFFFFFF
            }
        }
        val mask = Bitmap.createBitmap(colors, w, h, Bitmap.Config.ARGB_8888)
        // Points well inside the shape (where the mask is nearly solid), apart from one another, for the twinkles.
        val inner = ArrayList<FloatArray>()
        var seed = ((box.left * 7 + box.top * 13).toLong() % 2147483647L).coerceAtLeast(1)
        fun chance(): Float { seed = seed * 16807 % 2147483647L; return seed / 2147483647f }
        var tries = 0
        while (tries++ < 500 && inner.size < 6) {
            val px = box.left - left + chance() * box.width()
            val py = box.top - top + chance() * box.height()
            if ((colors[py.toInt().coerceIn(0, h - 1) * w + px.toInt().coerceIn(0, w - 1)] ushr 24) < 150) continue
            if (inner.any { kotlin.math.hypot(it[0] - px, it[1] - py) < box.width() * 0.2f }) continue
            inner.add(floatArrayOf(px, py))
        }
        if (inner.isEmpty()) inner.add(floatArrayOf(w / 2f, h / 2f))
        return Glow(left, top, box.left, box.top, box.right, box.bottom, pad, mask, inner).also { glows[key] = it }
    }

    private val glowPaint = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)
    private val maskPaint = Paint().apply { xfermode = android.graphics.PorterDuffXfermode(android.graphics.PorterDuff.Mode.DST_IN) }
    private val lifted = android.graphics.ColorMatrix()
    private val fetch = Rect()
    private val given = Rect()

    /**
     * A shimmer over a thing, [u] of the way through (0 to 1), in one of three styles: a broad faint band of light
     * crossing on a slant with a narrow bright one close behind it; the thing's own colors brightening and
     * settling again; or a few small stars inside it, one after another.
     */
    private fun drawShimmer(canvas: Canvas, g: Glow, style: Int, u: Float, k: Float, color: Int, sx: Float, sy: Float, f: Facts, turn: Long) {
        if (style == STYLE_TWINKLES) {
            val each = 0.45f
            glowPaint.shader = null
            glowPaint.colorFilter = null
            glowPaint.style = Paint.Style.FILL
            for ((i, p) in g.inner.withIndex()) {
                val start = if (g.inner.size > 1) i.toFloat() / (g.inner.size - 1) * (1 - each) else 0f
                val v = (u - start) / each
                if (v <= 0f || v >= 1f) continue
                val a = kotlin.math.sin(Math.PI * v).toFloat()
                glowPaint.color = shade(color, a * 0.55f * k)
                star(canvas, g.left + p[0], g.top + p[1], 10 * sx * a)
                glowPaint.color = shade(0xFFFFFFFF.toInt(), a * k)
                star(canvas, g.left + p[0], g.top + p[1], 5.5f * sx * a)
            }
            return
        }
        val right = g.left + g.mask.width
        val bottom = g.top + g.mask.height
        val layer = canvas.saveLayer(g.left, g.top, right, bottom, null)
        if (style == STYLE_LIFT) {
            // The thing's part of the scene picture, fetched once for each shimmer, drawn over itself brighter.
            if (g.ownTurn != turn) {
                g.ownTurn = turn
                fetch.set(kotlin.math.floor((g.left - picture.left) / sx).toInt(), kotlin.math.floor((g.top - picture.top) / sy).toInt(),
                    kotlin.math.ceil((right - picture.left) / sx).toInt(), kotlin.math.ceil((bottom - picture.top) / sy).toInt())
                g.own = host.sceneArea(fetch, given)
                g.ownAt.set(picture.left + given.left * sx, picture.top + given.top * sy, picture.left + given.right * sx, picture.top + given.bottom * sy)
            }
            g.own?.let { own ->
                val more = 1f + kotlin.math.sin(Math.PI * u).toFloat() * k * 0.75f
                lifted.setScale(more, more, more, 1f)
                glowPaint.shader = null
                glowPaint.color = 0xFFFFFFFF.toInt()
                glowPaint.colorFilter = android.graphics.ColorMatrixColorFilter(lifted)
                canvas.drawBitmap(own, null, g.ownAt, glowPaint)
                glowPaint.colorFilter = null
            }
        } else {
            // Two bands, leaning: a broad faint one, and a narrow bright one a little behind it. They start and end
            // clear of the thing on either side.
            val width = g.r - g.l
            val height = g.b - g.t
            val lead = maxOf(width * 0.22f, 10 * sx)
            canvas.save()
            canvas.translate(g.b * 0.5f, 0f)
            canvas.skew(-0.5f, 0f)
            fun band(at: Float, wide: Float, peak: Float) {
                val half = maxOf(width * wide, 3 * sx)
                val x = g.l - height * 0.5f - lead * 3 + (width + height * 0.5f + lead * 6) * at
                glowPaint.colorFilter = null
                glowPaint.color = 0xFFFFFFFF.toInt()
                glowPaint.shader = android.graphics.LinearGradient(x - half, 0f, x + half, 0f,
                    intArrayOf(0x00FFFFFF, shade(0xFFFFFFFF.toInt(), peak.coerceAtMost(1f)), 0x00FFFFFF), null, Shader.TileMode.CLAMP)
                canvas.drawRect(x - half, g.t - g.pad, x + half, g.b + g.pad, glowPaint)
                glowPaint.shader = null
            }
            band(u * 1.12f, 0.26f, 0.75f * k * 0.7f)
            band(u * 1.12f - 0.12f, 0.07f, 0.75f * k * 1.5f)
            canvas.restore()
        }
        canvas.drawBitmap(g.mask, g.left, g.top, maskPaint)
        canvas.restoreToCount(layer)
    }

    // ── the menu ─────────────────────────────────────────────────────────

    private class MenuRow(val id: String, val label: String, val works: Boolean, val box: RectF, val name: String = "")

    private val menuRows = ArrayList<MenuRow>()
    private var menuPressed: MenuRow? = null
    private var menuSaves = false  // the saved games are showing, not the menu itself
    private var menuPage = 0
    private val menuText = Paint(Paint.ANTI_ALIAS_FLAG)

    /**
     * The app's own menu, which in the modern view stands in place of the game's: the same for every game (the
     * main menu, the menu a game is paused with, and the one a lost game comes back to are one menu, whose rows
     * work or not as the game stands), with the saved games as a second page of it. Only its styling is the era's.
     */
    private fun layMenu(f: Facts) {
        menuRows.clear()
        val m = f.menu ?: return
        val c = context
        val pad = 16 * density
        val top = 72 * density
        val gap = 8 * density
        val rows = 5
        val rowH = minOf(56 * density, (height - top - pad - gap * (rows - 1)) / rows)
        val colW = minOf(360 * density, (width - 3 * pad) / 2)
        val left = (width - 2 * colW - pad) / 2
        fun box(col: Int, row: Int) = RectF(left + col * (colW + pad), top + row * (rowH + gap), left + col * (colW + pad) + colW, top + row * (rowH + gap) + rowH)
        if (!menuSaves) {
            val items = listOf(
                Triple("continue", R.string.menu_continue, m.canContinue), Triple("second", R.string.menu_second, m.second),
                Triple("new", R.string.menu_new, true), Triple("saves", R.string.menu_saves, true), Triple("settings", R.string.menu_settings, true),
                Triple("credits", R.string.menu_credits, m.credits), Triple("view", R.string.menu_view, true),
                Triple("exit", R.string.menu_exit, true))
            // (The first column: playing. The second: everything else, leaving last. The game's help pages and its
            // makers' advertising pages are left out of this menu.)
            for ((i, item) in items.withIndex()) {
                val col = if (i < 4) 0 else 1
                val row = if (i < 4) i else i - 4
                menuRows.add(MenuRow(item.first, c.getString(item.second), item.third, box(col, row)))
            }
        } else {
            // Saved games: keeping this game first, then the games kept, newest first, a page at a time.
            menuRows.add(MenuRow("save-new", c.getString(R.string.menu_save_new), m.canContinue, box(0, 0)))
            menuRows.add(MenuRow("back", c.getString(if (savesOnly) R.string.menu_back_game else R.string.menu_back), true, box(1, 0)))
            val perPage = 8
            val pages = maxOf(1, (m.saves.size + perPage - 1) / perPage)
            menuPage = menuPage.coerceIn(0, pages - 1)
            val shown = m.saves.drop(menuPage * perPage).take(perPage)
            for ((i, name) in shown.withIndex()) menuRows.add(MenuRow("saved", name, true, box(i % 2, 1 + i / 2), name))
            if (pages > 1) {
                val y = top + 5 * (rowH + gap)
                val h = minOf(rowH, height - y - pad)
                if (h > 24 * density) {
                    menuRows.add(MenuRow("earlier", c.getString(R.string.menu_newer), menuPage > 0, RectF(left, y, left + colW, y + h)))
                    menuRows.add(MenuRow("later", c.getString(R.string.menu_older), menuPage < pages - 1, RectF(left + colW + pad, y, left + 2 * colW + pad, y + h)))
                }
            }
        }
    }

    private fun drawMenu(canvas: Canvas, f: Facts) {
        // (On the look's texture; with square controls on plain black, as the margins are.)
        paint.pathEffect = null
        paint.shader = if (f.squareOnBlack) null else texture ?: BitmapShader(theme.texture(), Shader.TileMode.REPEAT, Shader.TileMode.REPEAT).also { texture = it }
        paint.style = Paint.Style.FILL
        paint.color = 0xFF000000.toInt()
        paint.alpha = 255
        canvas.drawRect(0f, 0f, width.toFloat(), height.toFloat(), paint)
        paint.shader = null
        layMenu(f)
        menuText.typeface = Typeface.create("serif", Typeface.BOLD)
        menuText.textAlign = Paint.Align.CENTER
        menuText.color = theme.accent
        menuText.textSize = 26 * density
        val title = if (menuSaves) context.getString(R.string.menu_saves) else host.gameTitle()
        canvas.drawText(title, width / 2f, 46 * density, menuText)
        if (menuSaves && f.menu?.saves?.isEmpty() == true) {
            menuText.textSize = 15 * density
            menuText.color = shade(theme.icon, 0.7f)
            menuRows.firstOrNull()?.let { canvas.drawText(context.getString(R.string.menu_no_saves), width / 2f, it.box.bottom + 40 * density, menuText) }
        }
        for (row in menuRows) {
            val dim = if (row.works) 1f else 0.35f
            paint.style = Paint.Style.FILL
            paint.color = if (row === menuPressed) ModernTheme.mix(theme.fill, theme.line, 0.5f) else theme.fill
            canvas.drawRoundRect(row.box, 6 * density, 6 * density, paint)
            paint.style = Paint.Style.STROKE
            paint.strokeWidth = 1.5f * density
            paint.color = shade(theme.line, dim)
            canvas.drawRoundRect(row.box, 6 * density, 6 * density, paint)
            menuText.typeface = Typeface.create("serif", Typeface.NORMAL)
            menuText.textSize = minOf(20 * density, row.box.height() * 0.42f)
            menuText.color = shade(theme.icon, dim)
            var label = row.label
            while (label.length > 4 && menuText.measureText(label) > row.box.width() - 24 * density) label = label.dropLast(2).trimEnd() + "…"
            canvas.drawText(label, row.box.centerX(), row.box.centerY() - (menuText.ascent() + menuText.descent()) / 2, menuText)
        }
        paint.style = Paint.Style.FILL
    }

    private fun touchMenu(e: MotionEvent): Boolean {
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> menuPressed = menuRows.lastOrNull { it.works && it.box.contains(e.x, e.y) }
            MotionEvent.ACTION_UP -> {
                val row = menuPressed
                menuPressed = null
                if (row != null && row.box.contains(e.x, e.y)) {
                    when (row.id) {
                        "saves" -> { menuSaves = true; menuPage = 0 }
                        "back" -> if (savesOnly) host.menu("continue", "") else menuSaves = false
                        "earlier" -> menuPage--
                        "later" -> menuPage++
                        else -> host.menu(row.id, row.name)
                    }
                }
            }
            MotionEvent.ACTION_CANCEL -> menuPressed = null
        }
        invalidate()
        return true
    }

    // ── the pointer ──────────────────────────────────────────────────────

    private val pointerBox = RectF()
    private val pointerPath = Path()
    private val tail = Path()

    /** Draws a pointer shape: a dark edge round it, then the shape itself in the era's light line (or filled). */
    private fun inked(canvas: Canvas, path: Path, filled: Boolean, color: Int = theme.icon) {
        paint.shader = null
        paint.pathEffect = null
        paint.strokeJoin = Paint.Join.ROUND
        paint.strokeCap = Paint.Cap.ROUND
        paint.style = Paint.Style.STROKE
        paint.strokeWidth = (if (filled) 3f else 5.5f) * density
        paint.color = theme.fill
        canvas.drawPath(path, paint)
        if (filled) {
            paint.style = Paint.Style.FILL
        } else {
            paint.strokeWidth = 2.5f * density
        }
        paint.color = color
        canvas.drawPath(path, paint)
        paint.style = Paint.Style.FILL
        paint.strokeCap = Paint.Cap.BUTT
        paint.strokeJoin = Paint.Join.MITER
    }

    /**
     * The modern view's own pointer, drawn while a mouse or the steering pad is in use, in shapes that say what
     * it is over as the game's own pointers do. The engine names only a class every game shares (see the engine's
     * pointerNow and the prelude; the package maps each game's own pointers to them): "look" a glass (lit, "over",
     * red), "go" an arrow the way a move leads (four arrows for "any"), "talk" a speech mark with a question mark,
     * "touch" an open hand, "cant" the hand barred, "grab" a closed hand, "camera" a viewfinder, "busy" an hourglass,
     * "item" the item in hand, "arrow" a plain arrow, "none" nothing, and the rest as badges (see drawBadge; "nudge"
     * with no way a ring of four arrows). All of it is this project's own drawing, one set for every era
     * (placeholders of DD-026's style).
     */
    private fun drawPointer(canvas: Canvas, f: Facts) {
        if (f.view.width() <= 0 || f.view.height() <= 0) return
        val x = picture.left + (f.pointerX + 0.5f) * picture.width() / f.view.width()
        val y = picture.top + (f.pointerY + 0.5f) * picture.height() / f.view.height()
        val size = prefs.get(Prefs.MODERN_POINTER) * density
        val u = size / 2
        val p = pointerPath
        p.rewind()
        // (Over a reply, which this layer draws itself, the pointer says a touch picks it, whatever lies beneath.)
        val overReply = replyBoxes.any { it.contains(x, y) }
        val shape = if (overReply) "look" else f.pointerShape
        val lit = overReply || f.pointerOver
        when (shape) {
            "go" -> {
                pointerBox.set(x - u, y - u, x + u, y + u)
                if (f.pointerWay == "any" || f.pointerWay.isEmpty()) drawCross(canvas, x, y, u) else drawArrow(canvas, f.pointerWay, pointerBox, size * 1.1f, 1f, slim = true)
            }
            "touch", "cant" -> {
                // An open hand, its fingertips at the point; barred with a red ring and stroke where it may not.
                handPath(p, x, y + u * 0.9f, u, open = true)
                inked(canvas, p, true)
                if (shape == "cant") {
                    p.rewind()
                    val r = u * 0.42f
                    val cx = x + u * 0.55f
                    val cy = y + u * 1.25f
                    p.addCircle(cx, cy, r, Path.Direction.CW)
                    p.moveTo(cx - r * 0.7f, cy + r * 0.7f)
                    p.lineTo(cx + r * 0.7f, cy - r * 0.7f)
                    inked(canvas, p, false, 0xFFD8402F.toInt())
                }
            }
            "grab" -> {
                // A closed hand, its knuckles at the point.
                handPath(p, x, y + u * 0.55f, u, open = false)
                inked(canvas, p, true)
            }
            "nudge" -> {
                if (f.pointerWay.isNotEmpty()) {
                    drawBadge(canvas, shape, f.pointerWay, x, y, u)
                } else {
                    // A direction control that goes no one way (its arrows bent): the ring with four arrows in it.
                    p.addCircle(x, y, u * 0.75f, Path.Direction.CW)
                    inked(canvas, p, false, theme.accent)
                    drawCross(canvas, x, y, u * 0.6f)
                }
            }
            "camera" -> {
                // A viewfinder: four corners and a dot at the point.
                val r = u * 0.9f
                val k = u * 0.35f
                for (sx in listOf(-1f, 1f)) for (sy in listOf(-1f, 1f)) {
                    p.moveTo(x + sx * r, y + sy * (r - k))
                    p.lineTo(x + sx * r, y + sy * r)
                    p.lineTo(x + sx * (r - k), y + sy * r)
                }
                inked(canvas, p, false)
                p.rewind()
                p.addCircle(x, y, u * 0.1f, Path.Direction.CW)
                inked(canvas, p, true)
            }
            "busy" -> {
                // An hourglass at the point.
                val w = u * 0.55f
                val h = u * 0.85f
                p.moveTo(x - w, y - h)
                p.lineTo(x + w, y - h)
                p.lineTo(x, y)
                p.lineTo(x + w, y + h)
                p.lineTo(x - w, y + h)
                p.lineTo(x, y)
                p.close()
                inked(canvas, p, false)
            }
            "talk" -> {
                // A speech mark whose tail ends at the point, with a question mark in it.
                val w = u * 1.5f
                val h = u * 1.25f
                val left = x + u * 0.1f
                val top = y - h - u * 0.45f
                p.addRoundRect(left, top, left + w, top + h, u * 0.35f, u * 0.35f, Path.Direction.CW)
                tail.rewind()
                tail.moveTo(left + w * 0.18f, top + h * 0.7f)
                tail.lineTo(x, y)
                tail.lineTo(left + w * 0.5f, top + h * 0.7f)
                tail.close()
                p.op(tail, Path.Op.UNION)  // one shape: no line shows where the tail joins
                inked(canvas, p, true)
                glyph.typeface = android.graphics.Typeface.create("sans-serif-medium", android.graphics.Typeface.BOLD)
                glyph.textSize = h * 0.95f
                glyph.getTextPath("?", 0, 1, 0f, 0f, p)
                p.computeBounds(extent, true)
                p.offset(left + w / 2 - extent.centerX(), top + h / 2 - extent.centerY())
                paint.style = Paint.Style.FILL
                paint.color = theme.fill
                canvas.drawPath(p, paint)
            }
            "item" -> {
                // The item in hand, at the point; a ring under it where it can be used.
                val held = if (f.pointerItem >= 0) host.itemPicture(f.pointerItem) else null
                if (f.pointerOver) {
                    p.addCircle(x, y, u * 1.05f, Path.Direction.CW)
                    inked(canvas, p, false, theme.accent)
                }
                if (held != null) {
                    val s = size * 1.3f / maxOf(held.width, held.height) / 2
                    pointerBox.set(x - held.width * s, y - held.height * s, x + held.width * s, y + held.height * s)
                    paint.shader = null
                    paint.color = 0xFFFFFFFF.toInt()
                    paint.isFilterBitmap = true
                    canvas.drawBitmap(held, null, pointerBox, paint)
                }
            }
            "none" -> {
                // (The game shows no pointer here.)
            }
            "zoom", "take", "apply", "carry", "pay", "hide", "rotate" -> drawBadge(canvas, shape, f.pointerWay, x, y, u)
            "arrow" -> {
                // A plain pointer, its tip at the point.
                p.moveTo(x, y)
                p.lineTo(x, y + u * 1.55f)
                p.lineTo(x + u * 0.42f, y + u * 1.18f)
                p.lineTo(x + u * 0.72f, y + u * 1.85f)
                p.lineTo(x + u * 0.98f, y + u * 1.72f)
                p.lineTo(x + u * 0.68f, y + u * 1.06f)
                p.lineTo(x + u * 1.15f, y + u * 1.06f)
                p.close()
                inked(canvas, p, true)
            }
            else -> {
                // A glass, gold, the middle of its lens at the point; over a thing it turns red.
                val r = u * 0.55f
                val red = 0xFFD8402F.toInt()  // (red, as the game's own glass turns red over a thing)
                if (lit) {
                    paint.shader = null
                    paint.style = Paint.Style.FILL
                    paint.color = shade(red, 0.3f)
                    canvas.drawCircle(x, y, r, paint)
                }
                p.addCircle(x, y, r, Path.Direction.CW)
                p.moveTo(x + r * 0.72f, y + r * 0.72f)
                p.lineTo(x + r * 1.9f, y + r * 1.9f)
                inked(canvas, p, false, if (lit) red else theme.accent)
            }
        }
        if (host.markPoint()) {
            paint.shader = null
            paint.style = Paint.Style.FILL
            paint.color = 0xFFFF0000.toInt()
            canvas.drawCircle(x, y, 2.5f * density, paint)
        }
        paint.style = Paint.Style.FILL
    }

    /**
     * The pointer classes beyond the first few, in the shared vocabulary every engine reports (a placeholder
     * drawing for each, in the era's colors: a ring round the point and a sign inside it). "zoom": look closer;
     * "take": pick up; "apply": use an item from the inventory here; "grab": hold and drag; "carry": a puzzle's own
     * object in hand; "pay": spend money; "hide": sneak to a hiding place; "rotate": turn a thing (way turn-left or
     * turn-right); "nudge": a puzzle's direction control (way up, down, left, right or a diagonal).
     */
    private fun drawBadge(canvas: Canvas, kind: String, way: String, x: Float, y: Float, u: Float) {
        val p = pointerPath
        val r = u * 0.75f
        p.rewind()
        p.addCircle(x, y, r, Path.Direction.CW)
        inked(canvas, p, false, theme.accent)
        p.rewind()
        val s = r * 0.5f
        when (kind) {
            "zoom" -> {
                // A small glass with a plus in its lens.
                p.addCircle(x - s * 0.2f, y - s * 0.2f, s * 0.7f, Path.Direction.CW)
                p.moveTo(x + s * 0.3f, y + s * 0.3f); p.lineTo(x + s, y + s)
                p.moveTo(x - s * 0.55f, y - s * 0.2f); p.lineTo(x + s * 0.15f, y - s * 0.2f)
                p.moveTo(x - s * 0.2f, y - s * 0.55f); p.lineTo(x - s * 0.2f, y + s * 0.15f)
                inked(canvas, p, false)
            }
            "take" -> {
                // An arrow down into a tray.
                p.moveTo(x, y - s); p.lineTo(x, y + s * 0.3f)
                p.moveTo(x - s * 0.45f, y - s * 0.15f); p.lineTo(x, y + s * 0.3f); p.lineTo(x + s * 0.45f, y - s * 0.15f)
                p.moveTo(x - s, y + s * 0.3f); p.lineTo(x - s, y + s); p.lineTo(x + s, y + s); p.lineTo(x + s, y + s * 0.3f)
                inked(canvas, p, false)
            }
            "apply" -> {
                // A box (the item) with a plus beside it.
                p.addRect(x - s, y - s * 0.3f, x + s * 0.1f, y + s * 0.8f, Path.Direction.CW)
                p.moveTo(x + s * 0.55f, y - s); p.lineTo(x + s * 0.55f, y - s * 0.2f)
                p.moveTo(x + s * 0.15f, y - s * 0.6f); p.lineTo(x + s * 0.95f, y - s * 0.6f)
                inked(canvas, p, false)
            }
            "grab" -> {
                p.addCircle(x, y, s * 0.75f, Path.Direction.CW)
                inked(canvas, p, true)
            }
            "carry" -> {
                p.moveTo(x, y - s); p.lineTo(x + s, y); p.lineTo(x, y + s); p.lineTo(x - s, y); p.close()
                inked(canvas, p, true)
            }
            "pay" -> {
                // A coin: a disc with a ring inside.
                p.addCircle(x, y, s * 0.85f, Path.Direction.CW)
                inked(canvas, p, true)
                p.rewind()
                p.addCircle(x, y, s * 0.45f, Path.Direction.CW)
                inked(canvas, p, false, theme.accent)
            }
            "hide" -> {
                // A half-filled disc.
                p.addCircle(x, y, s * 0.85f, Path.Direction.CW)
                inked(canvas, p, false)
                p.rewind()
                p.addArc(x - s * 0.85f, y - s * 0.85f, x + s * 0.85f, y + s * 0.85f, 90f, 180f)
                p.close()
                inked(canvas, p, true)
            }
            "rotate" -> {
                // Three quarters of a circle with a head at its end, turning the way given.
                val left = way == "turn-left"
                p.addArc(x - s, y - s, x + s, y + s, if (left) 0f else 180f, if (left) -270f else 270f)
                val hx = if (left) x + s else x - s
                p.moveTo(hx - s * 0.4f, y - s * 0.35f); p.lineTo(hx, y + s * 0.1f); p.lineTo(hx + s * 0.4f, y - s * 0.35f)
                inked(canvas, p, false)
            }
            "nudge" -> {
                // An arrow inside the ring, the way given (a diagonal as its two parts).
                val dx = (if (way.contains("left")) -1f else 0f) + (if (way.contains("right")) 1f else 0f)
                val dy = (if (way.startsWith("up")) -1f else 0f) + (if (way.startsWith("down")) 1f else 0f)
                val n = maxOf(1f, kotlin.math.sqrt(dx * dx + dy * dy))
                val ex = dx / n; val ey = dy / n
                p.moveTo(x - ex * s, y - ey * s); p.lineTo(x + ex * s, y + ey * s)
                p.moveTo(x + ex * s - (ex - ey) * s * 0.45f, y + ey * s - (ey + ex) * s * 0.45f)
                p.lineTo(x + ex * s, y + ey * s)
                p.lineTo(x + ex * s - (ex + ey) * s * 0.45f, y + ey * s - (ey - ex) * s * 0.45f)
                inked(canvas, p, false)
            }
        }
    }

    /** A hand for the pointer: open (palm, four fingers and a thumb, the fingertips' middle at x, top) or closed (a
     *  fist, its knuckles there). */
    private fun handPath(p: Path, x: Float, top: Float, u: Float, open: Boolean) {
        p.rewind()
        val fw = u * 0.24f
        val palmTop = top + (if (open) u * 0.55f else u * 0.12f)
        p.addRoundRect(x - fw * 2.1f, palmTop, x + fw * 2.1f, palmTop + u * 0.85f, u * 0.25f, u * 0.25f, Path.Direction.CW)
        tail.rewind()
        val lengths = if (open) floatArrayOf(0.5f, 0.62f, 0.58f, 0.45f) else floatArrayOf(0.12f, 0.14f, 0.13f, 0.1f)
        for (i in 0 until 4) {
            val left = x - fw * 2.1f + i * fw * 1.05f + fw * 0.03f
            val start = palmTop - u * lengths[i]
            tail.addRoundRect(left, start, left + fw, palmTop + u * 0.2f, fw / 2, fw / 2, Path.Direction.CW)
        }
        // The thumb, out to the left.
        tail.addRoundRect(x - fw * 3.2f, palmTop + u * 0.25f, x - fw * 1.6f, palmTop + u * 0.25f + fw, fw / 2, fw / 2, Path.Direction.CW)
        p.op(tail, Path.Op.UNION)
    }

    /** Four small arrows out from the point: a move (or a puzzle's part) that goes no one way. */
    private fun drawCross(canvas: Canvas, x: Float, y: Float, u: Float) {
        val p = pointerPath
        p.rewind()
        for (k in 0 until 4) {
            turn.reset()
            turn.setRotate(k * 90f, x, y)
            tail.rewind()
            tail.moveTo(x + u * 0.25f, y - u * 0.08f)
            tail.lineTo(x + u * 0.6f, y - u * 0.08f)
            tail.lineTo(x + u * 0.6f, y - u * 0.25f)
            tail.lineTo(x + u * 0.95f, y)
            tail.lineTo(x + u * 0.6f, y + u * 0.25f)
            tail.lineTo(x + u * 0.6f, y + u * 0.08f)
            tail.lineTo(x + u * 0.25f, y + u * 0.08f)
            tail.close()
            tail.transform(turn)
            p.op(tail, Path.Op.UNION)
        }
        inked(canvas, p, true)
    }

    /** A small star of four points. */
    private fun star(canvas: Canvas, x: Float, y: Float, r: Float) {
        markPath.rewind()
        markPath.moveTo(x, y - r)
        markPath.quadTo(x, y, x + r, y)
        markPath.quadTo(x, y, x, y + r)
        markPath.quadTo(x, y, x - r, y)
        markPath.quadTo(x, y, x, y - r)
        markPath.close()
        canvas.drawPath(markPath, glowPaint)
    }

    private fun drawControl(canvas: Canvas, c: Control, share: Float, f: Facts?) {
        // (The money's control stands for the game's own button for it, where there is one.)
        val button = if (c.id == MONEY) moneyButton(f) else f?.bar?.firstOrNull { it.id == c.id }
        // (Where it only shows the money it is never drawn as switched off or pressed, its amount always clear.)
        val showOnly = c.id == MONEY && moneyShowOnly(f)
        // (While the phone or the notebook is up the bar's controls do nothing, as the bar does nothing then in the
        // original.)
        // Help is switched off in the modern view for now (the game's own help pages describe the classic controls):
        // to be replaced or repaired later.
        // (The saved games and the quick save work only when the game's own menu could be opened.)
        val menuShut = f?.bar?.firstOrNull { it.id == MENU }?.off != false || f?.inGame != true
        val off = !showOnly && (button?.off == true || (button != null && f?.inGame != true) || c.id == HELP ||
            ((c.id == SAVES || c.id == QUICKSAVE || c.id == QUIT) && menuShut))
        // (Drawn pressed too while what it opens is up, as the game's own shows its button then.)
        val down = (c === pressed || button?.open == true) && !showOnly
        // (A control that does nothing now is drawn whole, its face, its edge and its mark together, slightly
        // see-through.)
        val layer = if (off) canvas.saveLayerAlpha(c.box.left - 4 * density, c.box.top - 4 * density, c.box.right + 4 * density,
            c.box.bottom + 4 * density, OFF_ALPHA) else -1
        val r = minOf(c.box.width(), c.box.height()) / 2
        val cx = c.box.centerX()
        val cy = c.box.centerY()
        paint.shader = null
        paint.style = Paint.Style.FILL
        paint.color = shade(if (down) ModernTheme.mix(theme.fill, theme.line, 0.5f) else theme.fill, share * (if (c.overPicture) 0.8f else 1f))
        // (Square controls have slightly rounded corners; the others are round.)
        val square = f?.squareOnBlack == true
        val corner = r * 0.18f
        val faced = if (square || down) null else faceShader()
        if (faced != null) {
            // (Round faces are patterned, clouds or wood by the theme; each control shows its own
            // part of the pattern, scaled to the control so that it reads the same at any size.)
            // (The wood is drawn larger: one square of it spans 1.4 controls.)
            val span = r * (if (theme.face == ModernTheme.FACE_WOOD) 1.4f else 1f)
            faceMatrix.setScale(span * 2 / 128f, span * 2 / 128f)
            faceMatrix.postTranslate(cx - span - c.id * 0.37f * span, cy - span - c.id * 0.61f * span)
            faced.setLocalMatrix(faceMatrix)
            paint.shader = faced
        }
        if (square) canvas.drawRoundRect(cx - r, cy - r, cx + r, cy + r, corner, corner, paint) else canvas.drawCircle(cx, cy, r, paint)
        paint.shader = null
        paint.style = Paint.Style.STROKE
        paint.strokeWidth = 1.5f * density
        paint.color = shade(theme.line, share)
        val e = r - 0.75f * density
        if (square) canvas.drawRoundRect(cx - e, cy - e, cx + e, cy + e, corner, corner, paint) else canvas.drawCircle(cx, cy, e, paint)
        val held = if (c.id == INVENTORY && f != null && f.held != -1) host.itemPicture(f.held) else null
        if (held != null) {
            // The item in hand shows on the inventory's control: a press puts it back.
            paint.alpha = (255 * share).toInt()
            val s = r * 1.25f / maxOf(held.width, held.height) * 2 * 0.5f
            val box = RectF(cx - held.width * s, cy - held.height * s, cx + held.width * s, cy + held.height * s)
            path.rewind()
            val inner = r - 2 * density
            if (square) path.addRoundRect(cx - inner, cy - inner, cx + inner, cy + inner, corner, corner, Path.Direction.CW)
            else path.addCircle(cx, cy, inner, Path.Direction.CW)
            canvas.save()
            canvas.clipPath(path)
            paint.style = Paint.Style.FILL
            paint.color = shade(theme.slot, share)
            canvas.drawRect(cx - r, cy - r, cx + r, cy + r, paint)
            paint.color = 0xFFFFFFFF.toInt()
            paint.alpha = (255 * share).toInt()
            paint.isFilterBitmap = true
            canvas.drawBitmap(held, null, box, paint)
            canvas.restore()
        } else if ((f?.squareOnBlack == true || c.id in DRAWN_IN_EVERY_GAME) && objectIcons.has(drawnIcon(c.id, button?.role, f))) {
            // (The square controls' bar: drawn objects in the manner of those games' own, this project's drawings.
            // Some are drawn so in every game, whatever its look: the inventory's leather backpack and the journal's leather
            // notebook (DD-026).)
            // (A square shows more face about the same icon than a circle does, so the icon is drawn larger in one, for
            // the margins to look alike.)
            val e = r * (if (square) 0.94f else 0.86f)
            objectIcons.draw(canvas, drawnIcon(c.id, button?.role, f), RectF(cx - e, cy - e, cx + e, cy + e), (255 * share).toInt().coerceIn(0, 255))
        } else {
            paint.style = Paint.Style.STROKE
            paint.strokeWidth = 2 * density
            paint.strokeCap = Paint.Cap.ROUND
            paint.strokeJoin = Paint.Join.ROUND
            paint.color = shade(theme.icon, share)
            icon(canvas, c.id, cx, cy, r * 0.5f, button?.role.orEmpty())
            paint.strokeCap = Paint.Cap.BUTT
            paint.strokeJoin = Paint.Join.MITER
        }
        if (button?.news == true && !off) {
            paint.style = Paint.Style.FILL
            paint.color = shade(theme.accent, maxOf(share, 0.8f))
            canvas.drawCircle(cx + r * 0.68f, cy - r * 0.68f, r * 0.2f, paint)
        }
        if (c.id == MONEY) f?.money?.let { drawAmount(canvas, it.amount, cx, cy, r, share) }
        if (layer >= 0) canvas.restoreToCount(layer)
    }

    // The money's amount over its icon, along the control's lower edge: bold white figures edged in black, made
    // smaller where a long amount would not fit across the control.
    private val amountPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { typeface = Typeface.DEFAULT_BOLD; textAlign = Paint.Align.CENTER }
    private fun drawAmount(canvas: Canvas, amount: String, cx: Float, cy: Float, r: Float, share: Float) {
        if (amount.isEmpty()) return
        val p = amountPaint
        p.textSize = r * 0.62f
        val room = r * 1.7f
        val wide = p.measureText(amount)
        if (wide > room) p.textSize *= room / wide
        val y = cy + r * 0.86f - p.descent()
        p.style = Paint.Style.STROKE
        p.strokeWidth = maxOf(2f * density, p.textSize * 0.16f)
        p.strokeJoin = Paint.Join.ROUND
        p.color = shade(0xE6000000.toInt(), share)
        canvas.drawText(amount, cx, y, p)
        p.style = Paint.Style.FILL
        p.color = shade(0xFFFFFFFF.toInt(), share)
        canvas.drawText(amount, cx, y, p)
    }

    /** The mark on a control, drawn in lines about its middle; [u] is half the mark's size. */
    private fun icon(canvas: Canvas, id: Int, cx: Float, cy: Float, u: Float, role: String = "") {
        path.rewind()
        when (id) {
            MENU -> for (dy in floatArrayOf(-0.7f, 0f, 0.7f)) {
                path.moveTo(cx - u, cy + dy * u)
                path.lineTo(cx + u, cy + dy * u)
            }
            INVENTORY -> {  // a case with a handle
                path.addRoundRect(cx - u, cy - u * 0.35f, cx + u, cy + u * 0.9f, u * 0.15f, u * 0.15f, Path.Direction.CW)
                path.moveTo(cx - u * 0.4f, cy - u * 0.35f)
                path.lineTo(cx - u * 0.4f, cy - u * 0.85f)
                path.lineTo(cx + u * 0.4f, cy - u * 0.85f)
                path.lineTo(cx + u * 0.4f, cy - u * 0.35f)
                path.moveTo(cx - u, cy + u * 0.2f)
                path.lineTo(cx + u, cy + u * 0.2f)
            }
            NOTEBOOK -> {  // a book with lines on its page
                path.addRoundRect(cx - u * 0.8f, cy - u, cx + u * 0.8f, cy + u, u * 0.12f, u * 0.12f, Path.Direction.CW)
                path.moveTo(cx - u * 0.45f, cy - u)
                path.lineTo(cx - u * 0.45f, cy + u)
                for (dy in floatArrayOf(-0.45f, 0f, 0.45f)) {
                    path.moveTo(cx - u * 0.15f, cy + dy * u)
                    path.lineTo(cx + u * 0.5f, cy + dy * u)
                }
            }
            PHONE -> {  // a handset with its aerial (narrow, so drawn larger than the rest)
                val u = u * 1.22f
                path.addRoundRect(cx - u * 0.5f, cy - u * 0.75f, cx + u * 0.5f, cy + u, u * 0.18f, u * 0.18f, Path.Direction.CW)
                path.moveTo(cx + u * 0.3f, cy - u * 0.75f)
                path.lineTo(cx + u * 0.3f, cy - u * 1.15f)
                path.addRect(cx - u * 0.28f, cy - u * 0.5f, cx + u * 0.28f, cy - u * 0.05f, Path.Direction.CW)
                path.moveTo(cx - u * 0.22f, cy + u * 0.35f)
                path.lineTo(cx + u * 0.22f, cy + u * 0.35f)
                path.moveTo(cx - u * 0.22f, cy + u * 0.65f)
                path.lineTo(cx + u * 0.22f, cy + u * 0.65f)
            }
            HELP -> {
                // A question mark from the device's own lettering (a drawn one never sat well), as an outline
                // filled in, set by the middle of its own extent.
                glyph.typeface = android.graphics.Typeface.create("sans-serif-medium", android.graphics.Typeface.NORMAL)
                glyph.textSize = u * 2.7f
                glyph.getTextPath("?", 0, 1, 0f, 0f, path)
                path.computeBounds(extent, true)
                path.offset(cx - extent.centerX(), cy - extent.centerY())
                val style = paint.style
                paint.style = Paint.Style.FILL
                canvas.drawPath(path, paint)
                paint.style = style
                return
            }
            TASKS -> {  // a clipboard: its board, its clip, and a tick beside two lines
                path.addRoundRect(cx - u * 0.75f, cy - u * 0.85f, cx + u * 0.75f, cy + u, u * 0.12f, u * 0.12f, Path.Direction.CW)
                path.addRect(cx - u * 0.35f, cy - u * 1.05f, cx + u * 0.35f, cy - u * 0.7f, Path.Direction.CW)
                path.moveTo(cx - u * 0.5f, cy - u * 0.1f)
                path.lineTo(cx - u * 0.3f, cy + u * 0.1f)
                path.lineTo(cx, cy - u * 0.3f)
                for (dy in floatArrayOf(0.05f, 0.55f)) {
                    path.moveTo(cx + u * 0.15f, cy + dy * u)
                    path.lineTo(cx + u * 0.5f, cy + dy * u)
                }
            }
            SPACE -> {  // the sign for a space: a trough
                path.moveTo(cx - u * 0.9f, cy - u * 0.35f)
                path.lineTo(cx - u * 0.9f, cy + u * 0.35f)
                path.lineTo(cx + u * 0.9f, cy + u * 0.35f)
                path.lineTo(cx + u * 0.9f, cy - u * 0.35f)
            }
            PURSE, MONEY -> {  // a purse: a rounded bag under a clasp of two beads (the money where it has no drawing)
                path.moveTo(cx - u * 0.75f, cy - u * 0.25f)
                path.quadTo(cx - u * 0.95f, cy + u * 0.9f, cx, cy + u * 0.9f)
                path.quadTo(cx + u * 0.95f, cy + u * 0.9f, cx + u * 0.75f, cy - u * 0.25f)
                path.close()
                path.moveTo(cx - u * 0.55f, cy - u * 0.25f)
                path.quadTo(cx, cy - u * 0.95f, cx + u * 0.55f, cy - u * 0.25f)
                path.addCircle(cx - u * 0.18f, cy - u * 0.62f, u * 0.13f, Path.Direction.CW)
                path.addCircle(cx + u * 0.18f, cy - u * 0.62f, u * 0.13f, Path.Direction.CW)
            }
            VIEW -> {  // one frame behind another: the other view
                path.addRect(cx - u * 0.9f, cy - u * 0.75f, cx + u * 0.35f, cy + u * 0.2f, Path.Direction.CW)
                path.addRect(cx - u * 0.35f, cy - u * 0.2f, cx + u * 0.9f, cy + u * 0.75f, Path.Direction.CW)
            }
            SHIMMER_NOW -> {  // a glint: a star of four points
                path.moveTo(cx, cy - u)
                path.quadTo(cx, cy, cx + u, cy)
                path.quadTo(cx, cy, cx, cy + u)
                path.quadTo(cx, cy, cx - u, cy)
                path.quadTo(cx, cy, cx, cy - u)
                path.close()
            }
            PAUSE -> for (dx in floatArrayOf(-0.4f, 0.4f)) {
                path.moveTo(cx + dx * u, cy - u * 0.7f)
                path.lineTo(cx + dx * u, cy + u * 0.7f)
            }
            SETTINGS -> {  // three sliders
                for ((i, dy) in floatArrayOf(-0.65f, 0f, 0.65f).withIndex()) {
                    path.moveTo(cx - u, cy + dy * u)
                    path.lineTo(cx + u, cy + dy * u)
                    val kx = cx + floatArrayOf(-0.35f, 0.4f, -0.05f)[i] * u
                    path.addCircle(kx, cy + dy * u, u * 0.18f, Path.Direction.CW)
                }
            }
            KEYBOARD -> {
                path.addRoundRect(cx - u, cy - u * 0.6f, cx + u, cy + u * 0.6f, u * 0.15f, u * 0.15f, Path.Direction.CW)
                for (dx in floatArrayOf(-0.5f, 0f, 0.5f)) {
                    path.moveTo(cx + dx * u, cy - u * 0.2f)
                    path.lineTo(cx + dx * u, cy - u * 0.18f)
                }
                path.moveTo(cx - u * 0.45f, cy + u * 0.25f)
                path.lineTo(cx + u * 0.45f, cy + u * 0.25f)
            }
            // (Any other button of a game's own, by its role alone: placeholder marks of this project's own, in every
            // era, until each era's drawings are made (DD-026); a plain ring for a role with none.)
            else -> if (id >= OTHER_FIRST) roleMark(role, cx, cy, u)
        }
        // Set by measurement, not by eye: the mark is moved so that the point midway between the middle of its
        // extent and the middle of its ink (the mean place of its lines, by length) is the control's middle. A
        // mark with its weight to one side (the case's body, the question mark's hook) sits evenly that way.
        measure.setPath(path, false)
        var sx = 0f; var sy = 0f; var n = 0
        var l = Float.MAX_VALUE; var t = Float.MAX_VALUE; var r = -Float.MAX_VALUE; var b = -Float.MAX_VALUE
        val step = u / 24
        do {
            val length = measure.length
            var d = 0f
            while (d <= length) {
                measure.getPosTan(d, at, null)
                sx += at[0]; sy += at[1]; n++
                l = minOf(l, at[0]); r = maxOf(r, at[0]); t = minOf(t, at[1]); b = maxOf(b, at[1])
                d += step
            }
        } while (measure.nextContour())
        // (The phone's aerial is too slight to count in its extent: that mark goes by its ink alone, up and down.)
        val ink = if (id == PHONE) 1f else 0.5f
        if (n > 0) path.offset(cx - ((l + r) / 2 + sx / n) / 2, cy - ((t + b) / 2 * (1 - ink) + sy / n * ink))
        canvas.drawPath(path, paint)
    }
    /** The placeholder line mark for a role of the shared vocabulary (docs/modern-ui-interface.md), into [path]. */
    private fun roleMark(role: String, cx: Float, cy: Float, u: Float) {
        when (role) {
            "map" -> {  // a map folded in three
                path.moveTo(cx - u, cy - u * 0.7f)
                path.lineTo(cx - u * 0.33f, cy - u * 0.9f)
                path.lineTo(cx + u * 0.33f, cy - u * 0.7f)
                path.lineTo(cx + u, cy - u * 0.9f)
                path.lineTo(cx + u, cy + u * 0.7f)
                path.lineTo(cx + u * 0.33f, cy + u * 0.9f)
                path.lineTo(cx - u * 0.33f, cy + u * 0.7f)
                path.lineTo(cx - u, cy + u * 0.9f)
                path.close()
                path.moveTo(cx - u * 0.33f, cy - u * 0.9f)
                path.lineTo(cx - u * 0.33f, cy + u * 0.7f)
                path.moveTo(cx + u * 0.33f, cy - u * 0.7f)
                path.lineTo(cx + u * 0.33f, cy + u * 0.9f)
            }
            "clock" -> {  // a face with two hands
                path.addCircle(cx, cy, u * 0.9f, Path.Direction.CW)
                path.moveTo(cx, cy)
                path.lineTo(cx, cy - u * 0.6f)
                path.moveTo(cx, cy)
                path.lineTo(cx + u * 0.45f, cy)
            }
            "hint", "puzzle-help" -> {  // a bulb over its base
                path.addCircle(cx, cy - u * 0.25f, u * 0.6f, Path.Direction.CW)
                path.addRect(cx - u * 0.28f, cy + u * 0.45f, cx + u * 0.28f, cy + u * 0.85f, Path.Direction.CW)
            }
            "camera" -> {  // a body and its lens
                path.addRoundRect(cx - u, cy - u * 0.55f, cx + u, cy + u * 0.75f, u * 0.15f, u * 0.15f, Path.Direction.CW)
                path.addCircle(cx, cy + u * 0.1f, u * 0.4f, Path.Direction.CW)
                path.addRect(cx - u * 0.35f, cy - u * 0.8f, cx + u * 0.15f, cy - u * 0.55f, Path.Direction.CW)
            }
            "character" -> {  // a head and shoulders
                path.addCircle(cx, cy - u * 0.45f, u * 0.4f, Path.Direction.CW)
                path.moveTo(cx - u * 0.8f, cy + u * 0.9f)
                path.quadTo(cx, cy - u * 0.2f, cx + u * 0.8f, cy + u * 0.9f)
            }
            "manual", "wardrobe" -> {  // a closed book; a hanger
                if (role == "manual") {
                    path.addRect(cx - u * 0.7f, cy - u * 0.9f, cx + u * 0.7f, cy + u * 0.9f, Path.Direction.CW)
                    path.moveTo(cx - u * 0.45f, cy - u * 0.9f)
                    path.lineTo(cx - u * 0.45f, cy + u * 0.9f)
                } else {
                    path.moveTo(cx, cy - u * 0.4f)
                    path.lineTo(cx + u, cy + u * 0.5f)
                    path.lineTo(cx - u, cy + u * 0.5f)
                    path.close()
                    path.moveTo(cx, cy - u * 0.4f)
                    path.quadTo(cx + u * 0.3f, cy - u * 0.9f, cx, cy - u * 0.9f)
                }
            }
            "tool" -> {  // a pipe with its holes
                path.addRoundRect(cx - u, cy - u * 0.2f, cx + u, cy + u * 0.2f, u * 0.2f, u * 0.2f, Path.Direction.CW)
                for (dx in floatArrayOf(-0.4f, 0f, 0.4f)) path.addCircle(cx + dx * u, cy, u * 0.06f, Path.Direction.CW)
            }
            "progress" -> {  // a bar part filled
                path.addRect(cx - u, cy - u * 0.3f, cx + u, cy + u * 0.3f, Path.Direction.CW)
                path.moveTo(cx - u * 0.2f, cy - u * 0.3f)
                path.lineTo(cx - u * 0.2f, cy + u * 0.3f)
            }
            else -> path.addCircle(cx, cy, u * 0.6f, Path.Direction.CW)
        }
    }
    // The drawn objects for the controls (res/raw/icons_objects.txt), by the control they stand on.
    private val objectIcons by lazy { DrawnIcons(resources, R.raw.icons_objects) }
    // (The drawing for a control: the character's own variant of it where the game gives its characters their own, as
    // game 15's Hardy brothers have their nylon backpack and spiral notebook; otherwise the shared one.)
    private fun drawnIcon(id: Int, role: String?, f: Facts?): String {
        // (With round controls the phone is a cellphone: Nancy's flip phone, the Hardy brothers' candybar.)
        // (The money, the drawing the package names for the game's own picture of it.)
        val name = when {
            id == PHONE && f?.squareOnBlack != true -> "cellphone"
            id == MONEY -> f?.money?.icon.orEmpty()
            else -> eraIconName(id, role, f?.bar?.firstOrNull { it.id == id }?.icon.orEmpty())
        }
        val variant = f?.variant.orEmpty()
        return if (variant.isNotEmpty() && objectIcons.has("$name-$variant")) "$name-$variant" else name
    }
    // (A game's other bar buttons go by the drawing the engine names for them, where the app has it, else their
    // role's.)
    private fun eraIconName(id: Int, role: String?, named: String = "") = when (id) {
        SETTINGS -> "settings"
        SAVES -> "saves"
        QUICKSAVE -> "quicksave"
        QUIT -> "quit"
        INVENTORY -> "inventory"
        NOTEBOOK -> "notebook"
        TASKS -> "tasks"
        PHONE -> "phone"
        else -> if (named.isNotEmpty() && objectIcons.has(named)) named else role.orEmpty()
    }
    private val measure = android.graphics.PathMeasure()
    private val glyph = Paint(Paint.ANTI_ALIAS_FLAG)
    private val extent = RectF()
    private val at = FloatArray(2)

    private fun drawInventory(canvas: Canvas, f: Facts) {
        itemBoxes.clear()
        val slot = minOf(prefs.get(Prefs.MODERN_SIZE) * density * 1.7f, picture.height() / 4.6f)
        val gap = slot * 0.14f
        val across = when {
            f.items.size <= 4 -> 4
            f.items.size <= 10 -> 5
            else -> 6
        }
        val down = maxOf(1, (f.items.size + across - 1) / across)
        val w = across * slot + (across + 1) * gap
        val h = down * slot + (down + 1) * gap
        panel.set(picture.centerX() - w / 2, picture.centerY() - h / 2, picture.centerX() + w / 2, picture.centerY() + h / 2)
        paint.shader = null
        paint.style = Paint.Style.FILL
        paint.color = 0x70000000
        canvas.drawRect(picture, paint)
        paint.color = theme.panel
        canvas.drawRoundRect(panel, gap, gap, paint)
        paint.style = Paint.Style.STROKE
        paint.strokeWidth = 1.5f * density
        paint.color = theme.accent
        canvas.drawRoundRect(panel, gap, gap, paint)
        for (i in 0 until across * down) {
            val x = panel.left + gap + (i % across) * (slot + gap)
            val y = panel.top + gap + (i / across) * (slot + gap)
            val box = RectF(x, y, x + slot, y + slot)
            paint.style = Paint.Style.FILL
            paint.color = theme.slot
            canvas.drawRoundRect(box, gap * 0.6f, gap * 0.6f, paint)
            if (i >= f.items.size) continue
            host.itemPicture(f.items[i])?.let { art ->
                val s = minOf(slot * 0.86f / art.width, slot * 0.86f / art.height)
                paint.color = 0xFFFFFFFF.toInt()
                paint.isFilterBitmap = true
                canvas.drawBitmap(art, null, RectF(box.centerX() - art.width * s / 2, box.centerY() - art.height * s / 2,
                    box.centerX() + art.width * s / 2, box.centerY() + art.height * s / 2), paint)
            }
            itemBoxes.add(f.items[i] to box)
        }
    }

    companion object {
        // The bar's buttons, by the engine's numbering; then the app's own.
        const val MENU = 0
        const val INVENTORY = 1
        const val NOTEBOOK = 2
        const val PHONE = 3
        const val HELP = 4
        const val PAUSE = 10
        const val SETTINGS = 11
        const val KEYBOARD = 12
        const val STYLE_SWEEP = 0
        const val STYLE_LIFT = 1
        const val STYLE_TWINKLES = 2
        const val SHIMMER_NOW = 13
        const val VIEW = 14
        // (The purse, in the games whose bar has one: it only shows the player's money, and does nothing pressed.)
        const val PURSE = 15
        // (A space bar, while the game waits for one: the driving puzzle parks the car by it.)
        const val SPACE = 16
        // (The task list, in the games whose bar has one: from game 22 on.)
        const val TASKS = 17
        // (The modern view's own stand-ins for the menu's most used rows, in place of the game's Menu and Help: the
        // saved games, opened at once, and a quick save to one kept slot. Settings is the app's own, above.)
        const val SAVES = 18
        const val QUICKSAVE = 19
        const val QUIT = 9  // (leaving the game, as the later games' own Quit; last on the bar)
        // (Other buttons of a game's own bar are numbered from here, in the order the bar has them.)
        const val OTHER_FIRST = 20
        // (The money, always shown where the game keeps some, its amount on it; a number of the app's own, well clear
        // of the game's other buttons.)
        const val MONEY = 99
        // (A game's own button of any other role is numbered from here plus the engine's action for it.)
        const val ROLE_FIRST = 100
        // (The roles whose places the app's own controls take: its menu's save, load, settings and quit.)
        val OWN_STAND_INS = setOf("save", "load", "options", "quit")
        // (The controls drawn as objects in every game, whatever its look; the phone as a cellphone with round
        // controls, "cellphone".)
        private val DRAWN_IN_EVERY_GAME = setOf(INVENTORY, NOTEBOOK, SETTINGS, SAVES, QUICKSAVE, QUIT, PHONE, MONEY)
        // (How much of an inactive control shows: slightly see-through, out of 255.)
        private const val OFF_ALPHA = 110
        private const val FOLD_HANDLE = SETTINGS
        const val WHERE_AUTOMATIC = 0
        const val WHERE_BESIDE = 1
        const val WHERE_TOP = 2
        private const val MARGIN_DP = 12
        private const val FADE_MS = 600f

        // Where the controls sit along the top of the picture, as shares of its width and height: the
        // arrangement tests/survey_places.py found for this era's first game (five from the left, the
        // app's own further along), which covers no touchable place of that game for the most part.
        private const val TOP_BAR_START = 0.0645f
        private const val TOP_OWN_START = 0.6613f
        private const val TOP_STEP = 0.0742f
        private const val TOP_W = 0.0645f
        private const val TOP_Y = 0.0107f
        private const val TOP_H = 0.1067f
    }
}
