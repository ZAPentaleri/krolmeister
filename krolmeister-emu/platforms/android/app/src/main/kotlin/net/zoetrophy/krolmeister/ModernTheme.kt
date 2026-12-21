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
 * The look of everything the modern view draws for a design era (DD-001): its colors, and the
 * texture that fills the margins beside the picture. All of it is this project's own drawing.
 */
class ModernTheme(
    val marginDeep: Int, val marginLight: Int, val edge: Int, val accent: Int,
    val fill: Int, val line: Int, val icon: Int, val panel: Int, val slot: Int, val reply: Int,
    /** The round controls' faces: none (a plain [fill]), clouds like the margins', or wood; between two colors. */
    val face: Int = FACE_PLAIN, val faceDeep: Int = fill, val faceLight: Int = fill,
) {
    /** A square of the margins' texture, to be repeated: a soft mottle between the era's two blues. */
    fun texture(): Bitmap {
        val n = 256
        val t = noise(n, 2004, intArrayOf(4, 16, 64), floatArrayOf(0.55f, 0.32f, 0.13f))
        return Bitmap.createBitmap(IntArray(n * n) { mix(marginDeep, marginLight, t[it]) }, n, n, Bitmap.Config.ARGB_8888)
    }

    /** A square of the round controls' face, to be repeated (each control shows a different part of it), or null. */
    fun faceTexture(): Bitmap? {
        val n = 128
        val pixels = when (face) {
            FACE_CLOUDS -> noise(n, 2005, intArrayOf(2, 6, 24), floatArrayOf(0.5f, 0.35f, 0.15f)).let { t ->
                IntArray(n * n) { mix(faceDeep, faceLight, t[it]) }
            }
            FACE_WOOD -> {
                // Grain running across: rings at uneven spacing (a slow noise added to the height bends and spreads
                // them), each ring's line of its own strength (most light, a few dark), long fibers along them, and a
                // broad tonal drift.
                val bend = noise(n, 2006, intArrayOf(2, 4), floatArrayOf(0.7f, 0.3f))
                val fiber = noise(n, 2007, intArrayOf(32), floatArrayOf(1f))
                val drift = noise(n, 2008, intArrayOf(2), floatArrayOf(1f))
                val spread = noise(n, 2009, intArrayOf(1, 2), floatArrayOf(0.6f, 0.4f))
                val dice = Random(2010L)
                val rings = 9
                val strength = FloatArray(rings) { val d = dice.nextFloat(); 0.3f + 0.7f * d * d * d }
                IntArray(n * n) { i ->
                    val x = i % n
                    val y = i / n
                    val h = (y / n.toFloat() + bend[i] * 0.12f + spread[i] * 0.22f) * rings
                    val whole = kotlin.math.floor(h)
                    val k = ((whole.toInt() % rings) + rings) % rings
                    // (1 at a ring's line)
                    val ring = 0.5f + 0.5f * kotlin.math.cos((h - whole - 0.5f) * 2f * Math.PI.toFloat())
                    // (rows read eight apart: fibers eight times longer than high, still repeating)
                    val f = fiber[((y * 8) % n) * n + x]
                    val r5 = ring * ring * ring * ring * ring
                    mix(faceDeep, faceLight, (0.42f + 0.3f * f + 0.3f * drift[i] - 0.95f * strength[k] * r5).coerceIn(0f, 1f))
                }
            }
            else -> return null
        }
        return Bitmap.createBitmap(pixels, n, n, Bitmap.Config.ARGB_8888)
    }

    companion object {
        const val FACE_PLAIN = 0
        const val FACE_CLOUDS = 1
        const val FACE_WOOD = 2

        /** Smooth noise over an n by n square that repeats without a seam: grids of chance values at several sizes
         *  ([cells] across), read with interpolation and summed by [weights]; values from 0 to 1. */
        fun noise(n: Int, seed: Int, cells: IntArray, weights: FloatArray): FloatArray {
            val dice = Random(seed.toLong())
            val out = FloatArray(n * n)
            for ((k, c) in cells.withIndex()) {
                val g = Array(c + 1) { FloatArray(c + 1) { dice.nextFloat() } }
                for (i in 0..c) {  // the edges match, so that the square repeats without a seam
                    g[i][c] = g[i][0]
                    g[c][i] = g[0][i]
                }
                fun ease(t: Float) = t * t * (3 - 2 * t)
                for (y in 0 until n) {
                    val fy = y * c / n.toFloat()
                    val y0 = fy.toInt()
                    val ty = ease(fy - y0)
                    for (x in 0 until n) {
                        val fx = x * c / n.toFloat()
                        val x0 = fx.toInt()
                        val tx = ease(fx - x0)
                        val top = g[y0][x0] + (g[y0][x0 + 1] - g[y0][x0]) * tx
                        val bottom = g[y0 + 1][x0] + (g[y0 + 1][x0 + 1] - g[y0 + 1][x0]) * tx
                        out[y * n + x] += (top + (bottom - top) * ty) * weights[k]
                    }
                }
            }
            for (i in out.indices) out[i] = out[i].coerceIn(0f, 1f)
            return out
        }

        fun mix(a: Int, b: Int, t: Float): Int {
            fun part(shift: Int) = (((a shr shift) and 0xFF) + ((((b shr shift) and 0xFF) - ((a shr shift) and 0xFF)) * t)).toInt()
            return (0xFF shl 24) or (part(16) shl 16) or (part(8) shl 8) or part(0)
        }

        /** Round controls on blue: deep blues, with a warm gold for what matters; the controls' faces a deep blue-green,
         *  clouded like the margins. */
        val roundOnBlue = ModernTheme(
            marginDeep = 0xFF0B2A3A.toInt(), marginLight = 0xFF1B5568.toInt(), edge = 0xFF041219.toInt(), accent = 0xFFD2AE5A.toInt(),
            fill = 0xFF174A55.toInt(), line = 0xFF6FABB2.toInt(), icon = 0xFFE9F1F3.toInt(), panel = 0xF00B2532.toInt(),
            slot = 0xFF02080B.toInt(), reply = 0xFFF0D48A.toInt(),
            face = FACE_CLOUDS, faceDeep = 0xFF0B2E38.toInt(), faceLight = 0xFF2D727E.toInt(),
        )

        /** The "wood" look a game may give a character (the facts' "theme"; game 15's Hardy brothers): the round-on-blue
         *  look, but the controls' faces a yellowish tan wood, after their wooden bar. */
        val wood = ModernTheme(
            marginDeep = 0xFF0B2A3A.toInt(), marginLight = 0xFF1B5568.toInt(), edge = 0xFF041219.toInt(), accent = 0xFFD2AE5A.toInt(),
            fill = 0xFFAF894E.toInt(), line = 0xFFE6CF96.toInt(), icon = 0xFFFFF6E2.toInt(), panel = 0xF00B2532.toInt(),
            slot = 0xFF02080B.toInt(), reply = 0xFFF0D48A.toInt(),
            face = FACE_WOOD, faceDeep = 0xFF8E6B39.toInt(), faceLight = 0xFFCFA867.toInt(),
        )

        /** Square controls on black: plain black around, the controls' faces a brighter blue-green. */
        val squareOnBlack = ModernTheme(
            marginDeep = 0xFF000000.toInt(), marginLight = 0xFF000000.toInt(), edge = 0xFF000000.toInt(), accent = 0xFFD2AE5A.toInt(),
            fill = 0xFF1E6A6C.toInt(), line = 0xFF9ADAD5.toInt(), icon = 0xFFF0F6F3.toInt(), panel = 0xF0102E28.toInt(),
            slot = 0xFF04100D.toInt(), reply = 0xFFF0D48A.toInt(),
        )

        /** Violet controls on plum (DD-026): a placeholder look, a dark plum around and the controls' faces a
         *  muted violet, with the line marks. */
        val violetOnPlum = ModernTheme(
            marginDeep = 0xFF1C1022.toInt(), marginLight = 0xFF3A2244.toInt(), edge = 0xFF0A050C.toInt(), accent = 0xFFD8B26A.toInt(),
            fill = 0xFF4A2E58.toInt(), line = 0xFFB89AC4.toInt(), icon = 0xFFF2EAF4.toInt(), panel = 0xF01C1022.toInt(),
            slot = 0xFF07030A.toInt(), reply = 0xFFF0D48A.toInt(),
            face = FACE_CLOUDS, faceDeep = 0xFF2E1A38.toInt(), faceLight = 0xFF61407A.toInt(),
        )
    }
}
