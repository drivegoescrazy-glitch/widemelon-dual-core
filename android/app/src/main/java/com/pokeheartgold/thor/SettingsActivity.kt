package com.pokeheartgold.thor

import android.app.Activity
import android.app.AlertDialog
import android.os.Bundle
import android.widget.Button
import android.widget.CheckBox
import android.widget.RadioGroup
import android.widget.SeekBar
import android.widget.TextView
import java.util.Locale

/** Presentation settings, diagnostics and asset repair. */
class SettingsActivity : Activity() {

    private lateinit var settings: SettingsStore
    private lateinit var installer: RomInstaller
    private var handle: Long = 0

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_settings)
        settings = SettingsStore(this)
        installer = RomInstaller(this)
        handle = intent.getLongExtra("handle", 0L)

        val modeGroup = findViewById<RadioGroup>(R.id.mode_group)
        modeGroup.check(
            if (settings.mode == SettingsStore.MODE_EXPANDED) R.id.mode_expanded else R.id.mode_classic,
        )
        modeGroup.setOnCheckedChangeListener { _, id ->
            settings.mode = if (id == R.id.mode_expanded) {
                SettingsStore.MODE_EXPANDED
            } else {
                SettingsStore.MODE_CLASSIC
            }
            if (handle != 0L) {
                NativePort.nativeSetLayoutOverride(handle, settings.layoutOverride)
            }
        }

        val gap = findViewById<SeekBar>(R.id.gap_seek)
        val gapLabel = findViewById<TextView>(R.id.gap_label)
        gap.progress = (settings.hingeGapMm * 2).toInt()
        fun showGap() {
            gapLabel.text = getString(
                R.string.hinge_gap_value,
                String.format(Locale.US, "%.1f", settings.hingeGapMm),
            )
        }
        showGap()
        gap.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(bar: SeekBar, progress: Int, fromUser: Boolean) {
                settings.hingeGapMm = progress / 2.0f
                showGap()
            }

            override fun onStartTrackingTouch(bar: SeekBar) = Unit
            override fun onStopTrackingTouch(bar: SeekBar) = Unit
        })

        val uiScale = findViewById<SeekBar>(R.id.ui_scale_seek)
        val uiLabel = findViewById<TextView>(R.id.ui_scale_label)
        uiScale.progress = ((settings.uiScale - 0.5f) * 100).toInt().coerceIn(0, 150)
        fun showScale() {
            uiLabel.text = getString(
                R.string.ui_scale_value,
                String.format(Locale.US, "%.2f", settings.uiScale),
            )
        }
        showScale()
        uiScale.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(bar: SeekBar, progress: Int, fromUser: Boolean) {
                settings.uiScale = 0.5f + progress / 100.0f
                showScale()
            }

            override fun onStartTrackingTouch(bar: SeekBar) = Unit
            override fun onStopTrackingTouch(bar: SeekBar) = Unit
        })

        val integerScale = findViewById<CheckBox>(R.id.integer_scale)
        integerScale.isChecked = settings.integerScale
        integerScale.setOnCheckedChangeListener { _, checked -> settings.integerScale = checked }

        val bottomFullscreen = findViewById<CheckBox>(R.id.bottom_fullscreen)
        bottomFullscreen.isChecked = settings.bottomFullscreen
        bottomFullscreen.setOnCheckedChangeListener { _, checked ->
            settings.bottomFullscreen = checked
        }

        val gapHole = findViewById<CheckBox>(R.id.gap_hole)
        gapHole.isChecked = settings.gapIsHole
        gapHole.setOnCheckedChangeListener { _, checked -> settings.gapIsHole = checked }

        findViewById<TextView>(R.id.install_state).text = describeInstall()

        findViewById<Button>(R.id.btn_repair).setOnClickListener {
            AlertDialog.Builder(this)
                .setTitle(R.string.repair_title)
                .setMessage(R.string.repair_body)
                .setPositiveButton(R.string.repair) { _, _ ->
                    if (handle != 0L) {
                        val ok = installer.reset(handle)
                        findViewById<TextView>(R.id.install_state).text = describeInstall()
                        if (!ok) {
                            AlertDialog.Builder(this)
                                .setTitle(R.string.repair_failed)
                                .setMessage(R.string.repair_failed_body)
                                .setPositiveButton(android.R.string.ok, null)
                                .show()
                        }
                    }
                }
                .setNegativeButton(android.R.string.cancel, null)
                .show()
        }

        findViewById<Button>(R.id.btn_diagnostics).setOnClickListener {
            val text = if (handle != 0L) {
                NativePort.nativeRunDiagnostics(handle)
            } else {
                "no active session"
            }
            AlertDialog.Builder(this)
                .setTitle(R.string.diagnostics)
                .setMessage(text + "\n" + describeInstall())
                .setPositiveButton(android.R.string.ok, null)
                .show()
        }
    }

    private fun describeInstall(): String {
        if (handle == 0L) return getString(R.string.install_unknown)
        val status = installer.validate(handle, false)
        return when {
            status["intact"] == "1" -> getString(
                R.string.install_ok,
                status["release"] ?: "?",
                status["assets"] ?: "0",
            )
            status["present"] == "1" -> getString(
                R.string.install_damaged,
                status["error"] ?: "?",
            )
            else -> getString(R.string.install_missing)
        }
    }
}
