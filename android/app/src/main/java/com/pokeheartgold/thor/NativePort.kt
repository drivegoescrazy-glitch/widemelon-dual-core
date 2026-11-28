package com.pokeheartgold.thor

import android.view.Surface

/**
 * JNI surface of the native platform layer (libhgport.so).
 *
 * All game-visible state lives in native code so the display manager never
 * touches game logic and vice versa.
 */
object NativePort {
    init {
        System.loadLibrary("hgport")
    }

    /** Callback used while a ROM is being verified and extracted. */
    interface RomProgress {
        fun onProgress(percent: Int, phase: String?)
    }

    external fun nativeCreate(): Long
    external fun nativeDestroy(handle: Long)
    external fun nativeRendererError(handle: Long): String

    external fun nativeAttachSurface(
        handle: Long,
        primary: Boolean,
        surface: Surface,
        width: Int,
        height: Int,
    ): Boolean

    external fun nativeDetachSurface(handle: Long, primary: Boolean)

    external fun nativeSetPresentation(
        handle: Long,
        mode: Int,
        primaryWidth: Int,
        primaryHeight: Int,
        secondaryWidth: Int,
        secondaryHeight: Int,
        gapPx: Float,
        integerScale: Boolean,
        gapIsHole: Boolean,
        uiScale: Float,
        bottomFullscreen: Boolean,
    )

    external fun nativeRenderFrame(handle: Long, frameTimeNanos: Long)
    external fun nativeKey(handle: Long, keycode: Int, down: Boolean): Boolean
    external fun nativeTouch(handle: Long, secondary: Boolean, action: Int, x: Float, y: Float): Boolean

    external fun nativeInspectRom(handle: Long, path: String): String
    external fun nativeInstallRom(
        handle: Long,
        romPath: String,
        installRoot: String,
        callback: RomProgress?,
    ): String

    external fun nativeValidateInstall(handle: Long, installRoot: String, deep: Boolean): String
    external fun nativeResetInstall(handle: Long, installRoot: String): Boolean
    external fun nativeDefaultLayout(handle: Long, mode: Int): String
    external fun nativeSetLayoutOverride(handle: Long, text: String): Boolean
    external fun nativeStatus(handle: Long, installRoot: String): String
    external fun nativeRunDiagnostics(handle: Long): String
}

/** Tiny parser for the `key=value;` lines the native layer returns. */
object StatusFields {
    fun parse(text: String): Map<String, String> {
        val out = LinkedHashMap<String, String>()
        text.split(';').forEach { part ->
            val idx = part.indexOf('=')
            if (idx > 0) out[part.substring(0, idx).trim()] = part.substring(idx + 1).trim()
        }
        return out
    }
}
