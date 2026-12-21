// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.content.Context
import android.net.Uri
import java.io.File
import java.security.MessageDigest

/**
 * Where each game's progress is kept: one file per package, in the app's own
 * storage, named after the package's location.
 */
object Saves {
    private fun file(context: Context, uri: Uri): File {
        val digest = MessageDigest.getInstance("SHA-1").digest(uri.toString().toByteArray())
        val name = digest.joinToString("") { "%02x".format(it) }
        return File(File(context.filesDir, "saves").apply { mkdirs() }, "$name.krolsave")
    }

    /** The folder for the games the player saves by name on a game's own Load & Save screen. */
    fun folder(context: Context, uri: Uri): File = File(file(context, uri).path.removeSuffix(".krolsave") + ".named").apply { mkdirs() }

    fun exists(context: Context, uri: Uri): Boolean = file(context, uri).isFile

    /**
     * Removes the progress kept as the game last left the screen (the file the game is restored from when it is
     * opened), and a half-written one beside it. The saves made by name, in [folder], are left as they are.
     * Gives whether there was any to remove.
     */
    fun clearKept(context: Context, uri: Uri): Boolean {
        val target = file(context, uri)
        val had = target.isFile
        File(target.path + ".new").delete()
        target.delete()
        return had
    }

    fun read(context: Context, uri: Uri): ByteArray? = try {
        file(context, uri).readBytes()
    } catch (e: Exception) {
        null
    }

    // Saves asked for and not yet written, by the game's address, and what waits for them (see [whenWritten]). A save
    // is made on the game's own thread, at the end of the frame it is running when the app leaves the screen.
    private val writing = HashMap<String, Int>()
    private val afterWriting = HashMap<String, MutableList<Runnable>>()
    private val main = android.os.Handler(android.os.Looper.getMainLooper())

    /** A save of this game has been asked for: [written] follows when it is on disk (or could not be made). */
    @Synchronized
    fun writing(uri: Uri) {
        writing[uri.toString()] = (writing[uri.toString()] ?: 0) + 1
    }

    fun written(uri: Uri) {
        val waiting = synchronized(this) {
            val left = (writing[uri.toString()] ?: 1) - 1
            if (left > 0) {
                writing[uri.toString()] = left
                null
            } else {
                writing.remove(uri.toString())
                afterWriting.remove(uri.toString())
            }
        }
        waiting?.forEach { main.post(it) }
    }

    /**
     * Runs [then] on the screen's thread once no save of this game is still to be written: at once if none is
     * (a game opened again just after it was left, or its screen built afresh, starts from what was saved as it left).
     */
    fun whenWritten(uri: Uri, then: Runnable) {
        synchronized(this) {
            if ((writing[uri.toString()] ?: 0) > 0) {
                afterWriting.getOrPut(uri.toString()) { ArrayList() }.add(then)
                return
            }
        }
        then.run()
    }

    /** Writes to a temporary file first, so a failed write never destroys the previous save. */
    fun write(context: Context, uri: Uri, bytes: ByteArray) {
        val target = file(context, uri)
        val temporary = File(target.path + ".new")
        try {
            temporary.writeBytes(bytes)
            if (!temporary.renameTo(target)) {
                target.delete()
                temporary.renameTo(target)
            }
        } catch (e: Exception) {
            temporary.delete()
        }
    }
}
