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

/** How captions and replies are drawn: the player's choices (see the "Captions" settings). */
class CaptionStyle(prefs: Prefs) {
    val on = prefs.get(Prefs.CAPTIONS, prefs.game) == 1
    val typeface: Typeface = Typeface.create(
        when (prefs.get(Prefs.CAP_FACE)) {
            1 -> "serif"
            2 -> "sans-serif-condensed"
            3 -> "monospace"
            else -> "sans-serif"
        },
        when (prefs.get(Prefs.CAP_STYLE)) {
            1 -> Typeface.BOLD
            2 -> Typeface.ITALIC
            3 -> Typeface.BOLD_ITALIC
            else -> Typeface.NORMAL
        },
    )
    val sizeShare = prefs.get(Prefs.CAP_SIZE) / 1000f
    /** Whether each line is written in the palette's color nearest the game's own color for it ("The game's
     *  colors"). */
    val gameColors = prefs.get(Prefs.CAP_COLOR) == GAME_COLORS
    val color = if (gameColors) COLORS[0] else COLORS[prefs.get(Prefs.CAP_COLOR).coerceIn(0, COLORS.size - 1)]
    val alpha = prefs.get(Prefs.CAP_ALPHA) * 255 / 100
    val outline = prefs.get(Prefs.CAP_OUTLINE)
    val outlineColor = OUTLINES[prefs.get(Prefs.CAP_OUTLINE_COLOR).coerceIn(0, OUTLINES.size - 1)]
    val shadow = prefs.get(Prefs.CAP_SHADOW)
    val band = prefs.get(Prefs.CAP_BAND) == 1
    val bandColor = if (prefs.get(Prefs.CAP_BAND_COLOR) == 1) 0xFFF2F2EC.toInt() else 0xFF04090C.toInt()
    val bandAlpha = prefs.get(Prefs.CAP_BAND_ALPHA) * 255 / 100
    val bandMargin = floatArrayOf(0.25f, 0.5f, 0.85f)[prefs.get(Prefs.CAP_BAND_MARGIN).coerceIn(0, 2)]
    /** The radius of the band's corners, as a share of the lettering's size; 0 is square. */
    val radius = floatArrayOf(0f, 0.18f, 0.4f, 0.8f)[prefs.get(Prefs.CAP_BAND_CORNERS).coerceIn(0, 3)]
    val atTop = prefs.get(Prefs.CAP_PLACE) == 1
    val widthShare = prefs.get(Prefs.CAP_WIDTH) / 100f
    /** How tall a reply's row is at least: 0 as its lettering needs, 1 tall, 2 taller (see [replyRow]). */
    val replyRows = prefs.get(Prefs.REPLY_HEIGHT).coerceIn(0, 2)

    /**
     * The least height of a reply's row, for lettering of [size] in a picture [pictureHeight] tall. A tall row
     * is a finger's height (44 dp, or 56) where the picture is large enough for that, and is never less than
     * about twice the lettering; in a small picture (the settings' sample) it shrinks with the picture.
     */
    fun replyRow(size: Float, pictureHeight: Float, density: Float): Float = when (replyRows) {
        1 -> maxOf(size * 2.0f, minOf(44 * density, pictureHeight * 0.11f))
        2 -> maxOf(size * 2.6f, minOf(56 * density, pictureHeight * 0.14f))
        else -> 0f
    }

    /**
     * The color to write a line in whose game color is [ink] ("#rrggbb", "" if not known): with the game's colors
     * chosen, the palette's nearest to it; otherwise, or with none known, [otherwise].
     */
    fun inkFor(ink: String, otherwise: Int): Int {
        if (!gameColors || ink.length != 7 || ink[0] != '#') return otherwise
        val rgb = ink.substring(1).toIntOrNull(16) ?: return otherwise
        return nearest(rgb)
    }

    companion object {
        val COLORS = intArrayOf(0xFFFFFFFF.toInt(), 0xFFFFF4DC.toInt(), 0xFFFFE94A.toInt(), 0xFFAEDCFF.toInt(), 0xFFB9F5B0.toInt(), 0xFF000000.toInt())
        const val GAME_COLORS = 6

        /**
         * The one palette every game's words are written in when the game's colors are chosen, whatever engine and
         * whatever way of coloring text the game has: white, and light colors around the wheel of hues, each
         * readable over the band and over the picture. A game's color is written in the palette's color of the
         * nearest hue: the scripted games' text colors are white, a yellow, a light blue, a red, a green, a dark
         * teal, grays and black; the colors of the games whose logic is in their data chunks are read from their
         * fonts (see the engine's Fonts::ink). A color
         * with little hue to it (grays, and black, which one game's caption strip writes in) is written in white.
         */
        val PALETTE = intArrayOf(
            0xFFFFE94A.toInt(),  // yellow
            0xFFFFC46B.toInt(),  // amber
            0xFFFFAD9E.toInt(),  // salmon
            0xFFF5B3E8.toInt(),  // pink
            0xFFCDB8FF.toInt(),  // violet
            0xFFAEDCFF.toInt(),  // light blue
            0xFFA6F0E4.toInt(),  // aqua
            0xFFB9F5B0.toInt(),  // light green
        )
        private val paletteHues = PALETTE.map { c -> FloatArray(3).also { android.graphics.Color.colorToHSV(c, it) }[0] }

        /** The palette's color for a game's color (0xRRGGBB). */
        fun nearest(rgb: Int): Int {
            val hsv = FloatArray(3)
            android.graphics.Color.colorToHSV(0xFF000000.toInt() or rgb, hsv)
            if (hsv[1] < 0.22f || hsv[2] < 0.15f) return 0xFFFFFFFF.toInt()
            var best = 0
            var bestGap = 360f
            for ((i, hue) in paletteHues.withIndex()) {
                val d = Math.abs(hue - hsv[0])
                val gap = minOf(d, 360f - d)
                if (gap < bestGap) {
                    bestGap = gap
                    best = i
                }
            }
            return PALETTE[best]
        }
        val OUTLINES = intArrayOf(0xFF000000.toInt(), 0xFFFFFFFF.toInt(), 0xFF06202C.toInt())
    }
}

/** Draws a caption and the replies on offer over a picture, in the app's own type (DD-017). */
object CaptionPainter {
    private val band = Paint(Paint.ANTI_ALIAS_FLAG)

    private fun paints(style: CaptionStyle, size: Float, ink: Int): Pair<TextPaint?, TextPaint> {
        val fill = TextPaint(Paint.ANTI_ALIAS_FLAG).apply {
            typeface = style.typeface
            textSize = size
            color = ink
            alpha = style.alpha
            when (style.shadow) {
                1 -> setShadowLayer(size * 0.18f, 0f, size * 0.05f, 0xC0000000.toInt())
                2 -> setShadowLayer(0.01f, size * 0.07f, size * 0.07f, 0xFF000000.toInt())
            }
        }
        if (style.outline == 0) return null to fill
        val stroke = TextPaint(Paint.ANTI_ALIAS_FLAG).apply {
            typeface = style.typeface
            textSize = size
            color = style.outlineColor
            alpha = style.alpha
            this.style = Paint.Style.STROKE
            strokeJoin = Paint.Join.ROUND
            strokeWidth = size * 0.045f * style.outline
        }
        return stroke to fill
    }

    private fun laid(text: String, paint: TextPaint, width: Int, centered: Boolean): StaticLayout =
        StaticLayout.Builder.obtain(text, 0, text.length, paint, maxOf(width, 1))
            .setAlignment(if (centered) Layout.Alignment.ALIGN_CENTER else Layout.Alignment.ALIGN_NORMAL)
            // Broken by the system's balanced method: a paragraph's lines come out near one length, with no
            // word left alone on the last. Words are never split.
            .setBreakStrategy(Layout.BREAK_STRATEGY_BALANCED)
            .setHyphenationFrequency(Layout.HYPHENATION_FREQUENCY_NONE).build()

    private fun text(canvas: Canvas, text: String, pair: Pair<TextPaint?, TextPaint>, x: Float, y: Float, width: Int, centered: Boolean): Float {
        val fill = laid(text, pair.second, width, centered)
        canvas.save()
        canvas.translate(x, y)
        pair.first?.let { laid(text, it, width, centered).draw(canvas) }
        fill.draw(canvas)
        canvas.restore()
        return fill.height.toFloat()
    }

    /**
     * Draws [caption] (null: none) and [replies] within [picture]. [replyBoxes] receives where each reply
     * was drawn, for touches. [replyColor] is the color of the replies' lettering.
     */
    fun draw(canvas: Canvas, picture: RectF, style: CaptionStyle, caption: String?, replies: List<String>, replyColor: Int,
             density: Float, replyBoxes: MutableList<RectF>, covered: RectF? = null, captionInk: Int? = null, replyInks: List<Int>? = null) {
        replyBoxes.clear()
        covered?.setEmpty()
        if (caption.isNullOrEmpty() && replies.isEmpty()) return
        val size = picture.height() * style.sizeShare
        val width = (picture.width() * style.widthShare).toInt()
        val margin = size * style.bandMargin
        val gap = size * 0.3f
        // (Black chosen for the words is black for the replies too; otherwise each reply in its own color, if given.)
        val captionPaints = paints(style, size, captionInk ?: style.color)
        val replyPaints = paints(style, size, if (style.color == 0xFF000000.toInt()) style.color else replyColor)
        val ownReplyPaints = if (style.color == 0xFF000000.toInt() || replyInks == null) null else replyInks.map { paints(style, size, it) }
        val rowPad = size * 0.3f
        // Measured first, so that the band can be drawn behind.
        val captionHeight = if (caption.isNullOrEmpty()) 0f else laid(caption, captionPaints.second, width, true).height.toFloat()
        val rowHeights = replies.map { maxOf(laid(it, replyPaints.second, width - (2 * rowPad).toInt(), false).height + 2 * rowPad, style.replyRow(size, picture.height(), density)) }
        var total = captionHeight + rowHeights.sum() + gap * (rowHeights.size - 1).coerceAtLeast(0)
        if (captionHeight > 0 && rowHeights.isNotEmpty()) total += gap
        val left = picture.centerX() - width / 2f
        val edge = size * 0.4f
        val top = if (style.atTop) picture.top + edge + margin else picture.bottom - edge - margin - total
        // (What the captions cover of the picture, band or no band: told to the engine, which moves ways to move
        // clear.)
        covered?.set(left - margin, top - margin, left + width + margin, top + total + margin)
        if (style.band) {
            band.style = Paint.Style.FILL
            band.color = style.bandColor
            band.alpha = style.bandAlpha
            val box = RectF(left - margin, top - margin, left + width + margin, top + total + margin)
            canvas.drawRoundRect(box, size * style.radius, size * style.radius, band)
        }
        var y = top
        if (captionHeight > 0) y += text(canvas, caption!!, captionPaints, left, y, width, true) + gap
        replies.forEachIndexed { i, reply ->
            val box = RectF(left, y, left + width, y + rowHeights[i])
            band.style = Paint.Style.FILL
            band.color = if (style.bandColor == 0xFFF2F2EC.toInt()) 0xFF000000.toInt() else 0xFFFFFFFF.toInt()
            band.alpha = 34
            canvas.drawRoundRect(box, size * style.radius * 0.75f, size * style.radius * 0.75f, band)
            val inner = laid(reply, replyPaints.second, width - (2 * rowPad).toInt(), false).height
            text(canvas, reply, ownReplyPaints?.getOrNull(i) ?: replyPaints, left + rowPad, y + (rowHeights[i] - inner) / 2, width - (2 * rowPad).toInt(), false)
            replyBoxes.add(box)
            y += rowHeights[i] + gap
        }
    }
}
