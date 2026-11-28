package com.pokeheartgold.thor

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.view.Choreographer
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import java.util.Locale

/**
 * Hosts the primary panel's surface, the render loop, controller input and the
 * first-launch ROM flow. Display placement lives in DualDisplayController and
 * never in game logic.
 */
class MainActivity : Activity(), SurfaceHolder.Callback, DualDisplayController.Listener {

    private var handle: Long = 0
    private lateinit var settings: SettingsStore
    private lateinit var installer: RomInstaller
    private lateinit var displays: DualDisplayController

    private lateinit var primaryView: SurfaceView
    private lateinit var statusView: TextView
    private lateinit var onboarding: LinearLayout
    private lateinit var onboardingText: TextView
    private lateinit var progressView: TextView
    private lateinit var modeButton: Button

    private var primaryWidth = 0
    private var primaryHeight = 0
    private var secondaryWidth = 0
    private var secondaryHeight = 0
    private var hasSecondary = false
    private var rendering = false
    private var installed = false
    private var frameCount = 0

    private val frameCallback = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            if (!rendering) return
            NativePort.nativeRenderFrame(handle, frameTimeNanos)
            frameCount++
            if (frameCount % 30 == 0) updateStatus()
            Choreographer.getInstance().postFrameCallback(this)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        window.setFlags(
            WindowManager.LayoutParams.FLAG_FULLSCREEN,
            WindowManager.LayoutParams.FLAG_FULLSCREEN,
        )
        setContentView(R.layout.activity_main)

        settings = SettingsStore(this)
        installer = RomInstaller(this)
        handle = NativePort.nativeCreate()

        primaryView = findViewById(R.id.primary_surface)
        statusView = findViewById(R.id.status)
        onboarding = findViewById(R.id.onboarding)
        onboardingText = findViewById(R.id.onboarding_text)
        progressView = findViewById(R.id.progress)
        modeButton = findViewById(R.id.btn_mode)

        // Opaque buffers must match the EGL configuration; an RGBA window in
        // front of an opaque surface is a known black-panel failure mode.
        primaryView.holder.setFormat(android.graphics.PixelFormat.OPAQUE)
        primaryView.holder.addCallback(this)
        primaryView.setOnTouchListener { _, event ->
            onTouch(false, event)
            true
        }
        NativeBridge.install { isSecondary, event -> onTouch(isSecondary, event) }

        findViewById<Button>(R.id.btn_import).setOnClickListener { pickRom() }
        modeButton.setOnClickListener { toggleMode() }
        findViewById<Button>(R.id.btn_settings).setOnClickListener { openSettings() }
        findViewById<Button>(R.id.btn_settings_onboarding).apply {
            visibility = View.VISIBLE
            setOnClickListener { openSettings() }
        }

        displays = DualDisplayController(this, this)
        displays.start()

        val rendererError = NativePort.nativeRendererError(handle)
        if (rendererError.isNotEmpty()) {
            android.util.Log.e(TAG, "renderer init failed: $rendererError")
            onboardingText.text = getString(R.string.renderer_error, rendererError)
            onboarding.visibility = View.VISIBLE
        }
        showModeLabel()
    }

    override fun onResume() {
        super.onResume()
        if (handle == 0L) return
        val status = installer.validate(handle, false)
        installed = status["intact"] == "1"
        if (installed) {
            onboarding.visibility = View.GONE
        } else {
            showOnboarding(status["error"] ?: status["install_error"] ?: "")
        }
        NativePort.nativeSetLayoutOverride(handle, settings.layoutOverride)
        updatePresentation()
        startRendering()
        updateStatus()
    }

    override fun onPause() {
        stopRendering()
        super.onPause()
    }

    override fun onDestroy() {
        stopRendering()
        displays.stop()
        NativeBridge.install { _, _ -> }
        if (handle != 0L) {
            NativePort.nativeDestroy(handle)
            handle = 0
        }
        super.onDestroy()
    }

    // ---- rendering --------------------------------------------------------

    private fun startRendering() {
        // Render even before a ROM is installed: the bring-up scene proves the
        // panels and compositor are alive, and the status line stays visible
        // over the onboarding panel.
        if (rendering || handle == 0L) return
        if (primaryWidth == 0 || primaryHeight == 0) return
        rendering = true
        frameCount = 0
        Choreographer.getInstance().postFrameCallback(frameCallback)
    }

    private fun stopRendering() {
        if (!rendering) return
        rendering = false
        Choreographer.getInstance().removeFrameCallback(frameCallback)
    }

    private fun updateStatus() {
        if (handle == 0L) return
        val fields = StatusFields.parse(NativePort.nativeStatus(handle, installer.installRootPath()))
        val core = fields["game_core"] == "1"
        val fps = fields["fps"]?.toDoubleOrNull() ?: 0.0
        val aspect = fields["canvas_aspect"] ?: "4:3"
        val objects = fields["objects_visible"] ?: "0"
        val total = fields["objects_total"] ?: "0"
        val panel = fields["panel"] ?: "?"
        val panel2 = fields["panel2"] ?: "?"
        val secondary = fields["secondary"] == "1"
        val presented = fields["presented"]?.toIntOrNull() ?: 0
        val egl = fields["egl"] ?: "?"
        val rendererError = fields["renderer_error"] ?: ""
        statusView.text = buildString {
            append(if (settings.mode == SettingsStore.MODE_EXPANDED) "Expanded" else "Classic DS")
            append(" · canvas ").append(String.format(Locale.US, "%.2f", aspect.toDoubleOrNull() ?: 0.0))
            append(":1 · ").append(String.format(Locale.US, "%.0f", fps)).append(" fps")
            append("\n").append(panel)
            if (secondary) append(" + ").append(panel2) else append(" (single panel)")
            append(" · culled ").append(objects).append("/").append(total)
            append("\n")
            append(if (presented > 0) "renderer: $presented frames (" else "renderer: NO FRAMES (")
            append(egl).append(")")
            if (rendererError.isNotBlank()) append(" — ").append(rendererError)
            append("\n")
            append(
                if (core) "game engine linked"
                else "no gameplay yet: engine ported in part (camera, fx_util) — see notice",
            )
        }
        if (rendering && presented == 0 && rendererError.isNotBlank()) {
            android.util.Log.e(TAG, "no frames presented: $rendererError ($egl)")
        }
        statusView.visibility = View.VISIBLE
        if (!core && !settings.engineNoticeShown && !isFinishing) {
            settings.engineNoticeShown = true
            AlertDialog.Builder(this)
                .setTitle(R.string.engine_missing_title)
                .setMessage(R.string.engine_missing_body)
                .setPositiveButton(android.R.string.ok, null)
                .show()
        }
    }

    // ---- presentation -----------------------------------------------------

    private fun openSettings() {
        startActivity(Intent(this, SettingsActivity::class.java).putExtra("handle", handle))
    }

    private fun updatePresentation() {
        if (handle == 0L) return
        val gapPx = settings.hingeGapMm * resources.displayMetrics.densityDpi / 25.4f
        NativePort.nativeSetPresentation(
            handle,
            settings.mode,
            primaryWidth,
            primaryHeight,
            if (hasSecondary) secondaryWidth else 0,
            if (hasSecondary) secondaryHeight else 0,
            gapPx,
            settings.integerScale,
            settings.gapIsHole,
            settings.uiScale,
            settings.bottomFullscreen,
        )
    }

    private fun showModeLabel() {
        modeButton.text = if (settings.mode == SettingsStore.MODE_EXPANDED) {
            getString(R.string.mode_expanded)
        } else {
            getString(R.string.mode_classic)
        }
    }

    private fun toggleMode() {
        settings.mode = if (settings.mode == SettingsStore.MODE_EXPANDED) {
            SettingsStore.MODE_CLASSIC
        } else {
            SettingsStore.MODE_EXPANDED
        }
        showModeLabel()
        updatePresentation()
        updateStatus()
    }

    // ---- display callbacks ------------------------------------------------

    override fun onSecondarySurface(surface: Surface?, width: Int, height: Int) {
        if (handle == 0L) return
        if (surface == null || width == 0 || height == 0) {
            NativePort.nativeDetachSurface(handle, false)
            hasSecondary = false
        } else {
            val ok = NativePort.nativeAttachSurface(handle, false, surface, width, height)
            hasSecondary = ok
            if (ok) {
                secondaryWidth = width
                secondaryHeight = height
            }
        }
        updatePresentation()
        if (installed) startRendering() else updateStatus()
    }

    override fun onSecondaryRemoved() {
        if (handle != 0L) NativePort.nativeDetachSurface(handle, false)
        hasSecondary = false
        updatePresentation()
    }

    override fun onDisplaysChanged(primaryName: String, secondaryName: String?) {
        // Display names are informational only; geometry is applied by the
        // surface callbacks once the panel reports its real size.
        android.util.Log.i("hgport/display", "primary=$primaryName secondary=$secondaryName")
        if (secondaryName == null && hasSecondary) onSecondaryRemoved()
    }

    // ---- primary surface --------------------------------------------------

    override fun surfaceCreated(holder: SurfaceHolder) = Unit

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        if (handle == 0L || width == 0 || height == 0) return
        primaryWidth = width
        primaryHeight = height
        val attached = NativePort.nativeAttachSurface(handle, true, holder.surface, width, height)
        val err = NativePort.nativeRendererError(handle)
        android.util.Log.i(
            TAG,
            "primary panel ${width}x$height attach=$attached" + if (err.isNotBlank()) " error=$err" else "",
        )
        if (!attached) statusView.text = getString(R.string.panel_attach_failed, err)
        updatePresentation()
        if (installed) startRendering() else updateStatus()
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        stopRendering()
        if (handle != 0L) NativePort.nativeDetachSurface(handle, true)
    }

    // ---- input ------------------------------------------------------------

    private fun onTouch(secondary: Boolean, event: MotionEvent) {
        if (handle == 0L) return
        val action = when (event.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> 0
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> 1
            else -> 2
        }
        NativePort.nativeTouch(handle, secondary, action, event.x, event.y)
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (handle != 0L) {
            val handled = NativePort.nativeKey(handle, event.keyCode, event.action == KeyEvent.ACTION_DOWN)
            if (handled) return true
        }
        return super.dispatchKeyEvent(event)
    }

    // ---- ROM onboarding ---------------------------------------------------

    private fun showOnboarding(reason: String) {
        onboarding.visibility = View.VISIBLE
        progressView.text = if (reason.isBlank()) "" else getString(R.string.install_problem, reason)
        updateStatus()
    }

    private fun pickRom() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
        }
        startActivityForResult(intent, REQUEST_ROM)
    }

    @Deprecated("Framework result API keeps the APK dependency-free")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != REQUEST_ROM || resultCode != RESULT_OK) return
        val uri: Uri = data?.data ?: return
        importRom(uri)
    }

    private fun importRom(uri: Uri) {
        onboarding.visibility = View.VISIBLE
        progressView.text = getString(R.string.copying_rom)
        Thread {
            val copied = installer.copyToCache(uri) { percent ->
                runOnUiThread { progressView.text = getString(R.string.copying_progress, percent) }
            }
            if (copied == null) {
                runOnUiThread { progressView.text = getString(R.string.copy_failed) }
                return@Thread
            }
            val inspection = installer.inspect(handle, copied.absolutePath)
            runOnUiThread { confirmInstall(copied, inspection) }
        }.start()
    }

    private fun confirmInstall(file: java.io.File, inspection: Map<String, String>) {
        if (inspection["supported"] != "1") {
            AlertDialog.Builder(this)
                .setTitle(R.string.rom_rejected_title)
                .setMessage(
                    getString(R.string.rom_rejected_body, inspection["error"] ?: "unknown error"),
                )
                .setPositiveButton(android.R.string.ok, null)
                .show()
            progressView.text = ""
            return
        }
        val release = inspection["release_title"] ?: inspection["title"] ?: "ROM"
        val size = inspection["size"]?.toLongOrNull() ?: 0L
        val sha = inspection["sha256"] ?: ""
        AlertDialog.Builder(this)
            .setTitle(R.string.rom_accepted_title)
            .setMessage(
                getString(R.string.rom_accepted_body, release, installer.humanSize(size), sha),
            )
            .setPositiveButton(R.string.install) { _, _ -> runInstall(file) }
            .setNegativeButton(android.R.string.cancel, null)
            .show()
    }

    private fun runInstall(file: java.io.File) {
        progressView.text = getString(R.string.installing)
        onboarding.visibility = View.VISIBLE
        val progress = object : NativePort.RomProgress {
            override fun onProgress(percent: Int, phase: String?) {
                runOnUiThread {
                    progressView.text =
                        getString(R.string.install_progress, percent, phase ?: "")
                }
            }
        }
        Thread {
            val result = installer.install(handle, file.absolutePath, progress)
            runOnUiThread {
                if (result["ok"] == "1") {
                    installed = true
                    onboarding.visibility = View.GONE
                    progressView.text = ""
                    startRendering()
                    updateStatus()
                    // The cache copy is no longer needed; the install keeps its own.
                    file.delete()
                } else {
                    progressView.text =
                        getString(R.string.install_failed, result["error"] ?: "unknown error")
                }
            }
        }.start()
    }

    companion object {
        private const val TAG = "hgport"
        private const val REQUEST_ROM = 1001
    }
}
