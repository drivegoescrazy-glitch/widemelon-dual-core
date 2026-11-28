package com.pokeheartgold.thor

import android.content.Context
import android.content.SharedPreferences

/**
 * User-facing presentation settings. Game settings (text speed, battle style,
 * etc.) remain the game's own save-file options and are never mirrored here.
 */
class SettingsStore(context: Context) {
    companion object {
        const val MODE_EXPANDED = 0
        const val MODE_CLASSIC = 1
        private const val PREFS = "hgport_settings"
    }

    private val prefs: SharedPreferences =
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

    var mode: Int
        get() = prefs.getInt("mode", MODE_EXPANDED)
        set(value) = prefs.edit().putInt("mode", value).apply()

    /** Logical hinge width in millimetres, converted to pixels per display. */
    var hingeGapMm: Float
        get() = prefs.getFloat("hinge_gap_mm", 4.0f)
        set(value) = prefs.edit().putFloat("hinge_gap_mm", value).apply()

    var gapIsHole: Boolean
        get() = prefs.getBoolean("gap_is_hole", false)
        set(value) = prefs.edit().putBoolean("gap_is_hole", value).apply()

    var integerScale: Boolean
        get() = prefs.getBoolean("integer_scale", true)
        set(value) = prefs.edit().putBoolean("integer_scale", value).apply()

    /** Fill the lower panel with the bottom screen's own fullscreen view. */
    var bottomFullscreen: Boolean
        get() = prefs.getBoolean("bottom_fullscreen", false)
        set(value) = prefs.edit().putBoolean("bottom_fullscreen", value).apply()

    var uiScale: Float
        get() = prefs.getFloat("ui_scale", 1.0f)
        set(value) = prefs.edit().putFloat("ui_scale", value.coerceIn(0.5f, 2.0f)).apply()

    /** Swap which physical panel shows the DS top screen in Classic mode. */
    var swapScreens: Boolean
        get() = prefs.getBoolean("swap_screens", false)
        set(value) = prefs.edit().putBoolean("swap_screens", value).apply()

    /** Compatibility: force the touch panel's logical orientation. */
    var layoutOverride: String
        get() = prefs.getString("layout_override", "") ?: ""
        set(value) = prefs.edit().putString("layout_override", value).apply()

    /** One-time notice that this build has no game engine linked. */
    var engineNoticeShown: Boolean
        get() = prefs.getBoolean("engine_notice", false)
        set(value) = prefs.edit().putBoolean("engine_notice", value).apply()
}
