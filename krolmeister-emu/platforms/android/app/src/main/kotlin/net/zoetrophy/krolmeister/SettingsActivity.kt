// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.app.Activity
import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.widget.AdapterView
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Spinner
import android.widget.TextView

/**
 * The settings: one drop-down list for each of [Prefs.options].
 * Every setting takes a row of the same height, with its name on the left and its list on the
 * right; a setting that needs explaining has a line of small print under its row. Each group has
 * the same space above its heading, and ends with a button that puts it back to its usual values.
 * The captions' group begins with a sample, drawn as the game will draw it.
 */
class SettingsActivity : Activity() {
    companion object {
        /** Given when the settings are opened from a game: text that names the game (see Prefs.ownSettings), its title,
         *  and whether it actually runs in the modern view (which may differ from the global preference for classic
         *  games). */
        const val GAME = "game"
        const val GAME_TITLE = "game_title"
        const val IS_MODERN = "is_modern"
        /** The form the game's original writes its award pictures in, as the engine reports it ("JPEG", "BMP"; none or
         *  "" where it writes none): named in the award pictures setting's faithful value. */
        const val AWARD_FORM = "award_form"
        /** Whether the game mixes its sound through its own sound library (games 1, 2 and V01): then it has the
         *  settings of [Prefs.SOUND_LIBRARY]. */
        const val SOUND_LIBRARY = "sound_library"
        private const val TAB = "tab"
    }

    // One style for every heading, one for every setting (its name and its value alike), one for notes.
    private fun TextView.headingStyle() {
        textSize = 18f
        setTypeface(typeface, Typeface.BOLD)
        setTextColor(0xFFFFFFFF.toInt())
    }

    private fun TextView.settingStyle() {
        textSize = 15f
        setTypeface(Typeface.DEFAULT, Typeface.NORMAL)
        setTextColor(0xFFE0E0E0.toInt())
        maxLines = 2
        ellipsize = null
        isSingleLine = false
    }

    private fun TextView.noteStyle() {
        textSize = 12f
        setTextColor(0xFFA0A0A0.toInt())
    }

    /** A caption and two replies over a plain ground, drawn exactly as the modern view draws them. */
    private class CaptionSample(context: Context, private val prefs: Prefs) : View(context) {
        private val ground = Paint()
        private val boxes = ArrayList<RectF>()

        override fun onMeasure(widthSpec: Int, heightSpec: Int) {
            val w = MeasureSpec.getSize(widthSpec)
            setMeasuredDimension(w, w * 375 / 620)  // the shape of a scene picture
        }

        override fun onDraw(canvas: Canvas) {
            val picture = RectF(0f, 0f, width.toFloat(), height.toFloat())
            ground.shader = android.graphics.LinearGradient(0f, 0f, width.toFloat(), height.toFloat(), 0xFF6C7F6A.toInt(), 0xFF2B2338.toInt(),
                android.graphics.Shader.TileMode.CLAMP)
            canvas.drawRect(picture, ground)
            val style = CaptionStyle(prefs)
            CaptionPainter.draw(canvas, picture, style, if (style.on) context.getString(R.string.sample_caption) else "",
                listOf(context.getString(R.string.sample_reply_1), context.getString(R.string.sample_reply_2)),
                ModernTheme.roundOnBlue.reply, resources.displayMetrics.density, boxes)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val prefs = Prefs(this)
        val dp = resources.displayMetrics.density
        val pad = (16 * dp).toInt()
        val rowHeight = (52 * dp).toInt()
        var sample: CaptionSample? = null
        val column = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad, pad, pad)
        }
        column.addView(TextView(this).apply {
            text = getString(R.string.settings)
            textSize = 24f
            setTextColor(0xFFFFFFFF.toInt())
        })
        // Opened from a game, the games' own settings can be made that game's alone (see Prefs.ownSettings).
        val game = intent.getStringExtra(GAME)
        val gameTitle = intent.getStringExtra(GAME_TITLE) ?: getString(R.string.this_game)
        prefs.game = game
        // Which view's settings are shown. From a game: those of the view it is being played in, and no others.
        // From the library: either view's, on two tabs.
        // (The NEO flavor has the classic view alone.)
        val showing = if (!prefs.modernAllowed) Prefs.FOR_CLASSIC else if (game != null) (if (intent.getBooleanExtra(IS_MODERN, prefs.modernView)) Prefs.FOR_MODERN else Prefs.FOR_CLASSIC) else intent.getIntExtra(TAB, if (prefs.modernView) Prefs.FOR_MODERN else Prefs.FOR_CLASSIC)
        if (game == null && prefs.modernAllowed) {
            val tabs = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                setPadding(0, (12 * dp).toInt(), 0, 0)
            }
            for ((which, name) in listOf(Prefs.FOR_MODERN to R.string.tab_modern, Prefs.FOR_CLASSIC to R.string.tab_classic)) {
                tabs.addView(Button(this).apply {
                    text = getString(name)
                    isAllCaps = false
                    textSize = 15f
                    // The tab showing is marked: bold, underlined, and not to be pressed again.
                    if (which == showing) {
                        setTypeface(typeface, Typeface.BOLD)
                        paintFlags = paintFlags or Paint.UNDERLINE_TEXT_FLAG
                        isEnabled = false
                        setTextColor(0xFFFFFFFF.toInt())
                    }
                    setOnClickListener {
                        intent.putExtra(TAB, which)
                        recreate()
                    }
                }, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
            }
            column.addView(tabs, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
        }
        for ((heading, options) in Prefs.options) {
            val belongs = Prefs.belongs[heading] ?: Prefs.FOR_BOTH
            if (belongs != Prefs.FOR_BOTH && belongs != showing) continue
            if (!BuildConfig.KROL_EMULATION && heading == R.string.settings_which_view) continue
            // (A group of a game's own settings only, as This game's, shows only when the screen is opened from a
            // game.)
            if (game == null && options.isNotEmpty() && options.all { it in Prefs.PER_GAME }) continue
            // Whose settings the rows of this group show and change: a game's own, or everyone's.
            val scope = if (heading == R.string.settings_game) game else null
            column.addView(TextView(this).apply {
                text = getString(heading)
                headingStyle()
                setPadding(0, (24 * dp).toInt(), 0, (4 * dp).toInt())
            })
            if (heading == R.string.settings_game) {
                val own = game != null && prefs.ownSettings(game)
                if (game != null) {
                    column.addView(android.widget.CheckBox(this).apply {
                        text = getString(R.string.game_own, gameTitle)
                        settingStyle()
                        isChecked = own
                        minimumHeight = rowHeight
                        setOnCheckedChangeListener { _, ticked ->
                            prefs.setOwnSettings(game, ticked)
                            recreate()
                        }
                    }, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
                }
                column.addView(TextView(this).apply {
                    text = if (game == null) getString(R.string.note_game_all) else if (own) getString(R.string.note_game_own, gameTitle)
                        else getString(R.string.note_game_shared)
                    noteStyle()
                    setPadding(0, 0, 0, (6 * dp).toInt())
                }, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
            }
            if (options.isEmpty()) {
                // A heading with a note of its own and nothing to set.
                column.addView(TextView(this).apply {
                    text = getString(R.string.shortcuts_list)
                    noteStyle()
                    setPadding(0, (4 * dp).toInt(), 0, (6 * dp).toInt())
                }, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
                continue
            }
            if (heading == R.string.settings_captions) {
                sample = CaptionSample(this, prefs)
                column.addView(sample, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT).apply { bottomMargin = (8 * dp).toInt() })
                val sets = LinearLayout(this).apply {
                    orientation = LinearLayout.HORIZONTAL
                    gravity = Gravity.CENTER_VERTICAL
                    minimumHeight = rowHeight
                }
                sets.addView(TextView(this).apply {
                    text = getString(R.string.caption_sets)
                    settingStyle()
                }, LinearLayout.LayoutParams(0, WRAP_CONTENT, 2f))
                val buttons = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
                for ((i, name) in listOf(R.string.set_usual, R.string.set_large, R.string.set_contrast).withIndex()) {
                    buttons.addView(Button(this).apply {
                        text = getString(name)
                        isAllCaps = false
                        textSize = 13f
                        setOnClickListener {
                            prefs.reset(Prefs.CAPTION_OPTIONS.filter { it != Prefs.CAPTIONS }, Prefs.CAPTION_SETS[i])
                            recreate()
                        }
                    }, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
                }
                sets.addView(buttons, LinearLayout.LayoutParams(0, WRAP_CONTENT, 3f))
                column.addView(sets, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
            }
            for (option in options) {
                // (A setting kept for each game on its own shows only when the screen is opened from a game.)
                val perGame = option in Prefs.PER_GAME
                if (perGame && game == null) continue
                // (The sound library's settings show only for the games that have one, games 1, 2 and V01.)
                if (option in Prefs.SOUND_LIBRARY && !intent.getBooleanExtra(SOUND_LIBRARY, false)) continue
                // (Which view to play in shows only once the modern view has been turned on.)
                if (option === Prefs.VIEW && !prefs.modernAllowed) continue
                val read = { if (perGame) prefs.getPerGame(option, game!!) else prefs.get(option, scope) }
                val write = { value: Int -> if (perGame) prefs.setPerGame(option, game!!, value) else prefs.set(option, scope, value) }
                val row = LinearLayout(this).apply {
                    orientation = LinearLayout.HORIZONTAL
                    gravity = Gravity.CENTER_VERTICAL
                    minimumHeight = rowHeight
                }
                // The name takes what room the list leaves, and never less than two fifths of the row.
                row.addView(TextView(this).apply {
                    text = getString(option.title)
                    settingStyle()
                }, LinearLayout.LayoutParams(0, WRAP_CONTENT, 2f))
                row.addView(Spinner(this).apply {
                    // The value showing is written in the same style as the setting's name; the list
                    // that drops down keeps the system's own look.
                    // (The award pictures' faithful value names the form the engine reports for the game, where it
                    // does.)
                    val awardForm = intent.getStringExtra(AWARD_FORM).orEmpty()
                    val labels = option.values.map {
                        if (option === Prefs.AWARD_PICTURES && it == 1 && awardForm.isNotEmpty()) getString(R.string.award_pictures_original_form, awardForm)
                        else option.label(context, it)
                    }
                    adapter = object : ArrayAdapter<String>(context, android.R.layout.simple_spinner_item, labels) {
                        override fun getView(position: Int, convertView: View?, parent: ViewGroup): View =
                            super.getView(position, convertView, parent).also { (it as? TextView)?.settingStyle() }
                    }.apply { setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item) }
                    setSelection(option.values.indexOf(read()).coerceAtLeast(0))
                    onItemSelectedListener = object : AdapterView.OnItemSelectedListener {
                        override fun onItemSelected(parent: AdapterView<*>?, view: View?, position: Int, id: Long) {
                            if (read() != option.values[position]) {
                                write(option.values[position])
                                // (From a game, changing the view changes which settings there are to show.)
                                if (option === Prefs.VIEW && game != null) recreate()
                                // (Turning the modern view on or off changes which settings and tabs there are.)
                                if (option === Prefs.MODERN_ON) recreate()
                            }
                            sample?.invalidate()
                        }

                        override fun onNothingSelected(parent: AdapterView<*>?) {}
                    }
                }, LinearLayout.LayoutParams(0, WRAP_CONTENT, 3f))
                column.addView(row, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
                if (option.note != 0) {
                    column.addView(TextView(this).apply {
                        text = getString(option.note)
                        noteStyle()
                        setPadding(0, 0, 0, (6 * dp).toInt())
                    }, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
                }
            }
            column.addView(Button(this).apply {
                text = getString(R.string.usual_values)
                isAllCaps = false
                textSize = 13f
                setOnClickListener {
                    val shared = options.filter { it !in Prefs.PER_GAME }
                    if (scope != null && prefs.ownSettings(scope)) prefs.resetOwn(shared, scope) else prefs.reset(shared)
                    if (game != null) for (option in options.filter { it in Prefs.PER_GAME }) prefs.setPerGame(option, game, option.default)
                    recreate()
                }
            }, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT).apply { gravity = Gravity.END })
        }
        setContentView(ScrollView(this).apply { addView(column) })
        keepClearOfSystemBars()
    }
}
