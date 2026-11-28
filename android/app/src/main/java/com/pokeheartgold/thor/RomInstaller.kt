package com.pokeheartgold.thor

import android.content.Context
import android.net.Uri
import java.io.File
import java.io.FileOutputStream
import java.util.Locale

/**
 * First-launch ROM import and asset repair.
 *
 * The user's own dump is copied into app-private storage, verified against the
 * pinned release hashes and extracted by the native bootstrap. Nothing is sent
 * anywhere; no ROM content is bundled with this app.
 */
class RomInstaller(private val context: Context) {

    companion object {
        private const val IMPORT_DIR = "rom_import"
        private const val HG_ROOT = "hgport"
    }

    val installRoot: File
        get() = File(context.filesDir, HG_ROOT)

    fun installRootPath(): String = installRoot.absolutePath

    fun cacheRomFile(): File {
        val dir = File(context.cacheDir, IMPORT_DIR)
        if (!dir.exists()) dir.mkdirs()
        return File(dir, "import.nds")
    }

    /** Copies a SAF document into the cache, so native code can stream it. */
    fun copyToCache(uri: Uri, progress: (Int) -> Unit): File? {
        val target = cacheRomFile()
        return try {
            context.contentResolver.openInputStream(uri)?.use { input ->
                FileOutputStream(target).use { output ->
                    val buffer = ByteArray(1 shl 20)
                    var total = 0L
                    var copied = 0L
                    while (true) {
                        val read = input.read(buffer)
                        if (read <= 0) break
                        output.write(buffer, 0, read)
                        copied += read
                        if (copied - total > (4L shl 20)) {
                            total = copied
                            progress(((copied * 100) / (128L shl 20)).toInt().coerceIn(0, 99))
                        }
                    }
                }
            }
            target
        } catch (e: Exception) {
            android.util.Log.w("hgport/rom", "copy failed", e)
            null
        }
    }

    fun inspect(handle: Long, romPath: String): Map<String, String> {
        return StatusFields.parse(NativePort.nativeInspectRom(handle, romPath))
    }

    fun install(
        handle: Long,
        romPath: String,
        callback: NativePort.RomProgress?,
    ): Map<String, String> {
        return StatusFields.parse(
            NativePort.nativeInstallRom(handle, romPath, installRootPath(), callback),
        )
    }

    fun validate(handle: Long, deep: Boolean): Map<String, String> {
        return StatusFields.parse(
            NativePort.nativeValidateInstall(handle, installRootPath(), deep),
        )
    }

    fun reset(handle: Long): Boolean = NativePort.nativeResetInstall(handle, installRootPath())

    fun saveDir(): String {
        val dir = File(context.filesDir, "saves")
        if (!dir.exists()) dir.mkdirs()
        return dir.absolutePath
    }

    fun humanSize(bytes: Long): String {
        return when {
            bytes >= 1L shl 20 -> String.format(Locale.US, "%.1f MiB", bytes / (1L shl 20).toDouble())
            bytes >= 1L shl 10 -> String.format(Locale.US, "%.1f KiB", bytes / (1L shl 10).toDouble())
            else -> "$bytes bytes"
        }
    }
}
