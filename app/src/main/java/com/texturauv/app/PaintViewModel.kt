package com.texturauv.app

import android.app.Application
import android.content.Context
import android.net.Uri
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** Estado do app + ponte com o motor nativo. */
class PaintViewModel(app: Application) : AndroidViewModel(app) {

    data class ModelInfo(
        val triangles: Int,
        val vertices: Int,
        val texSize: Int,
        val hasUv: Boolean,
        val uvGenerated: Boolean,
    )

    sealed interface ModelState {
        data object Empty : ModelState
        data object Loading : ModelState
        data class Ready(val info: ModelInfo) : ModelState
    }

    private val prefs = app.getSharedPreferences("texturauv", Context.MODE_PRIVATE)
    private var glView: PaintGLView? = null

    // ---- Estado observado pela UI ----
    var model by mutableStateOf<ModelState>(ModelState.Empty)
        private set
    var message by mutableStateOf<String?>(null)
        private set

    var tool by mutableStateOf(PaintGLView.Tool.PAINT)
        private set
    var color by mutableStateOf(0xFFE53935.toInt())
        private set
    var colorHistory by mutableStateOf(loadHistory())
        private set
    var sizePx by mutableFloatStateOf(48f)
        private set
    var opacity by mutableFloatStateOf(1f)
        private set
    var hardness by mutableFloatStateOf(0.7f)
        private set

    var symX by mutableStateOf(false)
        private set
    var symY by mutableStateOf(false)
        private set
    var symZ by mutableStateOf(false)
        private set
    var showPlane by mutableStateOf(true)
        private set
    var originX by mutableFloatStateOf(0f)
        private set
    var originY by mutableFloatStateOf(0f)
        private set
    var originZ by mutableFloatStateOf(0f)
        private set

    var lit by mutableStateOf(true)
        private set
    var pixelPerfect by mutableStateOf(false)
        private set

    var advanced by mutableStateOf(prefs.getBoolean(KEY_ADVANCED, false))
        private set
    var showTutorial by mutableStateOf(!prefs.getBoolean(KEY_TUTORIAL_SEEN, false))
        private set
    var pendingUri by mutableStateOf<Uri?>(null)
        private set

    // ---- Ligação com a view GL ----
    fun attach(view: PaintGLView) {
        glView = view
        view.tool = tool
        view.onStrokeStarted = { commitColorToHistory() }
        pushBrush()
        pushSymmetry()
        pushShading()
    }

    fun detach(view: PaintGLView) {
        if (glView === view) glView = null
    }

    private fun str(id: Int, vararg args: Any): String = getApplication<Application>().getString(id, *args)

    fun showMessage(text: String) {
        message = text
    }

    fun clearMessage() {
        message = null
    }

    // ---- Ferramentas e pincel ----
    fun selectTool(t: PaintGLView.Tool) {
        tool = t
        glView?.tool = t
        pushBrush()
    }

    fun updateColor(argb: Int) {
        color = argb or (0xFF shl 24)
        pushBrush()
    }

    fun commitColorToHistory() {
        val c = color
        val list = (listOf(c) + colorHistory.filter { it != c }).take(HISTORY_SIZE)
        if (list != colorHistory) {
            colorHistory = list
            prefs.edit().putString(KEY_HISTORY, list.joinToString(",") { it.toUInt().toString() }).apply()
        }
    }

    private fun loadHistory(): List<Int> {
        val raw = prefs.getString(KEY_HISTORY, "") ?: ""
        return raw.split(",").mapNotNull { it.trim().toUIntOrNull()?.toInt() }.take(HISTORY_SIZE)
    }

    fun updateSize(v: Float) {
        sizePx = v
        pushBrush()
    }

    fun updateOpacity(v: Float) {
        opacity = v
        pushBrush()
    }

    fun updateHardness(v: Float) {
        hardness = v
        pushBrush()
    }

    private fun pushBrush() {
        val c = color
        val r = ((c shr 16) and 0xFF) / 255f
        val g = ((c shr 8) and 0xFF) / 255f
        val b = (c and 0xFF) / 255f
        val erase = tool == PaintGLView.Tool.ERASE
        val size = sizePx
        val op = opacity
        val hard = hardness
        glView?.runGl { NativeBridge.nativeSetBrush(r, g, b, size, op, hard, erase) }
    }

    // ---- Simetria ----
    fun updateSymmetry(
        x: Boolean = symX, y: Boolean = symY, z: Boolean = symZ, plane: Boolean = showPlane,
        ox: Float = originX, oy: Float = originY, oz: Float = originZ,
    ) {
        symX = x
        symY = y
        symZ = z
        showPlane = plane
        originX = ox
        originY = oy
        originZ = oz
        pushSymmetry()
    }

    private fun pushSymmetry() {
        val x = symX
        val y = symY
        val z = symZ
        val p = showPlane
        val ox = originX
        val oy = originY
        val oz = originZ
        glView?.runGl { NativeBridge.nativeSetSymmetry(x, y, z, p, ox, oy, oz) }
    }

    // ---- Vista ----
    fun updateShading(lit: Boolean = this.lit, pixelPerfect: Boolean = this.pixelPerfect) {
        this.lit = lit
        this.pixelPerfect = pixelPerfect
        pushShading()
    }

    private fun pushShading() {
        val l = lit
        val p = pixelPerfect
        glView?.runGl { NativeBridge.nativeSetShading(l, p) }
    }

    fun setViewPreset(preset: Int) {
        glView?.runGl { NativeBridge.nativeSetView(preset) }
    }

    fun frameModel() {
        glView?.runGl { NativeBridge.nativeFrame() }
    }

    fun clearTexture() {
        glView?.runGl { NativeBridge.nativeClearTexture() }
    }

    // ---- Ajustes e tutorial ----
    fun updateAdvanced(on: Boolean) {
        advanced = on
        prefs.edit().putBoolean(KEY_ADVANCED, on).apply()
    }

    fun openTutorial() {
        showTutorial = true
    }

    fun closeTutorial() {
        showTutorial = false
        prefs.edit().putBoolean(KEY_TUTORIAL_SEEN, true).apply()
    }

    // ---- Abrir modelo ----
    fun onModelPicked(uri: Uri) {
        pendingUri = uri
    }

    fun cancelPending() {
        pendingUri = null
    }

    fun confirmOpen(texSize: Int) {
        val uri = pendingUri ?: return
        pendingUri = null
        val previous = model
        model = ModelState.Loading
        viewModelScope.launch {
            val ctx = getApplication<Application>()
            val result: Result<Int> = withContext(Dispatchers.Default) {
                try {
                    val size = querySize(uri)
                    if (size > MAX_FILE_BYTES) {
                        return@withContext Result.failure(FileTooBig())
                    }
                    val bytes = ctx.contentResolver.openInputStream(uri)?.use { it.readBytes() }
                        ?: return@withContext Result.failure(java.io.IOException("sem fluxo"))
                    Result.success(NativeBridge.nativeLoadObj(bytes, texSize))
                } catch (e: OutOfMemoryError) {
                    Result.failure(e)
                } catch (e: Exception) {
                    Result.failure(e)
                }
            }
            val code = result.getOrNull()
            when {
                code == 0 -> {
                    val i = NativeBridge.nativeLastInfo()
                    val info = ModelInfo(i[0], i[1], i[2], i[3] == 1, i[4] == 1)
                    model = ModelState.Ready(info)
                    glView?.runGl { NativeBridge.nativeFrame() }
                    val base = str(R.string.loaded_info, info.triangles, info.texSize)
                    showMessage(if (info.uvGenerated) base + "\n" + str(R.string.uv_generated_notice) else base)
                }

                else -> {
                    model = if (previous is ModelState.Loading) ModelState.Empty else previous
                    val ex = result.exceptionOrNull()
                    showMessage(
                        when {
                            ex is OutOfMemoryError -> str(R.string.err_memory)
                            ex is FileTooBig -> str(R.string.err_file_too_big, MAX_FILE_BYTES / (1024 * 1024))
                            ex != null -> str(R.string.err_read)
                            code == 2 -> str(R.string.err_no_tris)
                            code == 3 -> str(R.string.err_too_big, MAX_TRIANGLES_THOUSANDS)
                            else -> str(R.string.err_invalid)
                        },
                    )
                }
            }
        }
    }

    private class FileTooBig : Exception()

    private fun querySize(uri: Uri): Long {
        val ctx = getApplication<Application>()
        return try {
            ctx.contentResolver.openAssetFileDescriptor(uri, "r")?.use { it.length } ?: -1L
        } catch (e: Exception) {
            -1L
        }
    }

    // ---- Exportar ----
    fun exportTo(uri: Uri) {
        val view = glView
        if (model !is ModelState.Ready || view == null) {
            showMessage(str(R.string.export_no_model))
            return
        }
        viewModelScope.launch {
            val ctx = getApplication<Application>()
            val tmp = File(ctx.cacheDir, "export.png")
            val code = try {
                view.callGl { NativeBridge.nativeExportPng(tmp.absolutePath) }
            } catch (e: Exception) {
                -1
            }
            if (code != 0) {
                showMessage(str(R.string.export_fail))
                return@launch
            }
            val ok = withContext(Dispatchers.IO) {
                runCatching {
                    ctx.contentResolver.openOutputStream(uri, "wt")!!.use { out ->
                        tmp.inputStream().use { it.copyTo(out) }
                    }
                    tmp.delete()
                }.isSuccess
            }
            showMessage(str(if (ok) R.string.export_ok else R.string.export_fail))
        }
    }

    companion object {
        private const val KEY_ADVANCED = "advanced"
        private const val KEY_TUTORIAL_SEEN = "tutorial_seen"
        private const val KEY_HISTORY = "color_history"
        private const val HISTORY_SIZE = 12
        private const val MAX_FILE_BYTES = 120L * 1024 * 1024
        private const val MAX_TRIANGLES_THOUSANDS = 400
    }
}
