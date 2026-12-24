// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.content.Context

/**
 * The player's settings for the on-screen controls (DD-014). Every setting is a
 * whole number chosen from a fixed list, so the settings screen can be built
 * from [options] alone.
 */
class Prefs(context: Context) {
    /** One setting: where it is kept, what it is called, and what it may be set to. */
    class Option(val key: String, val title: Int, val default: Int, val values: IntArray, val note: Int = 0,
                 val label: (Context, Int) -> String)

    private val store = context.getSharedPreferences("controls", Context.MODE_PRIVATE)

    fun get(option: Option): Int = store.getInt(option.key, option.default)

    /**
     * A hidden setting: kept in this same store under "hidden." and its name, 1 on, off unless set there by hand, and
     * shown in no menu. The makers' hidden switches: "debugoutput" (games 16, 17, 26 to 32), "testingmode" (games 1
     * and 2) and "sidecar" (games 30 to 32), each a stub.
     */
    fun hidden(name: String): Boolean = store.getInt("hidden.$name", 0) == 1
    /** A hidden switch of more than two values, set by hand as [hidden]'s; [default] when it is not set. */
    fun hiddenValue(name: String, default: Int): Int = store.getInt("hidden.$name", default)

    /** Whether the player chose to open a package's unrecognized content anyway, by its key
     *  ([NativeEngine.unrecognizedContent]). */
    fun openAnyway(key: String): Boolean = store.getBoolean("open_anyway.$key", false)
    fun setOpenAnyway(key: String) = store.edit().putBoolean("open_anyway.$key", true).apply()

    /** The game being played, if these settings are being read for one: text that names it (see ownSettings). */
    var game: String? = null
    fun set(option: Option, value: Int) = store.edit().putInt(option.key, value).apply()

    /** Puts settings back to their usual values, then sets those in [also]. */
    fun reset(which: List<Option>, also: Map<Option, Int> = emptyMap()) {
        val edit = store.edit()
        for (option in which) edit.remove(option.key)
        for ((option, value) in also) edit.putInt(option.key, value)
        edit.apply()
    }

    /** The modern view, or the classic one (the default, DD-016). */
    val modernView get() = modernAllowed && get(VIEW) == 0

    /** Whether the modern view may be chosen at all: off until the player turns it on in the settings. */
    val modernAllowed get() = BuildConfig.KROL_EMULATION && get(MODERN_ON) == 1

    // ── settings of the games themselves, shared by every game unless a game is given its own ──

    /** Whether [game] (any text that names it) has settings of its own in place of the shared ones. */
    fun ownSettings(game: String) = store.getBoolean("game_own_" + game.hashCode(), false)

    /**
     * Gives [game] settings of its own, or takes them away again. When it is first given them they start as
     * the shared ones stand; what it had before is kept if they are switched off and on again.
     */
    fun setOwnSettings(game: String, own: Boolean) {
        val edit = store.edit().putBoolean("game_own_" + game.hashCode(), own)
        if (own) {
            for (option in GAME_OPTIONS) {
                val key = option.key + "@" + game.hashCode()
                if (!store.contains(key)) edit.putInt(key, get(option))
            }
        }
        edit.apply()
    }

    /** One of the games' settings as it holds for [game]: its own if it has its own, else the shared one. */
    fun get(option: Option, game: String?): Int =
        if (game != null && ownSettings(game)) store.getInt(option.key + "@" + game.hashCode(), get(option)) else get(option)

    fun set(option: Option, game: String?, value: Int) {
        if (game != null && ownSettings(game)) store.edit().putInt(option.key + "@" + game.hashCode(), value).apply() else set(option, value)
    }

    /** A setting kept for [game] on its own ([PER_GAME]): its value for that game. */
    fun getPerGame(option: Option, game: String): Int = store.getInt(option.key + "@" + game.hashCode(), option.default)
    fun setPerGame(option: Option, game: String, value: Int) = store.edit().putInt(option.key + "@" + game.hashCode(), value).apply()

    /** Whether [game] (any text that names it) is played with its Bonus Edition content: its own choice if it has
     *  one, else the choice for every game (DD-025). */
    fun bonusEdition(game: String?): Boolean = when (if (game != null) getPerGame(BONUS_EDITION_GAME, game) else 0) {
        1 -> true
        2 -> false
        else -> get(BONUS_EDITION) == 1
    }

    /** How [game]'s text is drawn: its own choice if it has one, else the choice for every game (DD-033). 0 the
     *  original look, 1 smoothed, 2 native resolution. */
    fun textLook(game: String?): Int = when (if (game != null) getPerGame(TEXT_LOOK_GAME, game) else 0) {
        1 -> 1
        2 -> 0
        3 -> 2
        else -> get(TEXT_LOOK).coerceIn(0, 2)
    }

    /** How [game]'s award pictures are written: 0 off, 1 JPEG, 2 PNG, 3 PNG made larger (its own setting). */
    fun awardPictures(game: String?): Int = if (game != null) getPerGame(AWARD_PICTURES, game) else 0

    /** Games 1, 2 and V01: whether [game]'s set-up page drifts as the original's (its own setting, off unless
     *  chosen). */
    fun setupDrift(game: String?): Boolean = game != null && getPerGame(SETUP_DRIFT, game) == 1
    /** Games 1, 2 and V01: whether [game]'s sound is the library's own output (its own setting, the default) or the
     *  cleaner mix. */
    fun libraryOriginal(game: String?): Boolean = game == null || getPerGame(AUDIO_QUALITY, game) == 0

    /** Puts [game]'s own settings back to their usual values. */
    fun resetOwn(which: List<Option>, game: String) {
        val edit = store.edit()
        for (option in which) edit.putInt(option.key + "@" + game.hashCode(), option.default)
        edit.apply()
    }

    /**
     * What the player chose on a game's own set-up page (see [NativeEngine.gameSettings]); null if never
     * set, in which case the game's own defaults stand. Kept for each game apart, as the originals did
     * (the classic interface); [game] is any text that names the game.
     */
    fun gameSettings(game: String): IntArray? =
        store.getString("game_settings_" + game.hashCode(), null)?.split(",")?.mapNotNull { it.toIntOrNull() }
            ?.takeIf { it.size == 5 || it.size == 10 }?.toIntArray()

    fun setGameSettings(game: String, value: IntArray) =
        store.edit().putString("game_settings_" + game.hashCode(), value.joinToString(",")).apply()

    /** Seconds the game's pointer stays on screen after it was last used; 0 is for ever. */
    val pointerSeconds get() = get(POINTER_SECONDS)
    /** How the steering pad behaves: [PAD_TRACKPAD], [PAD_ABSOLUTE] or [PAD_STICK]. */
    var padMode
        get() = get(PAD_MODE)
        set(value) = set(PAD_MODE, value)
    /** Pointer travel for one unit of finger travel on the trackpad. */
    val trackpadSpeed get() = get(TRACKPAD_SPEED) / 100f
    /** Game pixels a second with the thumbstick pushed all the way. */
    val stickSpeed get() = get(STICK_SPEED).toFloat()
    var padOnLeft
        get() = get(PAD_SIDE) == 0
        set(value) = set(PAD_SIDE, if (value) 0 else 1)
    /** How see-through controls drawn over the picture are when left alone and when in use, 0 to 1. */
    val floatingLeast get() = minOf(get(FLOAT_LEAST), get(FLOAT_MOST)) / 100f
    val floatingMost get() = get(FLOAT_MOST) / 100f
    /** Seconds before controls drawn over the picture fade; 0 is never. */
    val floatingSeconds get() = get(FLOAT_SECONDS)
    val showPad get() = get(SHOW_PAD)
    val showDpad get() = get(SHOW_DPAD)
    val showKeyboard get() = get(SHOW_KEYBOARD)
    /** How far the classic view's controls are moved in from the sides of the screen, in dp. */
    /** Which keyboard types into the game: [KEYBOARD_SYSTEM], [KEYBOARD_BUILT_IN] or [KEYBOARD_AUTOMATIC]. */
    val keyboard get() = get(KEYBOARD)
    val classicOffsetX get() = get(CLASSIC_OFFSET_X)
    /** How far its lower controls are lifted from the bottom, in dp; [OFFSET_AUTOMATIC] to fit the screen's corners. */
    val classicOffsetY get() = get(CLASSIC_OFFSET_Y)

    companion object {
        const val PAD_TRACKPAD = 0
        const val PAD_ABSOLUTE = 1
        const val PAD_STICK = 2
        const val SHOW_AUTOMATIC = 0
        const val SHOW_ALWAYS = 1
        const val SHOW_NEVER = 2
        const val OFFSET_AUTOMATIC = -1
        const val KEYBOARD_SYSTEM = 0
        const val KEYBOARD_BUILT_IN = 1
        const val KEYBOARD_AUTOMATIC = 2

        private fun seconds(forZero: Int) = { c: Context, v: Int ->
            if (v == 0) c.getString(forZero) else c.resources.getQuantityString(R.plurals.seconds, v, v)
        }
        private fun oneOf(vararg names: Int) = { c: Context, v: Int -> c.getString(names[v]) }
        private val percent = { c: Context, v: Int -> c.getString(R.string.percent, v) }
        private val shown = oneOf(R.string.show_automatic, R.string.show_always, R.string.show_never)
        private val offset = { c: Context, v: Int ->
            if (v == OFFSET_AUTOMATIC) c.getString(R.string.offset_automatic) else c.getString(R.string.offset_dp, v)
        }

        val POINTER_SECONDS = Option("pointer_seconds", R.string.set_pointer_seconds, 5, intArrayOf(1, 2, 3, 5, 10, 30, 0),
            label = seconds(R.string.for_ever))
        val PAD_MODE = Option("pad_mode", R.string.set_pad_mode, PAD_TRACKPAD, intArrayOf(PAD_TRACKPAD, PAD_ABSOLUTE, PAD_STICK),
            label = oneOf(R.string.pad_trackpad, R.string.pad_absolute, R.string.pad_stick))
        val TRACKPAD_SPEED = Option("trackpad_speed", R.string.set_trackpad_speed, 150, intArrayOf(50, 75, 100, 150, 200, 300)) { c, v ->
            c.getString(R.string.times, v / 100f)
        }
        val STICK_SPEED = Option("stick_speed", R.string.set_stick_speed, 500, intArrayOf(250, 350, 500, 750, 1000)) { c, v ->
            c.getString(R.string.pixels_a_second, v)
        }
        val PAD_SIDE = Option("pad_side", R.string.set_pad_side, 0, intArrayOf(0, 1), label = oneOf(R.string.side_left, R.string.side_right))
        val FLOAT_LEAST = Option("float_least", R.string.set_float_least, 20, intArrayOf(0, 10, 20, 35, 50), label = percent)
        val FLOAT_MOST = Option("float_most", R.string.set_float_most, 65, intArrayOf(35, 50, 65, 80, 100), label = percent)
        val FLOAT_SECONDS = Option("float_seconds", R.string.set_float_seconds, 3, intArrayOf(1, 2, 3, 5, 10, 0), label = seconds(R.string.never))
        val SHOW_PAD = Option("show_pad", R.string.set_show_pad, SHOW_AUTOMATIC, intArrayOf(0, 1, 2), label = shown)
        val SHOW_DPAD = Option("show_dpad", R.string.set_show_dpad, SHOW_AUTOMATIC, intArrayOf(0, 1, 2), label = shown)
        val SHOW_KEYBOARD = Option("show_keyboard", R.string.set_show_keyboard, SHOW_AUTOMATIC, intArrayOf(0, 1, 2), label = shown)

        // These two belong to the classic view alone; the modern view will place its controls its own way.
        val CLASSIC_OFFSET_X = Option("classic_offset_x", R.string.set_classic_offset_x, 0,
            intArrayOf(0, 4, 8, 12, 16, 24, 32, 48, 64), label = offset)
        val CLASSIC_OFFSET_Y = Option("classic_offset_y", R.string.set_classic_offset_y, OFFSET_AUTOMATIC,
            intArrayOf(OFFSET_AUTOMATIC, 0, 4, 8, 12, 16, 24, 32, 48, 64), R.string.note_offset_y, offset)

        val KEYBOARD = Option("keyboard", R.string.set_keyboard, KEYBOARD_SYSTEM, intArrayOf(0, 1, 2), R.string.note_keyboard,
            oneOf(R.string.keyboard_system, R.string.keyboard_built_in, R.string.keyboard_automatic))

        private val onOff = oneOf(R.string.off, R.string.on)
        /** Names for values that are not 0, 1, 2...: each value with its name. */
        private fun named(vararg pairs: Pair<Int, Int>) = { c: Context, v: Int -> c.getString(pairs.firstOrNull { it.first == v }?.second ?: pairs[0].second) }

        // The games' own settings, shared by every game (a game can be given its own: see ownSettings). -1 leaves
        // the matter as each game sets it: its own usual values, and what was last chosen on its set-up page.
        private val loudness = { c: Context, v: Int -> if (v < 0) c.getString(R.string.as_game) else c.getString(R.string.percent, v) }
        private val steps = intArrayOf(-1) + IntArray(21) { it * 5 }
        val GAME_VOICE = Option("game_voice", R.string.set_game_voice, -1, steps, label = loudness)
        val GAME_MUSIC = Option("game_music", R.string.set_game_music, -1, steps, label = loudness)
        val GAME_EFFECTS = Option("game_effects", R.string.set_game_effects, -1, steps, label = loudness)
        val VOLUMES = listOf(GAME_VOICE, GAME_MUSIC, GAME_EFFECTS)
        // (With whether captions show at all, these are the settings every game shares in the modern view, where
        // they take the place of each game's own set-up page. See GAME_OPTIONS, below the captions.)

        // The view, and the modern view's own controls (DD-003).
        val MODERN_ON = Option("modern_on", R.string.set_modern_on, 0, intArrayOf(0, 1), R.string.note_modern_on, onOff)
        val VIEW = Option("view", R.string.set_view, 1, intArrayOf(1, 0), R.string.note_view, oneOf(R.string.view_modern, R.string.view_classic))
        val MODERN_WHERE = Option("modern_where", R.string.set_modern_where, 0, intArrayOf(0, 1, 2), R.string.note_modern_where,
            oneOf(R.string.where_automatic, R.string.where_beside, R.string.where_top))
        val MODERN_SIZE = Option("modern_size", R.string.set_modern_size, 56, intArrayOf(40, 48, 56, 64, 72), label = offset)
        val MODERN_LEAST = Option("modern_least", R.string.set_float_least, 35, intArrayOf(0, 10, 20, 35, 50), label = percent)
        val MODERN_MOST = Option("modern_most", R.string.set_float_most, 80, intArrayOf(35, 50, 65, 80, 100), label = percent)
        val MODERN_SECONDS = Option("modern_seconds", R.string.set_float_seconds, 3, intArrayOf(1, 2, 3, 5, 10, 0), label = seconds(R.string.never))
        val MARGIN_TEXTURE = Option("margin_texture", R.string.set_margin_texture, 1, intArrayOf(1, 0), label = oneOf(R.string.margin_black, R.string.margin_texture))
        val REPLY_HEIGHT = Option("reply_height", R.string.set_reply_height, 1, intArrayOf(0, 1, 2), label = oneOf(R.string.reply_type, R.string.reply_tall, R.string.reply_taller))
        val MODERN_POINTER = Option("modern_pointer", R.string.set_modern_pointer, 30, intArrayOf(20, 24, 30, 36, 44, 52, 64), R.string.note_modern_pointer, offset)
        val MODERN_PAD = Option("modern_pad", R.string.set_modern_pad, 0, intArrayOf(0, 1), R.string.note_modern_pad, onOff)
        val LESS_MOVEMENT = Option("less_movement", R.string.set_less_movement, 0, intArrayOf(0, 1), R.string.note_less_movement, onOff)

        // Marks over what can be touched, in the modern view: a shimmer over things, arrows over ways to move,
        // a question mark over people.
        val SHIMMER = Option("shimmer", R.string.set_shimmer, 1, intArrayOf(1, 0), R.string.note_shimmer, onOff)
        // (The three looks, chosen from samples (DD-048): none draws a line round the thing.)
        val SHIMMER_STYLE = Option("shimmer_style", R.string.set_shimmer_style, 0, intArrayOf(0, 1, 2),
            label = oneOf(R.string.style_sweep, R.string.style_lift, R.string.style_twinkles))
        // (In tenths of a second; 0 is only when asked.)
        val SHIMMER_EVERY = Option("shimmer_every_tenths", R.string.set_shimmer_every, 75, intArrayOf(0, 20, 40, 60, 75, 100, 150, 300, 600),
            R.string.note_shimmer_every, { c: Context, v: Int ->
                if (v == 0) c.getString(R.string.shimmer_asked) else if (v % 10 == 0) c.resources.getQuantityString(R.plurals.seconds, v / 10, v / 10)
                else c.getString(R.string.seconds_tenths, (v / 10).toString() + "." + (v % 10))
            })
        val SHIMMER_MS = Option("shimmer_ms", R.string.set_shimmer_ms, 750, intArrayOf(250, 500, 750, 1000, 1500, 2000),
            label = { c: Context, v: Int -> c.getString(R.string.milliseconds, v) })
        // (Each style has its own usual strength; this makes it fainter or stronger than that.)
        val SHIMMER_STRENGTH = Option("shimmer_strength", R.string.set_shimmer_strength, 2, intArrayOf(0, 1, 2, 3, 4),
            label = oneOf(R.string.strength_faintest, R.string.strength_faint, R.string.strength_medium, R.string.strength_strong, R.string.strength_strongest))
        val SHIMMER_COLOR = Option("shimmer_color", R.string.set_shimmer_color, 0, intArrayOf(0, 1, 2),
            label = oneOf(R.string.color_era, R.string.color_white, R.string.color_gold))
        val SHIMMER_SHAPE = Option("shimmer_shape", R.string.set_shimmer_shape, 0, intArrayOf(0, 1), R.string.note_shimmer_shape,
            oneOf(R.string.shape_outline, R.string.shape_oval))
        val SHAPED_TARGETS = Option("shaped_targets", R.string.set_shaped_targets, 1, intArrayOf(1, 0), R.string.note_shaped_targets, onOff)
        val MARKS_POINTING = Option("marks_pointing", R.string.set_marks_pointing, 0, intArrayOf(0, 1), R.string.note_marks_pointing, onOff)
        val ARROWS = Option("arrows", R.string.set_arrows, 1, intArrayOf(1, 0), R.string.note_arrows, onOff)
        val ARROW_SIZE = Option("arrow_size", R.string.set_arrow_size, 40, intArrayOf(28, 34, 40, 48, 56, 68), label = offset)
        val ARROW_ALPHA = Option("arrow_alpha", R.string.set_arrow_alpha, 25, intArrayOf(5, 7, 10, 14, 18, 25, 35, 50, 70, 100), label = percent)
        val QMARKS = Option("qmarks", R.string.set_qmarks, 1, intArrayOf(1, 0), R.string.note_qmarks, onOff)
        val QMARK_SIZE = Option("qmark_size", R.string.set_qmark_size, 40, intArrayOf(28, 34, 40, 48, 56, 68), label = offset)
        val QMARK_SPEED = Option("qmark_speed", R.string.set_qmark_speed, 1, intArrayOf(0, 1, 2),
            label = oneOf(R.string.speed_slow, R.string.speed_medium, R.string.speed_fast))

        // The games' Special and Bonus Edition content (DD-025): on for every game unless switched off here, and each
        // game may follow that or be set on or off for itself. Read by the engine as the game starts.
        val BONUS_EDITION = Option("bonus_edition", R.string.set_bonus_edition, 1, intArrayOf(1, 0), R.string.note_bonus_edition, onOff)
        val BONUS_EDITION_GAME = Option("bonus_edition_game", R.string.set_bonus_edition_game, 0, intArrayOf(0, 1, 2),
            label = oneOf(R.string.bonus_as_all, R.string.on, R.string.off))
        // The text (DD-033): the original look for every game unless another is chosen here (0 the original look, 1
        // smoothed, 2 native resolution), and each game may follow that or be set for itself (0 as for all games, 1
        // smoothed, 2 the original look, 3 native resolution). Read by the engine as the game starts, and at once
        // while it plays.
        val TEXT_LOOK = Option("smooth_text", R.string.set_text_look, 0, intArrayOf(0, 1, 2), R.string.note_text_look,
            oneOf(R.string.text_original, R.string.text_smoothed, R.string.text_native))
        val TEXT_LOOK_GAME = Option("smooth_text_game", R.string.set_text_look_game, 0, intArrayOf(0, 2, 1, 3),
            label = named(0 to R.string.bonus_as_all, 2 to R.string.text_original, 1 to R.string.text_smoothed, 3 to R.string.text_native))
        // What a game does while the app is in the background: 0 stops entirely (time, scenes and sound), 1 only its
        // sound stops, 2 nothing stops. The same choice in every client, for every game.
        val BACKGROUND = Option("background", R.string.set_background, 0, intArrayOf(0, 1, 2), R.string.note_background,
            oneOf(R.string.background_pause, R.string.background_sound, R.string.background_keep))
        // A game's award pictures (DD-037): off unless chosen for the game; as the original
        // writes them (its own form, which the engine reports: SettingsActivity.AWARD_FORM), PNG, or PNG made larger
        // point for point. Kept in Pictures/Krolmeister/<the game>, where other apps see them.
        val AWARD_PICTURES = Option("award_pictures", R.string.set_award_pictures, 0, intArrayOf(0, 1, 2, 3), R.string.note_award_pictures,
            oneOf(R.string.off, R.string.award_pictures_original, R.string.award_pictures_png, R.string.award_pictures_png_large))
        // Games 1, 2 and V01 (DD-032), each game's own and shown only for those
        // games (see SOUND_LIBRARY): the set-up page's drift (the originals cut each volume to a whole number as the
        // page is left, so one can come back one lower; off unless chosen), and the audio quality (the sound library's
        // own output, 8 bits at 22,050 samples a second, unless the cleaner mix is chosen).
        val SETUP_DRIFT = Option("setup_drift", R.string.set_setup_drift, 0, intArrayOf(0, 1), R.string.note_setup_drift,
            oneOf(R.string.off, R.string.setup_drift_on))
        val AUDIO_QUALITY = Option("audio_quality", R.string.set_audio_quality, 0, intArrayOf(0, 1), R.string.note_audio_quality,
            oneOf(R.string.audio_quality_original, R.string.audio_quality_cleaner))
        /** Options shown only for the games whose sound is mixed through their own sound library (games 1, 2 and
         *  V01). */
        val SOUND_LIBRARY by lazy { setOf(SETUP_DRIFT, AUDIO_QUALITY) }
        /** Options kept for each game on its own, always, whatever [ownSettings] says. */
        val PER_GAME by lazy { setOf(BONUS_EDITION_GAME, TEXT_LOOK_GAME, AWARD_PICTURES, SETUP_DRIFT, AUDIO_QUALITY) }

        // Captions in the modern view (DD-017).
        val CAPTIONS = Option("captions", R.string.set_captions, 1, intArrayOf(1, 0), R.string.note_captions, onOff)
        val CAP_FACE = Option("cap_face", R.string.set_cap_face, 0, intArrayOf(0, 1, 2, 3),
            label = oneOf(R.string.face_plain, R.string.face_serif, R.string.face_condensed, R.string.face_fixed))
        val CAP_STYLE = Option("cap_style", R.string.set_cap_style, 0, intArrayOf(0, 1, 2, 3),
            label = oneOf(R.string.style_regular, R.string.style_bold, R.string.style_italic, R.string.style_bold_italic))
        // (Thousandths of the picture's height. The game's own lettering is about 35.)
        val CAP_SIZE = Option("cap_size", R.string.set_cap_size, 36, intArrayOf(28, 32, 36, 42, 48, 56, 66, 80, 100),
            label = named(28 to R.string.size_smallest, 32 to R.string.size_small, 36 to R.string.size_usual, 42 to R.string.size_medium,
                48 to R.string.size_large, 56 to R.string.size_larger, 66 to R.string.size_very_large, 80 to R.string.size_huge,
                100 to R.string.size_largest))
        // (6, the usual: each line in the palette's color nearest the game's own for it; see CaptionStyle.PALETTE.)
        val CAP_COLOR = Option("cap_color", R.string.set_cap_color, 6, intArrayOf(6, 0, 1, 2, 3, 4, 5),
            label = oneOf(R.string.color_white, R.string.color_warm, R.string.color_yellow, R.string.color_blue, R.string.color_green, R.string.color_black,
                R.string.color_game))
        val CAP_ALPHA = Option("cap_alpha", R.string.set_cap_alpha, 100, intArrayOf(100, 85, 70, 55, 40), label = percent)
        val CAP_OUTLINE = Option("cap_outline", R.string.set_cap_outline, 2, intArrayOf(0, 1, 2, 3, 4),
            label = oneOf(R.string.weight_none, R.string.weight_fine, R.string.weight_medium, R.string.weight_heavy, R.string.weight_heaviest))
        val CAP_OUTLINE_COLOR = Option("cap_outline_color", R.string.set_cap_outline_color, 0, intArrayOf(0, 1, 2),
            label = oneOf(R.string.color_black, R.string.color_white, R.string.color_dark_blue))
        val CAP_SHADOW = Option("cap_shadow", R.string.set_cap_shadow, 0, intArrayOf(0, 1, 2), label = oneOf(R.string.off, R.string.shadow_soft, R.string.shadow_hard))
        val CAP_BAND = Option("cap_band", R.string.set_cap_band, 1, intArrayOf(1, 0), label = onOff)
        val CAP_BAND_COLOR = Option("cap_band_color", R.string.set_cap_band_color, 0, intArrayOf(0, 1), label = oneOf(R.string.band_dark, R.string.band_light))
        val CAP_BAND_ALPHA = Option("cap_band_alpha", R.string.set_cap_band_alpha, 60, intArrayOf(30, 45, 60, 75, 90, 100), label = percent)
        val CAP_BAND_MARGIN = Option("cap_band_margin", R.string.set_cap_band_margin, 1, intArrayOf(0, 1, 2),
            label = oneOf(R.string.margin_narrow, R.string.margin_medium, R.string.margin_wide))
        val CAP_BAND_CORNERS = Option("cap_band_radius", R.string.set_cap_band_corners, 0, intArrayOf(0, 1, 2, 3),
            label = oneOf(R.string.corners_square, R.string.corners_slight, R.string.corners_rounded, R.string.corners_very))
        val CAP_PLACE = Option("cap_place", R.string.set_cap_place, 0, intArrayOf(0, 1), label = oneOf(R.string.place_bottom, R.string.place_top))
        val CAP_WIDTH = Option("cap_width", R.string.set_cap_width, 90, intArrayOf(60, 75, 90, 100), label = percent)

        val GAME_OPTIONS by lazy { VOLUMES + CAPTIONS }

        val CAPTION_OPTIONS = listOf(CAP_FACE, CAP_STYLE, CAP_SIZE, CAP_COLOR, CAP_ALPHA, CAP_OUTLINE, CAP_OUTLINE_COLOR, CAP_SHADOW,
            CAP_BAND, CAP_BAND_COLOR, CAP_BAND_ALPHA, CAP_BAND_MARGIN, CAP_BAND_CORNERS, CAP_PLACE, CAP_WIDTH)

        /** Ready-made sets of caption settings: 0 the usual values, 1 large, 2 high contrast. */
        val CAPTION_SETS: List<Map<Option, Int>> = listOf(
            emptyMap(),
            mapOf(CAP_SIZE to 56, CAP_STYLE to 1, CAP_OUTLINE to 3, CAP_BAND_ALPHA to 75),
            mapOf(CAP_SIZE to 56, CAP_STYLE to 1, CAP_COLOR to 2, CAP_OUTLINE to 4, CAP_BAND_ALPHA to 100),
        )

        // Which view each group of settings belongs to: both (and shown whichever is in use), the modern one, or
        // the classic one. The settings screen shows a view's own groups and those of both.
        const val FOR_BOTH = 0
        const val FOR_MODERN = 1
        const val FOR_CLASSIC = 2
        val belongs: Map<Int, Int> by lazy {
            mapOf(R.string.settings_which_view to FOR_BOTH, R.string.settings_game to FOR_MODERN, R.string.settings_view to FOR_MODERN,
                R.string.settings_captions to FOR_MODERN, R.string.settings_marks to FOR_MODERN, R.string.settings_shortcuts to FOR_MODERN,
                R.string.settings_pointer to FOR_BOTH, R.string.settings_pad to FOR_BOTH, R.string.settings_typing to FOR_BOTH,
                R.string.settings_floating to FOR_CLASSIC, R.string.settings_shown to FOR_CLASSIC, R.string.settings_classic_place to FOR_CLASSIC,
                R.string.settings_bonus to FOR_BOTH, R.string.settings_text to FOR_BOTH, R.string.settings_this_game to FOR_BOTH, R.string.settings_background to FOR_BOTH)
        }

        /** Every setting, in the order the settings screen lists them, under its heading. A heading with no settings
         *  has a note of its own. */
        val options: List<Pair<Int, List<Option>>> = listOf(
            R.string.settings_which_view to listOf(MODERN_ON, VIEW),
            R.string.settings_game to GAME_OPTIONS,
            R.string.settings_view to listOf(MODERN_WHERE, MODERN_SIZE, MODERN_LEAST, MODERN_MOST, MODERN_SECONDS, MARGIN_TEXTURE, REPLY_HEIGHT,
                MODERN_PAD, MODERN_POINTER, LESS_MOVEMENT),
            R.string.settings_captions to CAPTION_OPTIONS,
            R.string.settings_marks to listOf(SHIMMER, SHIMMER_STYLE, SHIMMER_EVERY, SHIMMER_MS, SHIMMER_STRENGTH, SHIMMER_COLOR, SHIMMER_SHAPE, SHAPED_TARGETS, ARROWS, ARROW_SIZE, ARROW_ALPHA,
                QMARKS, QMARK_SIZE, QMARK_SPEED, MARKS_POINTING),
            R.string.settings_shortcuts to emptyList(),
            R.string.settings_pointer to listOf(POINTER_SECONDS),
            R.string.settings_pad to listOf(PAD_MODE, TRACKPAD_SPEED, STICK_SPEED, PAD_SIDE),
            R.string.settings_floating to listOf(FLOAT_LEAST, FLOAT_MOST, FLOAT_SECONDS),
            R.string.settings_shown to listOf(SHOW_PAD, SHOW_DPAD, SHOW_KEYBOARD),
            R.string.settings_typing to listOf(KEYBOARD),
            R.string.settings_classic_place to listOf(CLASSIC_OFFSET_X, CLASSIC_OFFSET_Y),
            R.string.settings_bonus to listOf(BONUS_EDITION, BONUS_EDITION_GAME),
            R.string.settings_text to listOf(TEXT_LOOK, TEXT_LOOK_GAME),
            // (This game's own settings, shown only when the screen is opened from a game.)
            R.string.settings_this_game to listOf(AWARD_PICTURES, SETUP_DRIFT, AUDIO_QUALITY),
            R.string.settings_background to listOf(BACKGROUND),
        )
    }
}
