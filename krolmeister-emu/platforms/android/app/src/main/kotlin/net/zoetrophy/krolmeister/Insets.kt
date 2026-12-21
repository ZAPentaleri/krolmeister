// Part of the Krolmeister Project (2019-2026).

package net.zoetrophy.krolmeister

import android.app.Activity
import android.os.Build
import android.view.View
import android.view.WindowInsets

/**
 * Keeps an ordinary screen (the library, the settings, the browser) clear of the status bar,
 * the navigation bar or gesture strip, and any cut-out in the display. From Android 15 a
 * screen is drawn under those unless it makes room itself. The game's own screen is not
 * handled here: it fills the display on purpose.
 */
fun Activity.keepClearOfSystemBars() {
    val content = findViewById<View>(android.R.id.content)
    content.setOnApplyWindowInsetsListener { view, insets ->
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            val bars = insets.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
            view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
        } else {
            @Suppress("DEPRECATION")
            view.setPadding(insets.systemWindowInsetLeft, insets.systemWindowInsetTop, insets.systemWindowInsetRight, insets.systemWindowInsetBottom)
        }
        insets
    }
    content.requestApplyInsets()
}
