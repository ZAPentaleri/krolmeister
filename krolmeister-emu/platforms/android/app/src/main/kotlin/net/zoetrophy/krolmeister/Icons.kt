// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.content.res.Resources
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF

/**
 * A set of drawn icons for the modern view's controls (res/raw, e.g. icons_objects.txt): this project's own
 * drawings. Each icon is drawn on a square of 100 by 100 as layers in order, each a fill
 * color, an outline color and width ("none" for either) and SVG-style path data: M, L, H, V, C, S, Q and Z, capitals
 * absolute, small letters relative to the point before.
 */
class DrawnIcons(resources: Resources, id: Int) {
    private class Layer(val fill: Int?, val stroke: Int?, val width: Float, val path: Path)

    private val icons = HashMap<String, List<Layer>>()
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        strokeJoin = Paint.Join.ROUND
        strokeCap = Paint.Cap.ROUND
    }

    init {
        var name: String? = null
        var layers = ArrayList<Layer>()
        resources.openRawResource(id).bufferedReader().useLines { lines ->
            for (line in lines) {
                val words = line.trim().split(' ', limit = 5)
                when {
                    words[0] == "icon" && words.size >= 2 -> {
                        name?.let { icons[it] = layers }
                        name = words[1]
                        layers = ArrayList()
                    }
                    words[0] == "layer" && words.size == 5 ->
                        layers.add(Layer(color(words[1]), color(words[2]), words[3].toFloatOrNull() ?: 0f, parse(words[4])))
                }
            }
        }
        name?.let { icons[it] = layers }
    }

    fun has(name: String) = icons.containsKey(name)

    /** Draws an icon over [box], at [alpha] (0 to 255) of its colors' own. */
    fun draw(canvas: Canvas, name: String, box: RectF, alpha: Int) {
        val layers = icons[name] ?: return
        canvas.save()
        canvas.translate(box.left, box.top)
        canvas.scale(box.width() / 100f, box.height() / 100f)
        for (layer in layers) {
            layer.fill?.let {
                paint.style = Paint.Style.FILL
                paint.color = it
                paint.alpha = alpha
                canvas.drawPath(layer.path, paint)
            }
            layer.stroke?.let {
                if (layer.width <= 0f) return@let
                paint.style = Paint.Style.STROKE
                paint.strokeWidth = layer.width
                paint.color = it
                paint.alpha = alpha
                canvas.drawPath(layer.path, paint)
            }
        }
        canvas.restore()
    }

    private fun color(text: String): Int? {
        if (text.length != 7 || text[0] != '#') return null
        val rgb = text.substring(1).toIntOrNull(16) ?: return null
        return 0xFF000000.toInt() or rgb
    }

    /** SVG-style path data as a Path (the commands listed above; others end the path where they stand). */
    private fun parse(data: String): Path {
        val path = Path()
        val numbers = Regex("-?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][-+]?\\d+)?")
        var x = 0f
        var y = 0f
        var startX = 0f
        var startY = 0f
        var lastX2 = 0f      // (the last curve's second control point, for a smooth curve after it)
        var lastY2 = 0f
        var previous = ' '   // (the command before)
        for (part in Regex("[MLHVCSQZmlhvcsqz][^MLHVCSQZmlhvcsqz]*").findAll(data)) {
            val command = part.value[0]
            val n = numbers.findAll(part.value.substring(1)).map { it.value.toFloat() }.toList()
            val relative = command.isLowerCase()
            var i = 0
            fun next() = n.getOrElse(i++) { 0f }
            when (command.uppercaseChar()) {
                'M' -> {
                    var first = true
                    while (i + 1 < n.size || first) {
                        val nx = next() + if (relative) x else 0f
                        val ny = next() + if (relative) y else 0f
                        if (first) {
                            path.moveTo(nx, ny)
                            startX = nx
                            startY = ny
                        } else {
                            path.lineTo(nx, ny)
                        }
                        x = nx
                        y = ny
                        first = false
                    }
                }
                'L' -> while (i + 1 < n.size) {
                    x = next() + if (relative) x else 0f
                    y = next() + if (relative) y else 0f
                    path.lineTo(x, y)
                }
                'H' -> while (i < n.size) {
                    x = next() + if (relative) x else 0f
                    path.lineTo(x, y)
                }
                'V' -> while (i < n.size) {
                    y = next() + if (relative) y else 0f
                    path.lineTo(x, y)
                }
                'C' -> while (i + 5 < n.size) {
                    val bx = if (relative) x else 0f
                    val by = if (relative) y else 0f
                    val x1 = next() + bx
                    val y1 = next() + by
                    val x2 = next() + bx
                    val y2 = next() + by
                    x = next() + bx
                    y = next() + by
                    path.cubicTo(x1, y1, x2, y2, x, y)
                    lastX2 = x2
                    lastY2 = y2
                }
                // (A smooth curve: its first control point is the last one before it mirrored through the current
                // point, where the command before was a curve, or the current point itself.)
                'S' -> while (i + 3 < n.size) {
                    val bx = if (relative) x else 0f
                    val by = if (relative) y else 0f
                    val curveBefore = previous.uppercaseChar() == 'C' || previous.uppercaseChar() == 'S'
                    val x1 = if (curveBefore) 2 * x - lastX2 else x
                    val y1 = if (curveBefore) 2 * y - lastY2 else y
                    val x2 = next() + bx
                    val y2 = next() + by
                    x = next() + bx
                    y = next() + by
                    path.cubicTo(x1, y1, x2, y2, x, y)
                    lastX2 = x2
                    lastY2 = y2
                    previous = 'S'
                }
                'Q' -> while (i + 3 < n.size) {
                    val bx = if (relative) x else 0f
                    val by = if (relative) y else 0f
                    val x1 = next() + bx
                    val y1 = next() + by
                    x = next() + bx
                    y = next() + by
                    path.quadTo(x1, y1, x, y)
                }
                'Z' -> {
                    path.close()
                    x = startX
                    y = startY
                }
            }
            previous = command
        }
        return path
    }
}
