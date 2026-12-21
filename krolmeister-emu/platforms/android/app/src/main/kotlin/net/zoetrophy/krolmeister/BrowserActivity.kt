// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.app.Activity
import android.app.AlertDialog
import android.graphics.Bitmap
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.widget.ArrayAdapter
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.TextView
import java.util.concurrent.Executors

/**
 * Debug browser for a game package: lists its archives, sounds and videos and
 * shows or plays what the engine core decodes.
 */
class BrowserActivity : Activity() {
    /** One level of the browser: a title and rows, each with an action when tapped. */
    private class Screen(val title: String, val rows: List<String>, val onTap: (Int) -> Unit)

    private var handle = 0L
    private val stack = ArrayDeque<Screen>()
    private val worker = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())
    private lateinit var titleView: TextView
    private lateinit var adapter: ArrayAdapter<String>
    private var track: AudioTrack? = null
    private var playingVideo = 0L

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val pad = (12 * resources.displayMetrics.density).toInt()
        titleView = TextView(this).apply {
            textSize = 18f
            setPadding(pad, pad, pad, pad)
        }
        adapter = ArrayAdapter(this, android.R.layout.simple_list_item_1, mutableListOf<String>())
        val list = ListView(this).apply { this.adapter = this@BrowserActivity.adapter }
        list.setOnItemClickListener { _, _, position, _ -> stack.lastOrNull()?.onTap?.invoke(position) }
        setContentView(LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            addView(titleView)
            addView(list, LinearLayout.LayoutParams(MATCH_PARENT, 0, 1f))
        })
        keepClearOfSystemBars()

        try {
            val uri = intent.data ?: throw RuntimeException(getString(R.string.cannot_open_file))
            val descriptor = contentResolver.openFileDescriptor(uri, "r")
                ?: throw RuntimeException(getString(R.string.cannot_open_file))
            handle = NativeEngine.openPackage(descriptor.detachFd())
            showRoot()
        } catch (e: Exception) {
            fail(e) { finish() }
        }
    }

    override fun onDestroy() {
        super.onDestroy()
        stopSound()
        worker.shutdown()
        val toClose = handle
        handle = 0
        // Close after any decode still running on the worker has finished.
        Thread {
            worker.awaitTermination(30, java.util.concurrent.TimeUnit.SECONDS)
            if (playingVideo != 0L) NativeEngine.closeVideo(playingVideo)
            if (toClose != 0L) NativeEngine.closePackage(toClose)
        }.start()
    }

    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        if (stack.size > 1) {
            stack.removeLast()
            render()
        } else {
            @Suppress("DEPRECATION")
            super.onBackPressed()
        }
    }

    // ── screens ──────────────────────────────────────────────────────────

    private fun push(screen: Screen) {
        stack.addLast(screen)
        render()
    }

    private fun render() {
        val screen = stack.last()
        titleView.text = screen.title
        adapter.clear()
        adapter.addAll(screen.rows)
    }

    private fun showRoot() {
        val info = NativeEngine.gameInfo(handle)
        val archives = NativeEngine.listFolder(handle, "ciftree").filter { it.endsWith(".dat", true) || it.endsWith(".cal", true) }
        val sounds = NativeEngine.listFolder(handle, "sound").toList()
        val videos = NativeEngine.listFolder(handle, "video").toList()
        push(Screen(
            getString(R.string.browser_title, info[1], info[3]),
            listOf(
                getString(R.string.browser_archives, archives.size),
                getString(R.string.browser_sounds, sounds.size),
                getString(R.string.browser_videos, videos.size),
            ),
        ) { row ->
            when (row) {
                0 -> push(Screen(getString(R.string.browser_archives, archives.size), archives.map { it.substringAfterLast('/') }) { showArchive(archives[it]) })
                1 -> push(Screen(getString(R.string.browser_sounds, sounds.size), sounds.map { it.substringAfterLast('/') }) { playSound(sounds[it]) })
                2 -> push(Screen(getString(R.string.browser_videos, videos.size), videos.map { it.substringAfterLast('/') }) { playVideo(videos[it]) })
            }
        })
    }

    private fun showArchive(path: String) = background({ NativeEngine.listTree(handle, path) }) { rows ->
        val fields = rows.map { it.split('\t') }
        val labels = fields.map { f ->
            when (f[1]) {
                "image" -> if (f[2] != "0") "${f[0]}   image ${f[2]}×${f[3]}" else "${f[0]}   image"
                else -> "${f[0]}   ${f[1]}"
            }
        }
        push(Screen("${path.substringAfterLast('/')} (${rows.size})", labels) { index ->
            when (fields[index][1]) {
                "image" -> showImage(path, index, fields[index][0])
                "empty", "marker" -> {}
                else -> background({ NativeEngine.describeTreeEntry(handle, path, index) }) { text ->
                    AlertDialog.Builder(this).setMessage(text).setPositiveButton(android.R.string.ok, null).show()
                }
            }
        })
    }

    // ── viewers ──────────────────────────────────────────────────────────

    private fun showImage(path: String, index: Int, name: String) {
        val size = IntArray(2)
        background({ NativeEngine.decodeTreeImage(handle, path, index, size) }) { pixels ->
            val bitmap = Bitmap.createBitmap(pixels, size[0], size[1], Bitmap.Config.ARGB_8888)
            val view = ImageView(this).apply {
                setImageBitmap(bitmap)
                adjustViewBounds = true
                // A checker-free mid gray shows both light and dark transparent art.
                setBackgroundColor(0xFF808080.toInt())
            }
            AlertDialog.Builder(this)
                .setTitle("$name  ${size[0]}×${size[1]}")
                .setView(view)
                .setPositiveButton(android.R.string.ok, null)
                .show()
        }
    }

    private fun playSound(path: String) {
        if (!path.endsWith(".his", true)) {
            message(getString(R.string.unsupported_file, path.substringAfterLast('/')))
            return
        }
        val format = IntArray(2)
        background({ NativeEngine.decodeSound(handle, path, format) }) { samples ->
            stopSound()
            if (samples.isEmpty()) return@background
            val channelMask = if (format[1] == 2) AudioFormat.CHANNEL_OUT_STEREO else AudioFormat.CHANNEL_OUT_MONO
            val player = AudioTrack.Builder()
                .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).build())
                .setAudioFormat(
                    AudioFormat.Builder()
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                        .setSampleRate(format[0])
                        .setChannelMask(channelMask)
                        .build()
                )
                .setTransferMode(AudioTrack.MODE_STATIC)
                .setBufferSizeInBytes(samples.size * 2)
                .build()
            player.write(samples, 0, samples.size)
            player.play()
            track = player
            val seconds = samples.size / format[1].coerceAtLeast(1) / format[0].coerceAtLeast(1).toFloat()
            titleView.text = getString(R.string.playing_sound, path.substringAfterLast('/'), format[0], format[1], seconds)
        }
    }

    private fun stopSound() {
        track?.let {
            try {
                it.stop()
            } catch (_: IllegalStateException) {
            }
            it.release()
        }
        track = null
    }

    private fun playVideo(path: String) {
        val info = IntArray(4)
        background({ NativeEngine.openVideo(handle, path, info) }) { video ->
            playingVideo = video
            val bitmap = Bitmap.createBitmap(info[0], info[1], Bitmap.Config.ARGB_8888)
            val view = ImageView(this).apply {
                setImageBitmap(bitmap)
                adjustViewBounds = true
            }
            var open = true
            val dialog = AlertDialog.Builder(this)
                .setTitle("${path.substringAfterLast('/')}  ${info[0]}×${info[1]}, ${info[2]} frames")
                .setView(view)
                .setPositiveButton(android.R.string.ok, null)
                .setOnDismissListener {
                    open = false
                    worker.execute {
                        NativeEngine.closeVideo(video)
                        if (playingVideo == video) playingVideo = 0
                    }
                }
                .create()
            dialog.show()
            val frameTime = info[3].coerceAtLeast(15).toLong()
            fun step(frame: Int) {
                if (!open || info[2] == 0) return
                worker.execute {
                    if (!open) return@execute
                    val pixels = try {
                        NativeEngine.videoFrame(video, frame)
                    } catch (e: Exception) {
                        main.post { fail(e) {} }
                        return@execute
                    }
                    main.post {
                        if (!open) return@post
                        bitmap.setPixels(pixels, 0, info[0], 0, 0, info[0], info[1])
                        view.invalidate()
                        main.postDelayed({ step((frame + 1) % info[2]) }, frameTime)
                    }
                }
            }
            step(0)
        }
    }

    // ── helpers ──────────────────────────────────────────────────────────

    /** Runs [work] off the main thread, then [done] on it; engine errors are shown in a dialog. */
    private fun <T> background(work: () -> T, done: (T) -> Unit) {
        worker.execute {
            try {
                val result = work()
                main.post { if (!isDestroyed) done(result) }
            } catch (e: Exception) {
                main.post { if (!isDestroyed) fail(e) {} }
            }
        }
    }

    private fun message(text: String) {
        AlertDialog.Builder(this).setMessage(text).setPositiveButton(android.R.string.ok, null).show()
    }

    private fun fail(e: Exception, after: () -> Unit) {
        AlertDialog.Builder(this)
            .setTitle(R.string.engine_error)
            .setMessage(e.message ?: e.toString())
            .setPositiveButton(android.R.string.ok) { _, _ -> after() }
            .setOnCancelListener { after() }
            .show()
    }
}
