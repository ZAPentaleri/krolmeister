// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.view.MotionEvent
import android.view.View

// How far from the middle of the pause screen a press carries the game on, in Play marks' sizes.
private const val PLAY_AREA = 2f

/**
 * The pause screen over a view of the game (the classic view's controls, the modern view's layer): the view darkened,
 * the Play mark in its middle, and faintly the circle around it, twice the mark's size. While paused, the game
 * carries on only from a press on its Play mark: one that starts and ends within that circle, the same rule in both
 * views.
 *
 * The mark is [markDp] in size (r); its triangle's back edge stands [back] r left of the middle, its corners [high] r
 * above and below it, its tip [tip] r right of it.
 */
class PlayOverlay(
    private val view: View,
    private val markDp: Float,
    private val back: Float,
    private val high: Float,
    private val tip: Float,
    private val play: () -> Unit,
) {
    private val density = view.resources.displayMetrics.density
    private val path = Path()
    private var pressed = false

    private fun radius() = PLAY_AREA * markDp * density
    private fun inside(x: Float, y: Float): Boolean {
        val dx = x - view.width / 2f
        val dy = y - view.height / 2f
        return dx * dx + dy * dy <= radius() * radius()
    }

    /** A touch while paused: Play is pressed only within its circle, the press starting and ending there. */
    fun touch(e: MotionEvent) {
        val within = inside(e.x, e.y)
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> pressed = within
            MotionEvent.ACTION_UP -> {
                if (pressed && within) play()
                pressed = false
            }
            MotionEvent.ACTION_CANCEL -> pressed = false
        }
    }

    /** Draws the pause screen over the view with its paint, which is left filling. */
    fun draw(canvas: Canvas, paint: Paint) {
        val width = view.width.toFloat()
        val height = view.height.toFloat()
        paint.style = Paint.Style.FILL
        paint.pathEffect = null
        paint.color = 0xA0000000.toInt()
        canvas.drawRect(0f, 0f, width, height, paint)
        val r = markDp * density
        path.rewind()
        path.moveTo(width / 2f - r * back, height / 2f - r * high)
        path.lineTo(width / 2f + r * tip, height / 2f)
        path.lineTo(width / 2f - r * back, height / 2f + r * high)
        path.close()
        paint.color = 0xFFFFFFFF.toInt()
        canvas.drawPath(path, paint)
        // (The circle a press must fall in, faintly.)
        paint.style = Paint.Style.STROKE
        paint.strokeWidth = 2 * density
        paint.color = 0x60FFFFFF
        canvas.drawCircle(width / 2f, height / 2f, radius(), paint)
        paint.style = Paint.Style.FILL
    }
}
