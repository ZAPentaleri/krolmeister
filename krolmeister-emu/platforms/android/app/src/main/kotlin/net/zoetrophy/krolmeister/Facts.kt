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

/** What the engine says the modern view should show (see the engine's presentationFacts). */
class Facts(json: String) {
    // (A button's id is the app's own for its role: Help and the purse have numbers of their own here, for the engine
    // numbers them differently from game to game. engineId is the engine's, for telling it of a press.)
    // (icon: the drawing the engine names for the element's own look, "" for its role's; open: what it opens is up.)
    class Button(val id: Int, val off: Boolean, val news: Boolean, val engineId: Int, val role: String = "", val icon: String = "",
                 val open: Boolean = false)

    /** One of the game's interface elements, in the vocabulary every engine shares (docs/modern-ui-interface.md): its
     *  role, its kind ("button", "bar", "dialog", "counter"), the action that presses it (-1 none), and its state. The
     *  app handles each by its role alone, knowing nothing of any one game. */
    class Element(val role: String, val kind: String, val action: Int, val shown: Boolean, val enabled: Boolean, val open: Boolean,
                  val news: Boolean, val page: String, val icon: String, val value: String, val currency: String)

    private val o = JSONObject(json)
    val screen: String = o.optString("screen", "game")
    val view: Rect = o.optJSONArray("view").let { v -> if (v != null && v.length() == 4) Rect(v.getInt(0), v.getInt(1), v.getInt(2), v.getInt(3)) else Rect(0, 0, 640, 480) }
    val ui: List<Element>? = o.optJSONArray("ui")?.let { a ->
        (0 until a.length()).map {
            a.getJSONObject(it).let { e ->
                Element(e.optString("role"), e.optString("kind"), e.optInt("action", -1), e.optBoolean("shown"), e.optBoolean("enabled", true),
                    e.optBoolean("open"), e.optBoolean("news"), e.optString("page"), e.optString("icon"), e.optString("value"), e.optString("currency"))
            }
        }
    }
    /** Whether an element of a role is up now (a dialog open, a button showing it open). */
    fun opened(role: String) = ui?.any { it.role == role && it.open } == true
    // The bar's buttons, from the elements: each button (or strip) shown that has an action, numbered by the app for
    // its role (the menu, inventory, journal, phone, help, task list and money have numbers of their own; any other
    // role is numbered after its action, clear of the app's own; a second button of a role, such as a second device for
    // calling, numbered after its action too).
    private val fromUi: List<Button>? = ui?.filter { (it.kind == "button" || it.kind == "bar") && it.shown && it.action >= 0 }?.let { list ->
        val taken = HashSet<Int>()
        list.map { e ->
            var id = when (e.role) {
                "menu" -> ModernView.MENU
                "inventory" -> ModernView.INVENTORY
                "journal" -> ModernView.NOTEBOOK
                "phone" -> ModernView.PHONE
                "help" -> ModernView.HELP
                "tasks" -> ModernView.TASKS
                "money" -> ModernView.PURSE
                else -> ModernView.ROLE_FIRST + e.action
            }
            if (!taken.add(id)) {
                id = ModernView.ROLE_FIRST + e.action
                taken.add(id)
            }
            Button(id, !e.enabled, e.news, e.action, e.role, e.icon, e.open)
        }
    }?.distinctBy { it.id }
    val bar: List<Button> = fromUi ?: o.optJSONArray("bar").let { a ->
        (0 until (a?.length() ?: 0)).map {
            a!!.getJSONObject(it).let { b ->
                val engineId = b.getInt("id")
                val id = when (b.optString("role")) {
                    "help" -> ModernView.HELP
                    "purse" -> ModernView.PURSE
                    else -> engineId
                }
                Button(id, b.getBoolean("off"), b.getBoolean("news"), engineId, b.optString("role"))
            }
        }
    }
    val items: List<Int> = o.optJSONArray("items").let { a -> (0 until (a?.length() ?: 0)).map { a!!.getInt(it) } }
    val held: Int = o.optInt("held", -1)
    /** The form the original writes its award pictures in ("JPEG", "BMP"), "" where it writes none. */
    val awardForm: String = o.optString("awardForm", "")
    /** The game's own inventory pop-up is up and the engine gives the action that closes it as its own close control
     *  does (its "inventory" dialog element open, with an action; -1 otherwise): the inventory shown is then the
     *  game's, opened and closed by the game, a tap in it the pop-up's own click (docs/modern-ui-interface.md). */
    val inventoryClose: Int = ui?.firstOrNull { it.role == "inventory" && it.kind == "dialog" && it.open && it.action >= 0 }?.action ?: -1
    val text: String = o.optString("text", "")
    /** The color the game writes the words in, "#rrggbb" ("" if not known); and each reply's. */
    val ink: String = o.optString("ink", "")
    val replyInks: List<String> = o.optJSONArray("replyInks").let { a -> (0 until (a?.length() ?: 0)).map { a!!.optString(it) } }
    val kind: String = o.optString("kind", "notice")
    /** One of the words the game shows now, in the form every engine shares (docs/modern-ui-interface.md, "Captions"):
     *  its kind ("spoken", "sound", "conversation", "phone", "note", "reply"), the game's text, the speaker's name the
     *  game writes ("" none), its color ("#rrggbb", "" not known), whether the game shows it now, whether the game's
     *  captions setting takes it away (the app's captions setting stands for it), how long it stays ("sound", "time",
     *  "kept", "pick") and the milliseconds counted, the original's place for it, and a reply's number to choose it
     *  by. */
    class Caption(val kind: String, val text: String, val speaker: String, val ink: String, val shown: Boolean, val gated: Boolean,
                  val until: String, val ms: Int, val place: String, val action: Int)
    /** The captions, where the engine reports them (null for an engine that does not yet). */
    val captions: List<Caption>? = o.optJSONArray("captions")?.let { a ->
        (0 until a.length()).map {
            a.getJSONObject(it).let { c ->
                Caption(c.optString("kind"), c.optString("text"), c.optString("speaker"), c.optString("ink"), c.optBoolean("shown", true),
                    c.optBoolean("gated"), c.optString("until"), c.optInt("ms", -1), c.optString("place"), c.optInt("action", -1))
            }
        }
    }
    val replies: List<String> = o.optJSONArray("replies").let { a -> (0 until (a?.length() ?: 0)).map { a!!.getString(it) } }
    val question: Int = o.optInt("question", -1)
    val typing: Boolean = o.optBoolean("typing", false)
    /** Whether the game waits for the space bar (the driving puzzle). */
    val space: Boolean = o.optBoolean("space", false)
    val puzzle: Boolean = o.optBoolean("puzzle", false)
    val frames: Int = o.optInt("frames", 0)
    /** A place that can be touched now: "go" (with the way it leads), "person" or "thing"; its area is in the scene
     *  picture's own measure. */
    // (outline: a thing's shape as x, y pairs, where the engine found one; head: where a person's head is, if known.)
    class Place(val kind: String, val way: String, val area: Rect, val outline: IntArray?, val head: IntArray?)
    val places: List<Place> = o.optJSONArray("places").let { a ->
        (0 until (a?.length() ?: 0)).map {
            a!!.getJSONObject(it).let { p -> p.getJSONArray("area").let { r -> Place(p.optString("kind"), p.optString("way"), Rect(r.getInt(0), r.getInt(1), r.getInt(2), r.getInt(3)),
                numbers(p.optJSONArray("outline"), 8), numbers(p.optJSONArray("head"), 2)) } }
        }
    }
    /** The pointer, while a mouse or the steering pad is in use: what it is over ("" when it is not shown), and where
     *  in the scene picture. */
    private val pointer = o.optJSONObject("pointer")
    val pointerShape: String = pointer?.optString("shape") ?: ""
    val pointerWay: String = pointer?.optString("way") ?: ""
    val pointerX: Int = pointer?.optInt("x") ?: 0
    val pointerY: Int = pointer?.optInt("y") ?: 0
    val pointerOver: Boolean = pointer?.optBoolean("over") ?: false
    val pointerItem: Int = pointer?.optInt("item", -1) ?: -1
    /** What the game asks of the app: "settings" when its set-up page was chosen in its menu. */
    val wants: String = o.optString("wants", "")
    /** What the menu can do now, while the game's menu would be up. */
    class Menu(val canContinue: Boolean, val second: Boolean, val more: Boolean, val credits: Boolean, val help: Boolean, val unsaved: Boolean,
               val saves: List<String>)
    val menu: Menu? = o.optJSONObject("menu")?.let { m ->
        Menu(m.optBoolean("continue"), m.optBoolean("second"), m.optBoolean("more"), m.optBoolean("credits"), m.optBoolean("help"),
            m.optBoolean("unsaved"), m.optJSONArray("saves").let { a -> (0 until (a?.length() ?: 0)).map { a!!.getString(it) } })
    }
    val inGame get() = screen == "game"
    /** The look of the modern view's controls the game asks for: "squareOnBlack" (square controls on plain
     *  black), "violetOnPlum" (round violet controls on plum), "" for round controls on blue. */
    val controls: String = o.optString("controls", "")
    val squareOnBlack get() = controls == "squareOnBlack"
    /** The character played's own variant of the drawn icons, where the game gives its characters their own ("" if
     *  not). */
    val variant: String = o.optString("variant", "")
    /** The look of the controls the engine names for the character played ("wood"), "" for the game's own. */
    val theme: String = o.optString("theme", "")
    /** The player's money, where the game keeps some: the amount as the game writes it, its currency, the drawn icon
     *  standing for it, and the engine's number for the game's own button for it (-1: pressing it does nothing). */
    class Money(val amount: String, val currency: String, val icon: String, val button: Int)
    // (From the elements: the money counter, only while the game shows it, as the original makes it appear; what
    // pressing it does, the counter's own action.)
    val money: Money? = if (ui != null) {
        ui.firstOrNull { it.kind == "counter" && it.role == "money" && it.shown }?.let { c -> Money(c.value, c.currency, c.icon, c.action) }
    } else o.optJSONObject("money")?.let { m ->
        Money(m.optString("amount"), m.optString("currency"), m.optString("icon"), m.optInt("button", -1))
    }

    private fun numbers(a: org.json.JSONArray?, least: Int): IntArray? =
        if (a == null || a.length() < least || a.length() % 2 != 0) null else IntArray(a.length()) { a.getInt(it) }

    companion object {
        /** A line of the game's text without the game's own marks in it; its line-break mark becomes a new line. */
        // (In the games seen so far the text is not laid out line by line: a break mark is the writer's own, as
        // after a greeting or before a signature, and is kept. Runs of spaces are closed up, and breaks at the
        // very end dropped.)
        fun plain(text: String) = text.replace(Regex("<n>", RegexOption.IGNORE_CASE), "\n").replace(Regex("<[^>]*>"), "")
            .replace(Regex("[ \\t]+"), " ").replace(Regex(" *\n *"), "\n").trim()
    }
}
