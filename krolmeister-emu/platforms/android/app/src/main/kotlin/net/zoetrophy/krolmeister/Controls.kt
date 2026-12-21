// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.content.Context
import android.graphics.Canvas
import android.graphics.DashPathEffect
import android.graphics.Paint
import android.graphics.Path
import android.graphics.PointF
import android.graphics.RectF
import android.os.Build
import android.os.SystemClock
import android.view.InputDevice
import android.view.MotionEvent
import android.view.PointerIcon
import android.view.RoundedCorner
import android.view.View
import android.view.ViewConfiguration
import android.view.WindowInsets

/** A part of the screen showing game content, and the game pixels it stands for. */
class ContentArea(val screen: RectF, val game: RectF)

/**
 * What the controls are placed against: the parts of the screen showing game
 * content, and the parts left free. The exact replica of a game has one content
 * area (the whole picture) and the bars beside it free; a rearranged layout
 * would describe several of each.
 */
class ScreenLayout(val width: Float, val height: Float, val content: List<ContentArea>, val free: List<RectF>)

/** How a control is drawn. A theme has one look for controls in free space and one for controls over content. */
class Look(val fill: Int, val active: Int, val line: Int, val icon: Int, val lineDp: Float, val cornerDp: Float, val dashed: Boolean)

class ControlsTheme(val docked: Look, val floating: Look) {
    companion object {
        /** Stays out of the picture's way; used with the exact replica of a game. */
        val neutral = ControlsTheme(
            docked = Look(0xFF1C1C1E.toInt(), 0xFF45454D.toInt(), 0xFF5A5A5F.toInt(), 0xFFC8C8CC.toInt(), 1.5f, 10f, false),
            floating = Look(0x59000000, 0x80FFFFFF.toInt(), 0xFFFFFFFF.toInt(), 0xFFFFFFFF.toInt(), 1.5f, 10f, true),
        )
    }
}

/**
 * The on-screen controls (DD-014), drawn over the whole screen: the steering pad
 * with its three mode buttons, the two mouse buttons, and the app's own buttons
 * (pause, settings, swap sides, keyboard, arrow keys).
 *
 * Each control goes in free space if there is enough near its corner, and over
 * the game content otherwise, where it is drawn see-through and fades when left
 * alone. Fingers on the app's buttons are handled here; all other fingers go to
 * the core, which turns them into the game's pointer.
 */
class ControlsView(context: Context, private val prefs: Prefs) : View(context) {
    interface Host {
        /** A finger for the core: 0 down, 1 move, 2 up, 3 cancel, in screen pixels. */
        fun touch(id: Int, action: Int, x: Float, y: Float, timeMs: Long)
        /** A real mouse, in game pixels; buttons: 1 left, 2 right. */
        fun mouse(x: Int, y: Int, buttons: Int)
        /** A real mouse's wheel: 120 a notch, more than zero turned away from the player. */
        fun wheel(units: Int)
        /** A real mouse has left the game's window. */
        fun pointerLeft()
        /** The pointer slider: how far across the picture the pointer is to go, 0 to 1. */
        fun slide(share: Float)
        /** An arrow key: 0 left, 1 right, 2 up, 3 down. */
        fun arrow(key: Int)
        /** One step of the view the way asked (1 left, 2 right, 3 up, 4 down), where the game can move it now. */
        fun scroll(way: Int)
        fun pauseToggled()
        fun openSettings()
        /** Changes between the classic view and the modern one, there and then. */
        fun switchView()
        fun toggleKeyboard()
        fun typed(code: Int)
        fun keyboardHidden()
        fun padModeChanged()
        /** The controls have been placed; null where a control is not shown. */
        fun arranged(layout: ScreenLayout, pad: RectF?, leftButton: RectF?, rightButton: RectF?)
    }

    lateinit var host: Host
    var theme = ControlsTheme.neutral
    var layout: ScreenLayout? = null
        set(value) {
            field = value
            arrange()
        }

    /** What the game is asking for now, and what its package says it uses at all. */
    var wantsArrows = false
        set(value) {
            if (field != value) {
                field = value
                arrange()
            }
        }
    /** Whether the game waits for the space bar (the driving puzzle): a space bar is offered while it does. */
    var wantsSpace = false
        set(value) {
            if (field != value) {
                field = value
                arrange()
            }
        }
    /** Whether the game is one that follows the pointer from side to side just now: a slider for it shows above the
     *  pad. */
    /** Where the slider's knob belongs along its track, 0 to 1, as the game has the pointer. */
    var sliderShare = 0f
        set(value) {
            if (field != value) {
                field = value
                invalidate()
            }
        }
    var wantsSlider = false
        set(value) {
            if (field != value) {
                field = value
                if (!value) sliderFinger = -1
                arrange()
            }
        }
    var wantsKeyboard = false
        set(value) {
            if (field != value) {
                field = value
                arrange()
            }
        }
    /**
     * The ways the scene's view can move now, as the engine reports them for a game whose original moves it by keys
     * (bits: 1 left, 2 right, 4 up, 8 down). On touch: the classic view offers a scroll arrow for each such way only,
     * the modern view scrolls by holding and dragging (DD-045).
     */
    var scrollWays = 0
        set(value) {
            if (field != value) {
                field = value
                arrange()
            }
        }
    /** The on-screen arrows scroll the view (no game key is wanted of them just now). */
    private fun arrowsScroll() = !(gameUsesArrows || wantsArrows) && scrollWays != 0
    var gameUsesArrows = false
    var gameUsesKeyboard = false
    /** In the modern view this layer places no controls of its own (the keyboard apart): it only carries touches to the
     *  core. */
    var bare = false
    /** Whether the control that changes the view is shown: only where the game has the modern view and the player
     *  has turned it on. */
    var viewOffered = false
    /** Whether a real mouse was the last thing used. */
    val mouseActive get() = mouseInUse
    var paused = false
        set(value) {
            field = value
            invalidate()
        }

    /** The app's own keyboard: shown when the host says so, across the bottom of the picture. */
    val keyboard = ScreenKeyboard(resources.displayMetrics.density)
    var keyboardShown = false
        set(value) {
            if (field != value) {
                field = value
                arrange()
            }
        }
    /** Where the keyboard's top edge is on screen; the bottom of the screen when it is away. */
    val keyboardTop: Float get() = if (keyboardShown) keyboard.area.top else height.toFloat()
    private val keyboardFingers = HashSet<Int>()
    private val keyboardListener = object : ScreenKeyboard.Listener {
        override fun typed(code: Int) = host.typed(code)
        override fun hideAsked() = host.keyboardHidden()
    }

    private class Control(val id: Int, val box: RectF, val floating: Boolean)

    private val controls = ArrayList<Control>()
    private val appFingers = HashMap<Int, Control>()  // fingers on the app's own buttons
    private val gameFingers = HashMap<Int, Int>()     // fingers passed to the core, and the control each landed on
    private var padFinger = -1
    private var sliderFinger = -1
    private var padX = 0f
    private var padY = 0f
    private var shareX = 0f
    private var shareY = 0f
    private var mouseInUse = false
    private var lastTouchMs = SystemClock.uptimeMillis()
    private val density = resources.displayMetrics.density
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val path = Path()
    private val nullIcon = PointerIcon.getSystemIcon(context, PointerIcon.TYPE_NULL)

    private val repeat = object : Runnable {
        var key = 0
        override fun run() {
            arrowPressed(key)
            postDelayed(this, if (arrowsScroll()) SCROLL_REPEAT_MS else REPEAT_MS)
        }
    }

    /** Where the pointer is across and down the game picture, 0 to 1, for the absolute pad's mark. */
    fun setPointerShare(x: Float, y: Float) {
        if (x == shareX && y == shareY) return
        shareX = x
        shareY = y
        if (prefs.padMode == Prefs.PAD_ABSOLUTE) invalidate()
    }

    // ── placing ──────────────────────────────────────────────────────────

    private fun shown(setting: Int, automatic: Boolean) =
        setting == Prefs.SHOW_ALWAYS || (setting == Prefs.SHOW_AUTOMATIC && automatic)

    /** Places every control afresh. Call when the layout, a setting, or what the game wants has changed. */
    fun arrange() {
        controls.clear()
        val l = layout ?: return
        if (!bare) {
            column(l, prefs.padOnLeft, true)
            column(l, !prefs.padOnLeft, false)
        }
        if (keyboardShown) {
            // As wide as the picture where there is room beside it, the whole width otherwise.
            val picture = l.content.firstOrNull()?.screen
            val wide = picture != null && picture.width() >= l.width * 0.55f
            val within = RectF(if (wide) picture!!.left else 0f, 0f, if (wide) picture!!.right else l.width, l.height)
            keyboard.place(within, l.height * 0.46f)
        }
        host.arranged(l, box(PAD), box(MOUSE_LEFT), box(MOUSE_RIGHT))
        invalidate()
    }

    private fun box(id: Int) = controls.firstOrNull { it.id == id }?.box

    /** The radius of the screen's lower corner on one side, in pixels; 0 if it is square or the system does not say. */
    private fun cornerRadius(onLeft: Boolean): Float {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.S) return 0f
        val corner = rootWindowInsets?.getRoundedCorner(
            if (onLeft) RoundedCorner.POSITION_BOTTOM_LEFT else RoundedCorner.POSITION_BOTTOM_RIGHT)
        return corner?.radius?.toFloat() ?: 0f
    }

    /**
     * How far a control must be lifted so that its outer lower corner, [fromSide] pixels in from the side
     * of the screen and [fromBottom] up from its bottom, is not cut off by a rounded screen corner.
     */
    private fun liftForCorner(radius: Float, fromSide: Float, fromBottom: Float): Float {
        if (radius <= 0f || fromSide >= radius) return 0f
        val across = radius - fromSide
        // how much of the screen is missing there
        val cut = radius - kotlin.math.sqrt(radius * radius - across * across)
        return maxOf(0f, cut + CORNER_SPARE_DP * density - fromBottom)
    }

    override fun onApplyWindowInsets(insets: WindowInsets): WindowInsets {
        post { arrange() }  // the corners are known now
        return super.onApplyWindowInsets(insets)
    }

    /** One side of the screen: the steering pad's side, or the mouse buttons' side. */
    private fun column(l: ScreenLayout, onLeft: Boolean, padSide: Boolean) {
        val m = MARGIN_DP * density
        // The placement rule: a control docks in free space that reaches its corner and is wide
        // enough, and floats over the content otherwise.
        val bar = l.free.firstOrNull {
            (if (onLeft) it.left <= 0f else it.right >= l.width) && it.height() >= l.height * 0.9f && it.width() >= DOCK_DP * density
        }
        val floating = bar == null
        val s = if (bar != null) minOf(bar.width() - 2 * m, 220 * density, l.height * 0.42f) else minOf(l.height * 0.26f, 150 * density)
        // The player may move the controls in from the side and lift the lower ones (classic view only).
        // Left to itself, the lift is just enough to clear a rounded screen corner.
        val inward = prefs.classicOffsetX * density * (if (onLeft) 1f else -1f)
        val x = (if (bar != null) bar.centerX() - s / 2 else if (onLeft) m else l.width - m - s) + inward
        val small = minOf(48 * density, (s - m) / 2)
        val fromSide = if (onLeft) x else l.width - (x + s)
        val lift = if (prefs.classicOffsetY == Prefs.OFFSET_AUTOMATIC) liftForCorner(cornerRadius(onLeft), fromSide, m)
        else prefs.classicOffsetY * density
        var bottom = l.height - m - lift
        fun add(id: Int, left: Float, top: Float, right: Float, bottom: Float) =
            controls.add(Control(id, RectF(left, top, right, bottom), floating))

        val pad = shown(prefs.showPad, !mouseInUse)
        // The controls along the top keep their places by what they are next to, whichever side the column
        // is on: one in the screen's outer corner stays in the outer corner, one beside the picture stays
        // beside the picture. (So the top row is mirrored when the sides are swapped; the controls from the
        // middle down are not.)
        val outer = if (onLeft) x else x + s - small
        val inner = if (onLeft) x + s - small else x
        if (padSide) {
            add(PAUSE, outer, m, outer + small, m + small)
            add(SETTINGS, inner, m, inner + small, m + small)
            if (viewOffered) add(VIEW, inner, m + small + m / 2, inner + small, m + 2 * small + m / 2)  // under the settings control
            if (pad) {
                add(PAD, x, bottom - s, x + s, bottom)
                val rowBottom = bottom - s - m / 2
                val w = (s - m) / 3
                for (i in 0..2) add(MODE_TRACKPAD + i, x + i * (w + m / 2), rowBottom - ROW_DP * density, x + i * (w + m / 2) + w, rowBottom)
            }
            // The pointer slider, while the game wants one and no mouse is in use: above the pad and its row of
            // modes, or in the pad's place if the pad is not shown.
            if (wantsSlider && !mouseInUse) {
                val sliderBottom = if (pad) bottom - s - m / 2 - ROW_DP * density - m / 2 else bottom
                // as tall as the buttons of the row under it
                add(SLIDER, x, sliderBottom - ROW_DP * density, x + s, sliderBottom)
            }
        } else {
            add(SWAP, inner, m, inner + small, m + small)
            if (shown(prefs.showKeyboard, gameUsesKeyboard || wantsKeyboard)) add(KEYBOARD, outer, m, outer + small, m + small)
            if (pad) {
                val h = s * 0.62f
                val w = (s - m / 2) / 2
                add(MOUSE_LEFT, x, bottom - h, x + w, bottom)
                add(MOUSE_RIGHT, x + s - w, bottom - h, x + s, bottom)
                bottom -= h + m
            }
            // A space bar while the game waits for one, a row as wide as the column, under the arrows.
            if (wantsSpace) {
                add(SPACE, x, bottom - ROW_DP * density, x + s, bottom)
                bottom -= ROW_DP * density + m
            }
            // The arrows: all four while the game wants keys of them; otherwise, as scroll arrows, only those of the
            // ways the view can move now (see scrollWays), by the same setting.
            val scrolling = arrowsScroll()
            if (shown(prefs.showDpad, gameUsesArrows || wantsArrows || scrolling)) {
                val side = minOf(s, bottom - (2 * m + small))
                if (side >= 72 * density) {
                    val c = side / 3
                    val left = x + (s - side) / 2
                    val top = bottom - side
                    val ways = if (scrolling) scrollWays else 15
                    if (ways and 4 != 0) add(DPAD_UP, left + c, top, left + 2 * c, top + c)
                    if (ways and 1 != 0) add(DPAD_LEFT, left, top + c, left + c, top + 2 * c)
                    if (ways and 2 != 0) add(DPAD_RIGHT, left + 2 * c, top + c, left + 3 * c, top + 2 * c)
                    if (ways and 8 != 0) add(DPAD_DOWN, left + c, top + 2 * c, left + 2 * c, top + 3 * c)
                }
            }
        }
    }

    // ── fingers and the mouse ────────────────────────────────────────────

    private fun isAppButton(id: Int) = id != PAD && id != MOUSE_LEFT && id != MOUSE_RIGHT
    private fun isArrow(id: Int) = id in DPAD_LEFT..DPAD_DOWN
    private fun at(x: Float, y: Float) = controls.lastOrNull { it.box.contains(x, y) }

    /** An on-screen arrow (0 left, 1 right, 2 up, 3 down): the game's key, or a step of the view's scroll. */
    private fun arrowPressed(key: Int) {
        if (arrowsScroll()) host.scroll(key + 1) else host.arrow(key)
    }

    // The modern view's drag to scroll (see scrollWays): a finger on the scene that travels past the touch slop while
    // the view can move becomes a drag; its press is taken back from the core, and every SCROLL_DRAG_DP it travels
    // moves the view a step the way the picture follows the finger (down: the view up; right: the view turns left).
    private val dragStart = HashMap<Int, PointF>()
    private val dragging = HashSet<Int>()
    private val touchSlop = ViewConfiguration.get(context).scaledTouchSlop.toFloat()

    /** True when the finger is (now) a drag and is not to be passed on to the core. */
    private fun dragMoved(id: Int, x: Float, y: Float, timeMs: Long): Boolean {
        if (!bare || id == padFinger) return false
        val start = dragStart[id] ?: return false
        val dx = x - start.x
        val dy = y - start.y
        if (id !in dragging) {
            if (scrollWays == 0 || dx * dx + dy * dy < touchSlop * touchSlop) return false
            dragging.add(id)
            host.touch(id, 3, x, y, timeMs)  // (the press is not a click)
        }
        val step = SCROLL_DRAG_DP * density
        var moved = false
        if (dy >= step || dy <= -step) {
            host.scroll(if (dy > 0) 3 else 4)
            start.y += if (dy > 0) step else -step
            moved = true
        }
        if (dx >= step || dx <= -step) {
            host.scroll(if (dx > 0) 1 else 2)
            start.x += if (dx > 0) step else -step
            moved = true
        }
        if (moved) dragStart[id] = start
        return true
    }

    private fun setMouseInUse(value: Boolean) {
        if (mouseInUse == value) return
        mouseInUse = value
        arrange()  // the pad and mouse buttons step aside for a real mouse
    }

    // While paused, the game carries on only from a press on its Play mark (PlayOverlay).
    private val playOverlay = PlayOverlay(this, markDp = 40f, back = 0.6f, high = 1f, tip = 1f) { host.pauseToggled() }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        lastTouchMs = SystemClock.uptimeMillis()
        if (paused) {
            playOverlay.touch(e)
            return true
        }
        if (e.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE) return mouse(e)
        setMouseInUse(false)
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val i = e.actionIndex
                down(e.getPointerId(i), e.getX(i), e.getY(i), e.eventTime)
            }
            MotionEvent.ACTION_MOVE -> for (i in 0 until e.pointerCount) {
                val id = e.getPointerId(i)
                if (id == sliderFinger) {
                    slideTo(e.getX(i))
                    continue
                }
                if (id !in gameFingers) continue
                if (id == padFinger) {
                    padX = e.getX(i)
                    padY = e.getY(i)
                }
                if (dragMoved(id, e.getX(i), e.getY(i), e.eventTime)) continue
                host.touch(id, 1, e.getX(i), e.getY(i), e.eventTime)
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                val i = e.actionIndex
                up(e.getPointerId(i), e.getX(i), e.getY(i), e.eventTime, false)
            }
            MotionEvent.ACTION_CANCEL -> for (i in 0 until e.pointerCount) {
                up(e.getPointerId(i), e.getX(i), e.getY(i), e.eventTime, true)
            }
        }
        invalidate()
        return true
    }

    private fun down(id: Int, x: Float, y: Float, timeMs: Long) {
        if (keyboardShown && keyboard.down(x, y, keyboardListener)) {
            keyboardFingers.add(id)
            return
        }
        val c = at(x, y)
        if (c != null && isAppButton(c.id)) {
            appFingers[id] = c
            if (c.id == SLIDER) {
                sliderFinger = id
                slideTo(x)
            }
            if (isArrow(c.id)) {
                // An arrow acts as soon as it is touched, and again and again while held.
                arrowPressed(c.id - DPAD_LEFT)
                repeat.key = c.id - DPAD_LEFT
                removeCallbacks(repeat)
                postDelayed(repeat, if (arrowsScroll()) SCROLL_REPEAT_MS else REPEAT_FIRST_MS)
            }
            return
        }
        gameFingers[id] = c?.id ?: NONE
        if (c?.id == PAD) {
            padFinger = id
            padX = x
            padY = y
        }
        dragStart[id] = PointF(x, y)
        dragging.remove(id)
        host.touch(id, 0, x, y, timeMs)
    }

    private fun up(id: Int, x: Float, y: Float, timeMs: Long, canceled: Boolean) {
        if (keyboardFingers.remove(id)) {
            keyboard.up()
            return
        }
        val c = appFingers.remove(id)
        if (c != null) {
            if (id == sliderFinger) {
                if (!canceled) slideTo(x)  // where the finger left it
                sliderFinger = -1
            }
            if (isArrow(c.id)) removeCallbacks(repeat)
            if (!canceled && c.box.contains(x, y)) press(c.id)
            return
        }
        if (gameFingers.remove(id) == null) return
        dragStart.remove(id)
        if (dragging.remove(id)) return  // (a drag's press was already taken back)
        if (id == padFinger) padFinger = -1
        host.touch(id, if (canceled) 3 else 2, x, y, timeMs)
    }

    /** The slider's knob is put under the finger, and the pointer sent as far across the picture as the knob is along
     *  its track. */
    private fun slideTo(x: Float) {
        val b = box(SLIDER) ?: return
        val r = b.height() * SLIDER_KNOB
        host.slide(((x - b.left - r) / maxOf(b.width() - 2 * r, 1f)).coerceIn(0f, 1f))
    }

    private fun press(id: Int) {
        when (id) {
            PAUSE -> host.pauseToggled()
            SETTINGS -> host.openSettings()
            VIEW -> host.switchView()
            KEYBOARD -> host.toggleKeyboard()
            SPACE -> host.typed(' '.code)
            SWAP -> {
                prefs.padOnLeft = !prefs.padOnLeft
                arrange()
            }
            MODE_TRACKPAD, MODE_ABSOLUTE, MODE_STICK -> {
                prefs.padMode = id - MODE_TRACKPAD
                host.padModeChanged()
                invalidate()
            }
        }
    }

    /** A real mouse is passed on as itself, except over the app's own buttons. */
    private fun mouse(e: MotionEvent): Boolean {
        setMouseInUse(true)
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> at(e.x, e.y)?.let { c ->
                if (isAppButton(c.id)) {
                    appFingers[MOUSE_ID] = c
                    if (isArrow(c.id)) arrowPressed(c.id - DPAD_LEFT)
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> appFingers.remove(MOUSE_ID)?.let { c ->
                if (e.actionMasked == MotionEvent.ACTION_UP && c.box.contains(e.x, e.y)) press(c.id)
                invalidate()
                return true
            }
        }
        invalidate()
        if (MOUSE_ID in appFingers) return true
        val released = e.actionMasked == MotionEvent.ACTION_UP || e.actionMasked == MotionEvent.ACTION_CANCEL
        sendMouse(e.x, e.y, if (released) 0 else buttons(e.buttonState))
        return true
    }

    private fun buttons(state: Int) =
        (if (state and MotionEvent.BUTTON_PRIMARY != 0) 1 else 0) or (if (state and MotionEvent.BUTTON_SECONDARY != 0) 2 else 0)

    private fun sendMouse(x: Float, y: Float, buttons: Int) {
        val areas = layout?.content ?: return
        val a = areas.firstOrNull { it.screen.contains(x, y) } ?: areas.firstOrNull() ?: return
        if (a.screen.isEmpty) return
        val gx = a.game.left + (x - a.screen.left) * a.game.width() / a.screen.width()
        val gy = a.game.top + (y - a.screen.top) * a.game.height() / a.screen.height()
        host.mouse(gx.toInt().coerceIn(a.game.left.toInt(), a.game.right.toInt() - 1),
            gy.toInt().coerceIn(a.game.top.toInt(), a.game.bottom.toInt() - 1), buttons)
    }

    override fun onGenericMotionEvent(e: MotionEvent): Boolean {
        if (!e.isFromSource(InputDevice.SOURCE_MOUSE)) return super.onGenericMotionEvent(e)
        if (e.actionMasked == MotionEvent.ACTION_HOVER_MOVE || e.actionMasked == MotionEvent.ACTION_HOVER_ENTER) {
            lastTouchMs = SystemClock.uptimeMillis()
            setMouseInUse(true)
            if (!paused) sendMouse(e.x, e.y, 0)
            return true
        }
        if (e.actionMasked == MotionEvent.ACTION_SCROLL) {
            val units = Math.round(e.getAxisValue(MotionEvent.AXIS_VSCROLL) * 120f)
            if (!paused && units != 0) host.wheel(units)
            return true
        }
        // (The system also ends a hover as a button goes down: only one ending outside the window is a leaving.)
        if (e.actionMasked == MotionEvent.ACTION_HOVER_EXIT && (e.x < 0 || e.y < 0 || e.x >= width || e.y >= height)) {
            host.pointerLeft()
            return true
        }
        return super.onGenericMotionEvent(e)
    }

    /** Over game content only the game's own pointer shows. */
    override fun onResolvePointerIcon(e: MotionEvent, pointerIndex: Int): PointerIcon? {
        val x = e.getX(pointerIndex)
        val y = e.getY(pointerIndex)
        val overContent = layout?.content?.any { it.screen.contains(x, y) } == true
        return if (overContent && at(x, y) == null) nullIcon else super.onResolvePointerIcon(e, pointerIndex)
    }

    // ── drawing ──────────────────────────────────────────────────────────

    /** How solid controls over the picture are now: fully while in use, fading once left alone. */
    private fun floatingStrength(): Float {
        val most = prefs.floatingMost
        val seconds = prefs.floatingSeconds
        if (seconds == 0 || appFingers.isNotEmpty() || gameFingers.isNotEmpty()) return most
        val since = SystemClock.uptimeMillis() - lastTouchMs
        val wait = seconds * 1000L
        if (since < wait) {
            postInvalidateDelayed(wait - since)
            return most
        }
        val faded = ((since - wait) / FADE_MS).coerceAtMost(1f)
        if (faded < 1f) postInvalidateOnAnimation()
        return most + (prefs.floatingLeast - most) * faded
    }

    private fun color(argb: Int, strength: Float) =
        (argb and 0x00FFFFFF) or ((((argb ushr 24) * strength).toInt().coerceIn(0, 255)) shl 24)

    override fun onDraw(canvas: Canvas) {
        val strength = if (controls.any { it.floating }) floatingStrength() else 1f
        for (c in controls) draw(canvas, c, if (c.floating) strength else 1f)
        if (keyboardShown) keyboard.draw(canvas, paint, theme.docked)
        if (paused) playOverlay.draw(canvas, paint)
    }

    private fun draw(canvas: Canvas, c: Control, strength: Float) {
        val look = if (c.floating) theme.floating else theme.docked
        val b = c.box
        val held = appFingers.values.any { it === c } || gameFingers.containsValue(c.id)
        val chosen = c.id in MODE_TRACKPAD..MODE_STICK && prefs.padMode == c.id - MODE_TRACKPAD
        val round = c.id == PAD && prefs.padMode == Prefs.PAD_STICK
        val corner = if (round) minOf(b.width(), b.height()) / 2 else look.cornerDp * density

        paint.pathEffect = null
        paint.style = Paint.Style.FILL
        paint.color = color(if ((held && c.id != PAD) || chosen) look.active else look.fill, strength)
        canvas.drawRoundRect(b, corner, corner, paint)
        paint.style = Paint.Style.STROKE
        paint.strokeWidth = look.lineDp * density
        paint.color = color(look.line, strength)
        // Controls over the picture are marked out with a broken line.
        if (look.dashed) paint.pathEffect = DashPathEffect(floatArrayOf(6 * density, 4 * density), 0f)
        canvas.drawRoundRect(b, corner, corner, paint)
        paint.pathEffect = null

        paint.color = color(look.icon, strength)
        val u = minOf(b.width(), b.height())
        val cx = b.centerX()
        val cy = b.centerY()
        when (c.id) {
            PAUSE -> {
                paint.style = Paint.Style.FILL
                canvas.drawRect(cx - u * 0.2f, cy - u * 0.22f, cx - u * 0.07f, cy + u * 0.22f, paint)
                canvas.drawRect(cx + u * 0.07f, cy - u * 0.22f, cx + u * 0.2f, cy + u * 0.22f, paint)
            }
            VIEW -> {  // one frame behind another: the other view
                paint.style = Paint.Style.STROKE
                canvas.drawRect(cx - u * 0.26f, cy - u * 0.2f, cx + u * 0.1f, cy + u * 0.06f, paint)
                canvas.drawRect(cx - u * 0.1f, cy - u * 0.06f, cx + u * 0.26f, cy + u * 0.2f, paint)
            }
            SETTINGS -> for (i in -1..1) {  // three sliders
                val y = cy + i * u * 0.2f
                paint.style = Paint.Style.STROKE
                canvas.drawLine(cx - u * 0.28f, y, cx + u * 0.28f, y, paint)
                paint.style = Paint.Style.FILL
                canvas.drawCircle(cx + (if (i == 0) -1 else 1) * u * 0.12f, y, u * 0.07f, paint)
            }
            SWAP -> {  // two arrows passing each other
                paint.style = Paint.Style.STROKE
                arrowLine(canvas, cx - u * 0.26f, cy - u * 0.12f, cx + u * 0.26f, u * 0.1f)
                arrowLine(canvas, cx + u * 0.26f, cy + u * 0.12f, cx - u * 0.26f, u * 0.1f)
            }
            KEYBOARD -> {
                paint.style = Paint.Style.STROKE
                canvas.drawRoundRect(cx - u * 0.3f, cy - u * 0.2f, cx + u * 0.3f, cy + u * 0.2f, u * 0.05f, u * 0.05f, paint)
                paint.style = Paint.Style.FILL
                for (i in -1..1) canvas.drawCircle(cx + i * u * 0.15f, cy - u * 0.07f, u * 0.035f, paint)
                canvas.drawRect(cx - u * 0.16f, cy + u * 0.05f, cx + u * 0.16f, cy + u * 0.1f, paint)
            }
            SPACE -> {  // the sign for a space: a trough
                paint.style = Paint.Style.STROKE
                val w = u * 0.32f
                val h = u * 0.1f
                canvas.drawLine(cx - w, cy - h, cx - w, cy + h, paint)
                canvas.drawLine(cx - w, cy + h, cx + w, cy + h, paint)
                canvas.drawLine(cx + w, cy + h, cx + w, cy - h, paint)
            }
            DPAD_LEFT -> triangle(canvas, cx, cy, u * 0.22f, -1f, 0f)
            DPAD_RIGHT -> triangle(canvas, cx, cy, u * 0.22f, 1f, 0f)
            DPAD_UP -> triangle(canvas, cx, cy, u * 0.22f, 0f, -1f)
            DPAD_DOWN -> triangle(canvas, cx, cy, u * 0.22f, 0f, 1f)
            MODE_TRACKPAD -> {
                paint.style = Paint.Style.STROKE
                canvas.drawRoundRect(cx - u * 0.3f, cy - u * 0.22f, cx + u * 0.3f, cy + u * 0.22f, u * 0.06f, u * 0.06f, paint)
                canvas.drawLine(cx - u * 0.3f, cy + u * 0.08f, cx + u * 0.3f, cy + u * 0.08f, paint)
            }
            MODE_ABSOLUTE -> {
                paint.style = Paint.Style.STROKE
                canvas.drawRect(cx - u * 0.3f, cy - u * 0.22f, cx + u * 0.3f, cy + u * 0.22f, paint)
                paint.style = Paint.Style.FILL
                canvas.drawCircle(cx + u * 0.1f, cy - u * 0.05f, u * 0.07f, paint)
            }
            MODE_STICK -> {
                paint.style = Paint.Style.STROKE
                canvas.drawCircle(cx, cy, u * 0.28f, paint)
                paint.style = Paint.Style.FILL
                canvas.drawCircle(cx, cy, u * 0.12f, paint)
            }
            MOUSE_LEFT, MOUSE_RIGHT -> {  // a mouse with the button this one stands for filled in
                val w = u * 0.2f
                val h = u * 0.3f
                paint.style = Paint.Style.STROKE
                canvas.drawRoundRect(cx - w, cy - h, cx + w, cy + h, w, w, paint)
                canvas.drawLine(cx - w, cy - h * 0.2f, cx + w, cy - h * 0.2f, paint)
                canvas.drawLine(cx, cy - h, cx, cy - h * 0.2f, paint)
                paint.style = Paint.Style.FILL
                canvas.save()
                if (c.id == MOUSE_LEFT) canvas.clipRect(cx - w, cy - h, cx, cy - h * 0.2f) else canvas.clipRect(cx, cy - h, cx + w, cy - h * 0.2f)
                canvas.drawRoundRect(cx - w, cy - h, cx + w, cy + h, w, w, paint)
                canvas.restore()
            }
            SLIDER -> {  // a track with a knob where the pointer is across the picture
                val r = b.height() * SLIDER_KNOB
                paint.style = Paint.Style.STROKE
                canvas.drawLine(b.left + r, cy, b.right - r, cy, paint)
                paint.style = Paint.Style.FILL
                canvas.drawCircle(b.left + r + sliderShare.coerceIn(0f, 1f) * (b.width() - 2 * r), cy, r * 0.8f, paint)
            }
            PAD -> when (prefs.padMode) {
                Prefs.PAD_ABSOLUTE -> {  // the pad stands for the picture: mark where the pointer is
                    paint.style = Paint.Style.FILL
                    canvas.drawCircle(b.left + shareX * b.width(), b.top + shareY * b.height(), 5 * density, paint)
                }
                Prefs.PAD_STICK -> {  // a knob that follows the finger and springs back
                    val reach = u / 2
                    var kx = 0f
                    var ky = 0f
                    if (padFinger != -1) {
                        kx = padX - cx
                        ky = padY - cy
                        val far = Math.hypot(kx.toDouble(), ky.toDouble()).toFloat()
                        if (far > reach * 0.65f) {
                            kx *= reach * 0.65f / far
                            ky *= reach * 0.65f / far
                        }
                    }
                    paint.style = Paint.Style.FILL
                    paint.color = color(look.active, strength)
                    canvas.drawCircle(cx + kx, cy + ky, reach * 0.35f, paint)
                    paint.style = Paint.Style.STROKE
                    paint.color = color(look.icon, strength)
                    canvas.drawCircle(cx + kx, cy + ky, reach * 0.35f, paint)
                }
            }
        }
    }

    private fun triangle(canvas: Canvas, cx: Float, cy: Float, r: Float, dx: Float, dy: Float) {
        paint.style = Paint.Style.FILL
        path.rewind()
        path.moveTo(cx + dx * r, cy + dy * r)
        path.lineTo(cx - dx * r * 0.6f - dy * r, cy - dy * r * 0.6f - dx * r)
        path.lineTo(cx - dx * r * 0.6f + dy * r, cy - dy * r * 0.6f + dx * r)
        path.close()
        canvas.drawPath(path, paint)
    }

    /** A level line from x1 to x2 with a head at x2. */
    private fun arrowLine(canvas: Canvas, x1: Float, y: Float, x2: Float, head: Float) {
        val back = if (x2 > x1) -head else head
        canvas.drawLine(x1, y, x2, y, paint)
        canvas.drawLine(x2, y, x2 + back, y - head, paint)
        canvas.drawLine(x2, y, x2 + back, y + head, paint)
    }

    companion object {
        private const val NONE = 0
        private const val PAD = 1
        private const val MOUSE_LEFT = 2
        private const val MOUSE_RIGHT = 3
        private const val MODE_TRACKPAD = 4
        private const val MODE_ABSOLUTE = 5
        private const val MODE_STICK = 6
        private const val PAUSE = 7
        private const val SETTINGS = 8
        private const val SWAP = 9
        private const val KEYBOARD = 10
        private const val DPAD_LEFT = 11  // the four arrows in the order the engine numbers them
        private const val DPAD_RIGHT = 12
        private const val DPAD_UP = 13
        private const val DPAD_DOWN = 14
        private const val VIEW = 15
        private const val SLIDER = 16
        private const val SPACE = 17

        private const val MOUSE_ID = -2         // stands for the mouse among the fingers
        private const val MARGIN_DP = 12f
        private const val ROW_DP = 36f          // the height of the row of pad modes, and of the pointer slider
        private const val SLIDER_KNOB = 0.4f    // its knob's reach from its middle, as a share of that height
        private const val CORNER_SPARE_DP = 4f  // kept clear between a control's corner and a rounded screen corner
        private const val DOCK_DP = 88f         // the narrowest free bar a control will dock in
        private const val FADE_MS = 600f
        private const val REPEAT_FIRST_MS = 400L
        private const val REPEAT_MS = 150L
        // A held scroll arrow steps the view at the original's turning time of games 1 and 2 (their boot summary's
        // 200 ms); a drag steps it every this much travel.
        private const val SCROLL_REPEAT_MS = 200L
        private const val SCROLL_DRAG_DP = 24f
    }
}
