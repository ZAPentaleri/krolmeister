// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF

/**
 * A layout for the app's own on-screen keyboard. A layout is a description and nothing more: its
 * rows of keys, and what each key gives at each level. Drawing, touch, the levels and which keys
 * are switched off are all done by [ScreenKeyboard] from whatever layout it is given, so another
 * language's layout is one more description here.
 *
 * Characters are the codes the games read: one byte each, in the game's own text encoding.
 * [encoding] names it, for the day an edition uses another; only "latin1" exists now.
 */
class KeyboardLayout(val name: String, val encoding: String, val rows: List<List<Key>>) {
    /**
     * One key. A letter key gives [codes] by level: plain, shifted, symbols, shifted symbols (a
     * level with nothing is 0). Other keys do what [action] says. [width] is in letter-key widths.
     */
    class Key(val action: Int, val codes: IntArray = IntArray(4), val width: Float = 1f)

    companion object {
        const val CHARACTER = 0
        const val SHIFT = 1
        const val SYMBOLS = 2
        const val BACKSPACE = 3
        const val ENTER = 4
        const val HIDE = 5

        /** A row of letter keys: for each, its four levels given as four texts of equal length. */
        private fun letters(plain: String, shifted: String, symbols: String, more: String) = plain.indices.map { i ->
            fun at(s: String) = if (i < s.length && s[i] != '\u0000') s[i].code else 0
            Key(CHARACTER, intArrayOf(at(plain), at(shifted), at(symbols), at(more)))
        }

        private fun space(width: Float) = Key(CHARACTER, intArrayOf(32, 32, 32, 32), width)

        val ENGLISH = KeyboardLayout(
            "English", "latin1",
            listOf(
                letters("qwertyuiop", "QWERTYUIOP", "1234567890", "#*<>{}[]@~"),
                letters("asdfghjkl", "ASDFGHJKL", "!?&%$+=-_", "\u0000\u0000\u0000\u0000\u0000\u0000\u0000\u0000`"),
                listOf(Key(SHIFT, width = 1.5f)) + letters("zxcvbnm", "ZXCVBNM", "()/:;'\"", "\u0000\u0000\\\u0000\u0000\u0000\u0000") +
                    listOf(Key(BACKSPACE, width = 1.5f)),
                listOf(Key(SYMBOLS, width = 1.5f), Key(HIDE, width = 1.2f)) + letters(",", ",", ",", ",") + listOf(space(4f)) +
                    letters(".", ".", ".", ".") + listOf(Key(ENTER, width = 1.8f)),
            ),
        )

        /** The layout in use. There is one; a later setting, or the game's language, would choose here. */
        fun current(): KeyboardLayout = ENGLISH
    }
}

/**
 * The app's own keyboard: placed, drawn and touched here. It offers only what the game says the
 * place being typed into will take ([allowed]); any other key shows switched off and does nothing.
 */
class ScreenKeyboard(private val density: Float) {
    interface Listener {
        fun typed(code: Int)
        fun hideAsked()
    }

    var layout: KeyboardLayout = KeyboardLayout.current()
    /** The characters that may be typed just now; null when the game has not said (then all may). */
    var allowed: Set<Int>? = null
    val area = RectF()

    private class Placed(val key: KeyboardLayout.Key, val box: RectF)

    private val keys = ArrayList<Placed>()
    private var shifted = false
    private var symbols = false
    private var held: Placed? = null
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply { textAlign = Paint.Align.CENTER }
    private val shape = Path()

    private fun level() = (if (symbols) 2 else 0) + (if (shifted) 1 else 0)
    private fun code(key: KeyboardLayout.Key) = key.codes[level()]
    private fun usable(key: KeyboardLayout.Key): Boolean {
        if (key.action != KeyboardLayout.CHARACTER) return true
        val c = code(key)
        return c != 0 && (allowed?.contains(c) ?: true)
    }

    /** Sets the keys out across the bottom of [within], no taller than [mostHeight]. */
    fun place(within: RectF, mostHeight: Float) {
        keys.clear()
        val gap = 3 * density
        val rows = layout.rows
        val widest = rows.maxOf { row -> row.sumOf { it.width.toDouble() } }.toFloat()
        val unit = (within.width() - gap) / widest
        val rowHeight = minOf(46 * density, mostHeight / rows.size, unit * 1.25f)
        val top = within.bottom - rowHeight * rows.size - gap
        area.set(within.left, top, within.right, within.bottom)
        rows.forEachIndexed { r, row ->
            val width = row.sumOf { it.width.toDouble() }.toFloat() * unit
            var x = within.left + (within.width() - width) / 2
            val y = top + gap + r * rowHeight
            for (key in row) {
                keys.add(Placed(key, RectF(x + gap / 2, y, x + key.width * unit - gap / 2, y + rowHeight - gap)))
                x += key.width * unit
            }
        }
    }

    /** A finger down inside the keyboard's area. Returns false if it is not the keyboard's. */
    fun down(x: Float, y: Float, listener: Listener): Boolean {
        if (!area.contains(x, y)) return false
        val hit = keys.firstOrNull { it.box.contains(x, y) } ?: return true
        if (!usable(hit.key)) return true
        held = hit
        when (hit.key.action) {
            KeyboardLayout.CHARACTER -> {
                listener.typed(code(hit.key))
                shifted = false  // shift lasts for one letter
            }
            KeyboardLayout.SHIFT -> shifted = !shifted
            KeyboardLayout.SYMBOLS -> {
                symbols = !symbols
                shifted = false
            }
            KeyboardLayout.BACKSPACE -> listener.typed(8)
            KeyboardLayout.ENTER -> listener.typed(13)
            KeyboardLayout.HIDE -> listener.hideAsked()
        }
        return true
    }

    fun up() {
        held = null
    }

    fun draw(canvas: Canvas, paint: Paint, look: Look) {
        paint.pathEffect = null
        paint.style = Paint.Style.FILL
        paint.color = 0xE0101418.toInt()
        canvas.drawRect(area, paint)
        val corner = look.cornerDp * density
        for (k in keys) {
            val on = usable(k.key)
            val active = k === held || (k.key.action == KeyboardLayout.SHIFT && shifted) ||
                (k.key.action == KeyboardLayout.SYMBOLS && symbols)
            paint.style = Paint.Style.FILL
            paint.color = if (active) look.active else look.fill
            paint.alpha = if (on) 255 else 70
            canvas.drawRoundRect(k.box, corner, corner, paint)
            paint.style = Paint.Style.STROKE
            paint.strokeWidth = look.lineDp * density
            paint.color = look.line
            paint.alpha = if (on) 255 else 70
            canvas.drawRoundRect(k.box, corner, corner, paint)
            val u = minOf(k.box.width(), k.box.height()) * 0.66f  // the marks sit well inside their keys
            val cx = k.box.centerX()
            val cy = k.box.centerY()
            when (k.key.action) {
                KeyboardLayout.CHARACTER, KeyboardLayout.SYMBOLS -> {
                    text.color = look.icon
                    text.alpha = if (on) 255 else 70
                    text.textSize = k.box.height() * (if (k.key.action == KeyboardLayout.CHARACTER) 0.5f else 0.36f)
                    val label = if (k.key.action == KeyboardLayout.SYMBOLS) (if (symbols) "abc" else "123")
                    else code(k.key).let { if (it == 32 || it == 0) "" else it.toChar().toString() }
                    canvas.drawText(label, cx, cy - (text.descent() + text.ascent()) / 2, text)
                }
                else -> {
                    // These keys' marks are drawn, not written, so that they are the same size and shape
                    // on every device whatever its fonts.
                    paint.color = look.icon
                    paint.alpha = if (on) 255 else 70
                    paint.strokeWidth = 1.6f * density  // a fine line, like the other controls' marks
                    paint.strokeCap = Paint.Cap.ROUND
                    paint.strokeJoin = Paint.Join.ROUND
                    shape.rewind()
                    when (k.key.action) {
                        KeyboardLayout.SHIFT -> {  // an arrow pointing up, filled while shift is on
                            shape.moveTo(cx, cy - u * 0.30f)
                            shape.lineTo(cx + u * 0.28f, cy)
                            shape.lineTo(cx + u * 0.13f, cy)
                            shape.lineTo(cx + u * 0.13f, cy + u * 0.26f)
                            shape.lineTo(cx - u * 0.13f, cy + u * 0.26f)
                            shape.lineTo(cx - u * 0.13f, cy)
                            shape.lineTo(cx - u * 0.28f, cy)
                            shape.close()
                            paint.style = if (shifted) Paint.Style.FILL_AND_STROKE else Paint.Style.STROKE
                        }
                        KeyboardLayout.BACKSPACE -> {  // a tag pointing left with a cross in it
                            shape.moveTo(cx - u * 0.36f, cy)
                            shape.lineTo(cx - u * 0.14f, cy - u * 0.22f)
                            shape.lineTo(cx + u * 0.34f, cy - u * 0.22f)
                            shape.lineTo(cx + u * 0.34f, cy + u * 0.22f)
                            shape.lineTo(cx - u * 0.14f, cy + u * 0.22f)
                            shape.close()
                            shape.moveTo(cx + u * 0.02f, cy - u * 0.10f)
                            shape.lineTo(cx + u * 0.22f, cy + u * 0.10f)
                            shape.moveTo(cx + u * 0.22f, cy - u * 0.10f)
                            shape.lineTo(cx + u * 0.02f, cy + u * 0.10f)
                            paint.style = Paint.Style.STROKE
                        }
                        KeyboardLayout.ENTER -> {  // down, then left to an arrowhead
                            shape.moveTo(cx + u * 0.28f, cy - u * 0.24f)
                            shape.lineTo(cx + u * 0.28f, cy + u * 0.10f)
                            shape.lineTo(cx - u * 0.28f, cy + u * 0.10f)
                            shape.moveTo(cx - u * 0.12f, cy - u * 0.06f)
                            shape.lineTo(cx - u * 0.28f, cy + u * 0.10f)
                            shape.lineTo(cx - u * 0.12f, cy + u * 0.26f)
                            paint.style = Paint.Style.STROKE
                        }
                        else -> {  // put the keyboard away: a chevron pointing down over a bar
                            shape.moveTo(cx - u * 0.24f, cy - u * 0.18f)
                            shape.lineTo(cx, cy + u * 0.06f)
                            shape.lineTo(cx + u * 0.24f, cy - u * 0.18f)
                            shape.moveTo(cx - u * 0.24f, cy + u * 0.24f)
                            shape.lineTo(cx + u * 0.24f, cy + u * 0.24f)
                            paint.style = Paint.Style.STROKE
                        }
                    }
                    canvas.drawPath(shape, paint)
                    paint.strokeCap = Paint.Cap.BUTT
                    paint.strokeJoin = Paint.Join.MITER
                }
            }
        }
        paint.alpha = 255
    }
}
