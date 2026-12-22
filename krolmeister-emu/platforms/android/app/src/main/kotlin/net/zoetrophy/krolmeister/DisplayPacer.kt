// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.os.Handler
import android.os.Looper
import android.view.Choreographer

/**
 * Paces the game's frames to the display's refresh. A frame begins on the first vsync at least a tick after the
 * vsync the previous frame began on, less half a refresh: every second vsync at 60 Hz, every third at 90 Hz, every
 * fourth at 120 Hz. The game's clock is stepped by the time between those vsyncs, which repeats evenly, and every
 * frame reaches the screen at the same point of the display's cycle, so a film's frames are each held for the same
 * number of refreshes.
 *
 * The vsyncs are taken on the main thread (Choreographer) while the pacer is started; [awaitFrame] is called from the
 * game's own thread. Without vsyncs (the display off, the main thread held up) a frame begins a tick after the last.
 */
class DisplayPacer(private val tickNanos: Long) : Choreographer.FrameCallback {
    private val lock = Object()
    private var latest = 0L  // the latest vsync's time on System.nanoTime's clock, 0 before the first
    private var period = 16_666_667L  // the time between vsyncs, smoothed
    private var active = false  // (the main thread's alone)
    private val main = Handler(Looper.getMainLooper())

    fun start() {
        main.post {
            if (!active) {
                active = true
                Choreographer.getInstance().postFrameCallback(this)
            }
        }
    }

    fun stop() {
        main.post {
            active = false
            Choreographer.getInstance().removeFrameCallback(this)
        }
    }

    override fun doFrame(frameTimeNanos: Long) {
        synchronized(lock) {
            if (latest != 0L) {
                val gap = frameTimeNanos - latest
                if (gap in 4_000_000L..50_000_000L) period = (period * 7 + gap) / 8
            }
            latest = frameTimeNanos
            lock.notifyAll()
        }
        if (active) Choreographer.getInstance().postFrameCallback(this)
    }

    /**
     * Waits for the vsync the frame after one begun at [previous] begins on, and gives its time (System.nanoTime's
     * clock). A frame already late begins at once, on the latest vsync's time.
     */
    fun awaitFrame(previous: Long): Long {
        synchronized(lock) {
            val wanted = previous + tickNanos - period / 2
            val giveUp = System.nanoTime() + tickNanos * 3
            while (true) {
                if (latest >= wanted && latest > previous) return latest
                val now = System.nanoTime()
                if (now >= giveUp) return maxOf(now, previous + tickNanos)
                lock.wait(((giveUp - now) / 1_000_000L).coerceIn(1L, 10L))
            }
        }
    }
}
