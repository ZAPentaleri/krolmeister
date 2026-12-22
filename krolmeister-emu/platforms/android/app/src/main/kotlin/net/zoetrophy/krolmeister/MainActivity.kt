// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.view.Gravity
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.TextView

/**
 * The game library: packages the player has added.
 *
 * Packages are opened in place (DD-009). The library stores each package's
 * location and title; if a package can no longer be opened it is shown as
 * missing and can be located again or removed.
 */
class MainActivity : Activity() {
    private data class Entry(val uri: Uri, val title: String, val available: Boolean, val canonical: String = "",
                             val icon: android.graphics.Bitmap? = null)

    private val entries = mutableListOf<Entry>()
    private lateinit var adapter: android.widget.BaseAdapter
    private lateinit var emptyText: TextView
    private var viewSwitch: android.widget.Switch? = null
    // Shows or hides the view switch the moment the modern view is turned on or off in the settings. (Kept here: the
    // settings store holds its listeners only weakly.)
    private val settingsListener = android.content.SharedPreferences.OnSharedPreferenceChangeListener { _, key ->
        if (key == Prefs.MODERN_ON.key || key == Prefs.VIEW.key) runOnUiThread { showViewSwitch() }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (openOwnGame()) return
        val pad = (16 * resources.displayMetrics.density).toInt()
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad, pad, pad)
        }
        root.addView(TextView(this).apply {
            text = getString(R.string.app_name)
            textSize = 24f
        })
        emptyText = TextView(this).apply {
            text = getString(R.string.library_empty)
            setPadding(0, pad, 0, pad)
            visibility = if (prefs().all.isEmpty()) TextView.VISIBLE else TextView.GONE  // (until the list is made)
        }
        root.addView(emptyText)
        // A row is the game's number in a column of one width for the whole list, then its title, so that every
        // title begins at the same place whether or not its game has a number. A game whose package has an icon (a NEO
        // game) shows the icon in that column in place of a number.
        adapter = object : android.widget.BaseAdapter() {
            override fun getCount() = entries.size
            override fun getItem(position: Int) = entries[position]
            override fun getItemId(position: Int) = position.toLong()
            override fun getView(position: Int, convertView: android.view.View?, parent: android.view.ViewGroup): android.view.View {
                val row = (convertView as? LinearLayout) ?: LinearLayout(this@MainActivity).apply {
                    orientation = LinearLayout.HORIZONTAL
                    // (The title is the system's own list row, so the list looks as the system's lists do; the number
                    // is made to match it and takes over the space the row leaves at its start.)
                    val title = layoutInflater.inflate(android.R.layout.simple_list_item_1, this, false) as TextView
                    val number = TextView(this@MainActivity).apply {
                        setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, title.textSize)
                        setTextColor(title.textColors)
                        typeface = title.typeface
                        fontFeatureSettings = "tnum"  // figures of one width, so numbers line up
                        gravity = Gravity.CENTER_VERTICAL
                        setPadding(title.paddingLeft, 0, 0, 0)
                        // Wide enough for the widest number there can be, and a gap before the title.
                        val widest = listOf("#00R", "D.00", "V.00").maxOf { paint.measureText(it) }
                        width = (title.paddingLeft + widest + 12 * resources.displayMetrics.density).toInt()
                    }
                    title.setPadding(0, title.paddingTop, title.paddingRight, title.paddingBottom)
                    addView(number, LinearLayout.LayoutParams(WRAP_CONTENT, MATCH_PARENT))
                    addView(title, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
                }
                val entry = entries[position]
                val number = row.getChildAt(0) as TextView
                number.text = if (entry.icon != null) "" else shownNumber(entry.canonical)
                number.setCompoundDrawablesRelative(entry.icon?.let { iconDrawable(it, number.textSize) }, null, null, null)
                (row.getChildAt(1) as TextView).text =
                    if (entry.available) entry.title else getString(R.string.package_missing, entry.title)
                return row
            }
        }
        val list = ListView(this).apply { this.adapter = this@MainActivity.adapter }
        list.setOnItemClickListener { _, _, position, _ -> open(entries[position]) }
        list.setOnItemLongClickListener { _, _, position, _ -> gameActions(entries[position]); true }
        root.addView(list, LinearLayout.LayoutParams(MATCH_PARENT, 0, 1f))
        // Which view games open in: a switch, on for the modern view. (It can also be changed in the settings and
        // while playing.) The NEO flavor has the classic view alone, and no switch.
        if (BuildConfig.KROL_EMULATION) root.addView(android.widget.Switch(this).apply {
            text = getString(R.string.tab_modern)
            textSize = 16f
            switchPadding = pad
            isChecked = Prefs(context).modernView
            // (Hidden from the start until the modern view is turned on; and its state is never restored by the
            // system, which would write a stale view back to the settings.)
            visibility = if (Prefs(context).modernAllowed) android.view.View.VISIBLE else android.view.View.GONE
            isSaveEnabled = false
            setOnCheckedChangeListener { _, on -> Prefs(context).set(Prefs.VIEW, if (on) 0 else 1) }
            viewSwitch = this
        }, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT).apply {
            gravity = Gravity.END
            bottomMargin = pad / 2
        })
        root.addView(Button(this).apply {
            text = getString(R.string.settings)
            setOnClickListener { startActivity(Intent(context, SettingsActivity::class.java)) }
        }, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT).apply { gravity = Gravity.END })
        root.addView(Button(this).apply {
            text = getString(R.string.add_package)
            setOnClickListener { pickPackage() }
        }, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT).apply { gravity = Gravity.END })
        // The app's version (DD-018) in small text at the very bottom, as every client shows it.
        root.addView(TextView(this).apply {
            text = "Krolmeister " + packageManager.getPackageInfo(packageName, 0).versionName
            textSize = 11f
            alpha = 0.6f
        }, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT).apply { gravity = Gravity.CENTER_HORIZONTAL })
        setContentView(root)
        keepClearOfSystemBars()
        getSharedPreferences("controls", MODE_PRIVATE).registerOnSharedPreferenceChangeListener(settingsListener)

        // Testing aid: `am start -d <package uri>` adds a package to the library (without playing it).
        intent?.data?.let { addPackages(listOf(it), persist = false) }
        // Testing aid, debug build only: `am start --ei watch_seconds N [--ei watch_seed S] [--ei watch_tries T]`
        // has the automatic player play a game from the library on screen (see GameActivity).
        val debuggable = (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0
        if (debuggable && (intent?.getIntExtra(GameActivity.WATCH_SECONDS, 0) ?: 0) > 0) {
            // (`--es watch_game TEXT` picks the game whose package's name has TEXT in it.)
            val wanted = intent?.getStringExtra("watch_game") ?: ""
            val first = prefs().all.keys.sorted().filter { it.contains(wanted) }.map { Uri.parse(it) }.firstOrNull { isAvailable(it) }
            if (first != null) {
                startActivity(Intent(this, GameActivity::class.java).setData(first).putExtras(intent))
                intent.removeExtra(GameActivity.WATCH_SECONDS)
            }
        }
        // Testing aid, debug build only: `am start --ei debug_scene N --es debug_game TEXT` opens the game from the
        // library whose package's name has TEXT in it, straight at that scene (for looking at a scene on screen).
        if (debuggable && (intent?.getIntExtra("debug_scene", -1) ?: -1) >= 0) {
            val wanted = intent?.getStringExtra("debug_game") ?: ""
            val first = prefs().all.keys.sorted().filter { it.contains(wanted) }.map { Uri.parse(it) }.firstOrNull { isAvailable(it) }
            if (first != null) {
                startActivity(Intent(this, GameActivity::class.java).setData(first).putExtras(intent))
                intent.removeExtra("debug_scene")
            }
        }
    }

    override fun onResume() {
        super.onResume()
        reload()
        // (The view may have been changed in the settings or in a game.)
        showViewSwitch()
    }

    override fun onDestroy() {
        getSharedPreferences("controls", MODE_PRIVATE).unregisterOnSharedPreferenceChangeListener(settingsListener)
        super.onDestroy()
    }

    /** The view switch shows only once the modern view is turned on in the settings, and then shows the view chosen. */
    private fun showViewSwitch() {
        val switch = viewSwitch ?: return
        val prefs = Prefs(this)
        if (switch.isChecked != prefs.modernView) switch.isChecked = prefs.modernView
        switch.visibility = if (prefs.modernAllowed) android.view.View.VISIBLE else android.view.View.GONE
    }

    private fun prefs() = getSharedPreferences("library", MODE_PRIVATE)

    /**
     * A game's own app (made by neo_export.py) carries its game among its assets as neo-game.krolpkg: it is copied
     * into the app's own storage (again whenever the app was updated since) and played at once, with no library;
     * leaving the game leaves the app. Gives whether this is such an app.
     */
    private fun openOwnGame(): Boolean {
        val name = "neo-game.krolpkg"
        if (assets.list("")?.contains(name) != true) return false
        val file = java.io.File(java.io.File(filesDir, "game").apply { mkdirs() }, name)
        val updated = packageManager.getPackageInfo(packageName, 0).lastUpdateTime
        if (!file.isFile || file.lastModified() < updated) {
            val part = java.io.File(file.path + ".new")
            assets.open(name).use { input -> part.outputStream().use { input.copyTo(it) } }
            part.setLastModified(System.currentTimeMillis())
            part.renameTo(file)  // (over the old copy: one step on the device's file system)
        }
        val uri = Uri.fromFile(file)
        prefs().edit().putString(uri.toString(), getString(R.string.app_name)).apply()
        startActivity(Intent(this, GameActivity::class.java).setData(uri))
        finish()
        return true
    }

    private var listing = 0  // the latest making of the list; an earlier one that ends after it is not shown

    /**
     * Makes the list afresh. Each package is opened to read its number, which takes a while for a long library on a
     * busy device: it is done on a thread of its own, and the list is shown once it is made, so the screen's thread
     * never waits for it.
     */
    private fun reload() {
        val library = prefs().all.map { (key, value) -> key to (value as? String ?: key) }
        val made = ++listing
        Thread {
            val found = library.map { (key, title) ->
                val uri = Uri.parse(key)
                val (canonical, icon) = numberAndIcon(uri)
                Entry(uri, title, isAvailable(uri), canonical, icon)
            }
            runOnUiThread {
                if (made != listing || isDestroyed) return@runOnUiThread
                entries.clear()
                entries += found
                // Titles with no canonical number (packages that lack one) come first, by name;
                // the rest follow in the order of their numbers: the main series, then "D", then "V".
                entries.sortWith(compareBy<Entry>({ it.canonical.isNotEmpty() }, { it.canonical }, { it.title.lowercase() }))
                adapter.notifyDataSetChanged()
                emptyText.visibility = if (entries.isEmpty()) TextView.VISIBLE else TextView.GONE
            }
        }.start()
    }

    /**
     * A canonical number as the list shows it: a game of the main series has "#" before its figures, any other has
     * its letter and a period, and figures lose the zeros they begin with ("11" is "#11", "01" is "#1", "D01"
     * is "D.1", "V01" is "V.1"). The zeros are in the number so that numbers sort as text; they are not for reading.
     */
    private fun shownNumber(canonical: String): String {
        val letters = canonical.takeWhile { !it.isDigit() }
        val figures = canonical.drop(letters.length).takeWhile { it.isDigit() }
        if (figures.isEmpty()) return canonical
        val rest = canonical.drop(letters.length + figures.length)
        return (if (letters.isEmpty()) "#" else "$letters.") + (figures.trimStart('0').ifEmpty { "0" }) + rest
    }

    /**
     * The canonical number the package at [uri] gives its game ("" if it gives none or cannot be read) and the icon it
     * names (a NEO game's; null if none). Asked of the package each time the list is made, since a package may be
     * replaced by a newer one of the same name.
     */
    private fun numberAndIcon(uri: Uri): Pair<String, android.graphics.Bitmap?> = try {
        val descriptor = contentResolver.openFileDescriptor(uri, "r")
        if (descriptor == null) "" to null else {
            val handle = NativeEngine.openPackage(descriptor.detachFd())
            try {
                val size = IntArray(2)
                val icon = NativeEngine.packageIcon(handle, size)?.let {
                    android.graphics.Bitmap.createBitmap(it, size[0], size[1], android.graphics.Bitmap.Config.ARGB_8888)
                }
                (NativeEngine.gameInfo(handle).getOrNull(4) ?: "") to icon
            } finally {
                NativeEngine.closePackage(handle)
            }
        }
    } catch (e: Exception) {
        "" to null
    }

    /** A game's icon as the list shows it: a square half again as tall as the row's text. */
    private fun iconDrawable(icon: android.graphics.Bitmap, textSize: Float): android.graphics.drawable.Drawable {
        val side = (textSize * 1.5f).toInt().coerceAtLeast(1)
        return android.graphics.drawable.BitmapDrawable(resources, icon).apply {
            setFilterBitmap(true)
            setBounds(0, 0, side, side)
        }
    }

    private fun isAvailable(uri: Uri): Boolean = try {
        contentResolver.openFileDescriptor(uri, "r")?.use { true } ?: false
    } catch (e: Exception) {
        false
    }

    /** Asks for one or more package files at once. */
    private fun pickPackage() {
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        }, REQUEST_PICK)
    }

    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != REQUEST_PICK || resultCode != RESULT_OK || data == null) return
        // (Several files come as a list of clips; one may come as the result's own location instead.)
        val picked = mutableListOf<Uri>()
        data.clipData?.let { clips -> for (i in 0 until clips.itemCount) clips.getItemAt(i).uri?.let { picked += it } }
        data.data?.let { if (it !in picked) picked += it }
        if (picked.isNotEmpty()) addPackages(picked, persist = true)
    }

    /** The name of the file at [uri], as the device's files app gives it, for telling the player about it. */
    private fun fileName(uri: Uri): String = try {
        contentResolver.query(uri, arrayOf(android.provider.OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
            if (it.moveToFirst()) it.getString(0) else null
        }
    } catch (e: Exception) {
        null
    } ?: uri.lastPathSegment ?: uri.toString()

    /**
     * Checks that each of [uris] is a readable package and records it in the library; nothing is played. A package
     * already in the library is left as it is. Packages are read on a thread of their own; then the list is made
     * afresh and the player is told what was added, what was there already and what could not be added, and why.
     */
    private fun addPackages(uris: List<Uri>, persist: Boolean) {
        val known = prefs().all.keys.toSet()
        Thread {
            val added = mutableListOf<Pair<Uri, String>>()
            val already = mutableListOf<String>()
            val failed = mutableListOf<Pair<String, String>>()
            for (uri in uris.distinct()) {
                try {
                    if (persist) contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION)
                    if (uri.toString() in known && isAvailable(uri)) {
                        already += (prefs().getString(uri.toString(), null) ?: fileName(uri))
                        continue
                    }
                    val descriptor = contentResolver.openFileDescriptor(uri, "r")
                        ?: throw RuntimeException(getString(R.string.cannot_open_file))
                    val handle = NativeEngine.openPackage(descriptor.detachFd())
                    val title = try {
                        NativeEngine.gameInfo(handle)[1]
                    } finally {
                        NativeEngine.closePackage(handle)
                    }
                    added += uri to title
                } catch (e: Exception) {
                    failed += fileName(uri) to (e.message ?: e.toString())
                }
            }
            runOnUiThread {
                if (isDestroyed) return@runOnUiThread
                if (added.isNotEmpty()) {
                    val edit = prefs().edit()
                    for ((uri, title) in added) edit.putString(uri.toString(), title)
                    edit.apply()
                    reload()
                }
                tellAdded(added.map { it.second }, already, failed)
            }
        }.start()
    }

    /** Tells the player what adding packages did: a short note for one game added, else a list. */
    private fun tellAdded(added: List<String>, already: List<String>, failed: List<Pair<String, String>>) {
        if (added.size == 1 && already.isEmpty() && failed.isEmpty()) {
            android.widget.Toast.makeText(this, getString(R.string.added_one, added[0]), android.widget.Toast.LENGTH_LONG).show()
            return
        }
        if (added.isEmpty() && already.isEmpty() && failed.size == 1) {
            AlertDialog.Builder(this)
                .setTitle(R.string.cannot_add_package)
                .setMessage(getString(R.string.add_failed_one, failed[0].first, failed[0].second))
                .setPositiveButton(android.R.string.ok, null)
                .show()
            return
        }
        val lines = added.map { getString(R.string.add_summary_added, it) } +
            already.map { getString(R.string.add_summary_already, it) } +
            failed.map { getString(R.string.add_summary_failed, it.first, it.second) }
        val message = lines.joinToString("\n") + (if (added.isNotEmpty()) "\n\n" + getString(R.string.add_summary_play) else "")
        AlertDialog.Builder(this)
            .setTitle(R.string.add_summary_title)
            .setMessage(message)
            .setPositiveButton(android.R.string.ok, null)
            .show()
    }

    private fun open(entry: Entry) {
        if (!entry.available) {
            AlertDialog.Builder(this)
                .setTitle(entry.title)
                .setMessage(R.string.package_missing_help)
                .setPositiveButton(R.string.locate_again) { _, _ ->
                    prefs().edit().remove(entry.uri.toString()).apply()
                    pickPackage()
                }
                .setNegativeButton(android.R.string.cancel, null)
                .show()
            return
        }
        AlertDialog.Builder(this)
            .setTitle(entry.title)
            .setMessage(R.string.play_help)
            // The game opens at its own menu, which offers New Game and, if there is a saved game, Continue Game.
            .setPositiveButton(R.string.play) { _, _ ->
                // (A test aid of the debug build: what was given with `am start` goes on to the game's screen.)
                val debuggable = (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0
                startActivity(Intent(this, GameActivity::class.java).setData(entry.uri).also { game ->
                    if (debuggable) intent?.extras?.let { game.putExtras(it) }
                })
            }
            // (The package browser reads the original games' files: not in the NEO flavor.)
            .apply {
                if (BuildConfig.KROL_EMULATION) setNeutralButton(R.string.browse_files) { _, _ ->
                    startActivity(Intent(this@MainActivity, BrowserActivity::class.java).setData(entry.uri))
                }
            }
            .setNegativeButton(android.R.string.cancel, null)
            .show()
    }

    /** A long press on a game (DD-035): clear its saved state, or remove it from the library. */
    private fun gameActions(entry: Entry) {
        AlertDialog.Builder(this)
            .setTitle(entry.title)
            .setItems(arrayOf(getString(R.string.clear_saved_state), getString(R.string.remove_from_library))) { _, which ->
                if (which == 0) confirmClear(entry) else confirmRemove(entry)
            }
            .setNegativeButton(android.R.string.cancel, null)
            .show()
    }

    /**
     * What takes the game back to where it was last left (DD-035), as kind and name: the chunk engines' kept progress
     * (Saves), else what LuaGame::keptState finds in its folder of saves; with [remove], it is removed too.
     */
    private fun keptState(entry: Entry, remove: Boolean): Array<String> {
        if (Saves.exists(this, entry.uri)) {
            if (remove) Saves.clearKept(this, entry.uri)
            return arrayOf("progress", "")
        }
        val descriptor = contentResolver.openFileDescriptor(entry.uri, "r") ?: return arrayOf("", "")
        val handle = NativeEngine.openPackage(descriptor.detachFd())
        try {
            return NativeEngine.keptState(handle, Saves.folder(this, entry.uri).path, remove)
        } finally {
            NativeEngine.closePackage(handle)
        }
    }

    /**
     * Asks, naming the game and exactly what goes, before it is removed; the rest of its saves stay. A save of it still
     * being written is waited for first, so it cannot be written again after the clearing.
     */
    private fun confirmClear(entry: Entry) {
        Saves.whenWritten(entry.uri) {
            val kept = try { keptState(entry, false) } catch (e: Exception) { arrayOf("", "") }
            val message = when (kept.getOrElse(0) { "" }) {
                "progress" -> getString(R.string.clear_saved_state_progress)
                else -> null
            }
            if (message == null) {
                AlertDialog.Builder(this)
                    .setTitle(entry.title)
                    .setMessage(getString(R.string.clear_saved_state_none, entry.title))
                    .setPositiveButton(android.R.string.ok, null)
                    .show()
                return@whenWritten
            }
            AlertDialog.Builder(this)
                .setTitle(getString(R.string.clear_saved_state_title, entry.title))
                .setMessage(message)
                .setPositiveButton(R.string.clear) { _, _ ->
                    Saves.whenWritten(entry.uri) {
                        try { keptState(entry, true) } catch (e: Exception) { }
                        android.widget.Toast.makeText(this, getString(R.string.clear_saved_state_done, entry.title),
                            android.widget.Toast.LENGTH_SHORT).show()
                    }
                }
                .setNegativeButton(android.R.string.cancel, null)
                .show()
        }
    }

    private fun confirmRemove(entry: Entry) {
        AlertDialog.Builder(this)
            .setTitle(entry.title)
            .setMessage(R.string.remove_package_help)
            .setPositiveButton(R.string.remove) { _, _ ->
                prefs().edit().remove(entry.uri.toString()).apply()
                reload()
            }
            .setNegativeButton(android.R.string.cancel, null)
            .show()
    }

    private companion object {
        const val REQUEST_PICK = 1
    }
}
