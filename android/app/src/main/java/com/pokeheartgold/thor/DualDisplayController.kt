package com.pokeheartgold.thor

import android.app.Presentation
import android.content.Context
import android.hardware.display.DisplayManager
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.view.Display
import android.view.Gravity
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.ViewGroup
import android.view.WindowManager
import android.widget.FrameLayout

/**
 * Owns the second physical panel.
 *
 * Detection uses DisplayManager rather than assuming a fixed display id: the
 * AYN Thor exposes its lower panel as a secondary display, but ids differ by
 * firmware and orientation, and displays can be hot-plugged. A Presentation is
 * the only supported way to drive a non-default display without mirroring.
 */
class DualDisplayController(
    private val context: Context,
    private val listener: Listener,
) {
    interface Listener {
        fun onSecondarySurface(surface: Surface?, width: Int, height: Int)
        fun onSecondaryRemoved()
        fun onDisplaysChanged(primaryName: String, secondaryName: String?)
    }

    private val displayManager =
        context.getSystemService(Context.DISPLAY_SERVICE) as DisplayManager
    private val handler = Handler(Looper.getMainLooper())
    private var presentation: SecondaryPresentation? = null
    var secondaryDisplay: Display? = null
        private set

    private val displayListener = object : DisplayManager.DisplayListener {
        override fun onDisplayAdded(displayId: Int) = refresh()
        override fun onDisplayRemoved(displayId: Int) = refresh()
        override fun onDisplayChanged(displayId: Int) = refresh()
    }

    fun start() {
        displayManager.registerDisplayListener(displayListener, handler)
        refresh()
    }

    fun stop() {
        displayManager.unregisterDisplayListener(displayListener)
        presentation?.dismiss()
        presentation = null
        secondaryDisplay = null
    }

    fun refresh() {
        val primary = pickPrimaryDisplay()
        val secondary = pickSecondaryDisplay(primary)
        listener.onDisplaysChanged(describe(primary), secondary?.let { describe(it) })
        if (secondary?.displayId == secondaryDisplay?.displayId && presentation != null) {
            return
        }
        presentation?.dismiss()
        presentation = null
        secondaryDisplay = secondary
        if (secondary == null) {
            listener.onSecondaryRemoved()
            return
        }
        try {
            presentation = SecondaryPresentation(context, secondary).also { it.show() }
        } catch (e: WindowManager.InvalidDisplayException) {
            Log.w(TAG, "secondary display rejected the presentation", e)
            presentation = null
            secondaryDisplay = null
            listener.onSecondaryRemoved()
        }
    }

    private fun pickPrimaryDisplay(): Display {
        return displayManager.getDisplay(Display.DEFAULT_DISPLAY)
    }

    private fun pickSecondaryDisplay(primary: Display): Display? {
        // Any non-default display that is on. Prefer the largest candidate.
        val candidates = displayManager.displays.filter {
            it.displayId != primary.displayId && it.state == Display.STATE_ON
        }
        return candidates.maxByOrNull { it.mode?.physicalWidth?.toLong()?.times(it.mode?.physicalHeight ?: 0) ?: 0L }
    }

    private fun describe(display: Display): String {
        val mode = display.mode
        val size = if (mode != null) "${mode.physicalWidth}x${mode.physicalHeight}" else "?"
        return "display ${display.displayId} ($size @ ${display.refreshRate} Hz)"
    }

    private inner class SecondaryPresentation(context: Context, display: Display) :
        Presentation(context, display) {

        private val surfaceView = SurfaceView(context)
        private var surface: Surface? = null
        private var width = 0
        private var height = 0

        init {
            val root = FrameLayout(context)
            root.setBackgroundColor(0xFF000000.toInt())
            surfaceView.holder.setFormat(android.graphics.PixelFormat.OPAQUE)
            root.addView(
                surfaceView,
                FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    Gravity.CENTER,
                ),
            )
            setContentView(root)
            surfaceView.holder.addCallback(object : SurfaceHolder.Callback {
                override fun surfaceCreated(holder: SurfaceHolder) {
                    surface = holder.surface
                    width = holder.surfaceFrame.width()
                    height = holder.surfaceFrame.height()
                    Log.i(TAG, "secondary surface created ${width}x$height")
                    listener.onSecondarySurface(surface, width, height)
                }

                override fun surfaceChanged(holder: SurfaceHolder, format: Int, w: Int, h: Int) {
                    width = w
                    height = h
                    surface = holder.surface
                    listener.onSecondarySurface(surface, w, h)
                }

                override fun surfaceDestroyed(holder: SurfaceHolder) {
                    surface = null
                    listener.onSecondarySurface(null, 0, 0)
                }
            })
            surfaceView.setOnTouchListener { _, event ->
                NativeBridge.get()?.invoke(true, event)
                true
            }
        }

        override fun onStop() {
            super.onStop()
            // The display went away or was reconfigured.
            listener.onSecondarySurface(null, 0, 0)
        }
    }

    companion object {
        private const val TAG = "hgport/display"
    }
}

/** Indirection so the presentation can reach the active session. */
object NativeBridge {
    private var handler: ((Boolean, android.view.MotionEvent) -> Unit)? = null

    fun install(h: (Boolean, android.view.MotionEvent) -> Unit) {
        handler = h
    }

    fun get(): ((Boolean, android.view.MotionEvent) -> Unit)? = handler
}
