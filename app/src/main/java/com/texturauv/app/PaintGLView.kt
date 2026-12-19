package com.texturauv.app

import android.content.Context
import android.opengl.GLSurfaceView
import android.view.MotionEvent
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.coroutines.resume
import kotlin.coroutines.resumeWithException
import kotlin.math.hypot
import kotlinx.coroutines.suspendCancellableCoroutine

/**
 * Viewport 3D (OpenGL ES 3). Cuida dos gestos:
 *  - 1 dedo: pinta (ou gira, se a ferramenta for "Mover");
 *  - 2 dedos: gira (arrastar) e dá zoom (pinça);
 *  - 3 dedos: move a câmera (pan).
 *
 * O primeiro dedo só começa a pintar depois de [COMMIT_DELAY_MS]; se um segundo dedo
 * chegar nesse intervalo, o toque é descartado (era o início de um gesto de 2 dedos). Assim
 * os gestos de câmera nunca deixam uma mancha acidental.
 */
class PaintGLView(context: Context) : GLSurfaceView(context) {

    enum class Tool { PAINT, ERASE, NAVIGATE }

    @Volatile
    var tool: Tool = Tool.PAINT

    /** Chamado (na thread de UI) quando um traço realmente começa. */
    var onStrokeStarted: (() -> Unit)? = null

    private enum class Mode { NONE, PENDING, STROKING, ORBIT_1, MULTI, IGNORE }

    private var mode = Mode.NONE
    private val pending = ArrayList<Float>()
    private var downTime = 0L
    private var lastX = 0f
    private var lastY = 0f
    private var prevCx = 0f
    private var prevCy = 0f
    private var prevSpan = 0f
    private var prevCount = 0

    private val renderer = object : Renderer {
        override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) = NativeBridge.nativeSurfaceCreated()
        override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) = NativeBridge.nativeSurfaceChanged(width, height)
        override fun onDrawFrame(gl: GL10?) = NativeBridge.nativeDrawFrame()
    }

    init {
        setEGLContextClientVersion(3)
        setEGLConfigChooser(8, 8, 8, 8, 24, 0)
        // Mantém o contexto GL (e a textura pintada) ao ir para segundo plano, quando o aparelho deixa.
        // Se o contexto for perdido mesmo assim, o motor restaura a pintura do autosave.
        setPreserveEGLContextOnPause(true)
        setRenderer(renderer)
        renderMode = RENDERMODE_WHEN_DIRTY
    }

    /** Executa [block] na thread GL e pede um novo quadro. */
    fun runGl(block: () -> Unit) {
        queueEvent {
            block()
            requestRender()
        }
    }

    /** Executa [block] na thread GL e devolve o resultado (suspende, sem bloquear a UI). */
    suspend fun <T> callGl(block: () -> T): T = suspendCancellableCoroutine { cont ->
        queueEvent {
            try {
                cont.resume(block())
            } catch (t: Throwable) {
                cont.resumeWithException(t)
            }
        }
        requestRender()
    }

    private fun sendStroke(phase: Int, pts: FloatArray?) = runGl { NativeBridge.nativeStroke(phase, pts) }

    private fun collectPoints(e: MotionEvent): FloatArray {
        val n = e.historySize
        val out = FloatArray((n + 1) * 2)
        for (h in 0 until n) {
            out[h * 2] = e.getHistoricalX(0, h)
            out[h * 2 + 1] = e.getHistoricalY(0, h)
        }
        out[n * 2] = e.getX(0)
        out[n * 2 + 1] = e.getY(0)
        return out
    }

    private fun resetMultiBaseline(e: MotionEvent, skipIndex: Int) {
        var cx = 0f
        var cy = 0f
        var n = 0
        for (i in 0 until e.pointerCount) {
            if (i == skipIndex) continue
            cx += e.getX(i)
            cy += e.getY(i)
            n++
        }
        if (n == 0) return
        cx /= n
        cy /= n
        var span = 0f
        for (i in 0 until e.pointerCount) {
            if (i == skipIndex) continue
            span += hypot(e.getX(i) - cx, e.getY(i) - cy)
        }
        prevCx = cx
        prevCy = cy
        prevSpan = span / n
        prevCount = n
    }

    private fun handleMulti(e: MotionEvent) {
        val n = e.pointerCount
        if (n != prevCount) {
            resetMultiBaseline(e, -1)
            return
        }
        var cx = 0f
        var cy = 0f
        for (i in 0 until n) {
            cx += e.getX(i)
            cy += e.getY(i)
        }
        cx /= n
        cy /= n
        var span = 0f
        for (i in 0 until n) span += hypot(e.getX(i) - cx, e.getY(i) - cy)
        span /= n
        val dx = cx - prevCx
        val dy = cy - prevCy
        val oldSpan = prevSpan  // cópia: o bloco abaixo roda depois, na thread GL
        if (n == 2) {
            runGl {
                NativeBridge.nativeOrbit(dx, dy)
                if (oldSpan > 8f && span > 8f) NativeBridge.nativeZoom(oldSpan / span)
            }
        } else {
            runGl { NativeBridge.nativePan(dx, dy) }
        }
        prevCx = cx
        prevCy = cy
        prevSpan = span
    }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                pending.clear()
                downTime = e.eventTime
                lastX = e.x
                lastY = e.y
                if (tool == Tool.NAVIGATE) {
                    mode = Mode.ORBIT_1
                } else {
                    mode = Mode.PENDING
                    pending.add(e.x)
                    pending.add(e.y)
                }
            }

            MotionEvent.ACTION_POINTER_DOWN -> {
                if (mode == Mode.STROKING) sendStroke(2, null)
                pending.clear()
                mode = Mode.MULTI
                resetMultiBaseline(e, -1)
            }

            MotionEvent.ACTION_MOVE -> when (mode) {
                Mode.PENDING -> {
                    val pts = collectPoints(e)
                    for (v in pts) pending.add(v)
                    if (e.eventTime - downTime >= COMMIT_DELAY_MS) {
                        sendStroke(0, pending.toFloatArray())
                        pending.clear()
                        mode = Mode.STROKING
                        onStrokeStarted?.invoke()
                    }
                }

                Mode.STROKING -> sendStroke(1, collectPoints(e))

                Mode.ORBIT_1 -> {
                    val dx = e.x - lastX
                    val dy = e.y - lastY
                    lastX = e.x
                    lastY = e.y
                    runGl { NativeBridge.nativeOrbit(dx, dy) }
                }

                Mode.MULTI -> handleMulti(e)
                else -> Unit
            }

            MotionEvent.ACTION_POINTER_UP -> {
                if (mode == Mode.MULTI) {
                    val remaining = e.pointerCount - 1
                    if (remaining >= 2) resetMultiBaseline(e, e.actionIndex) else mode = Mode.IGNORE
                }
            }

            MotionEvent.ACTION_UP -> {
                when (mode) {
                    Mode.PENDING -> {
                        // Toque rápido: um único carimbo.
                        pending.add(e.x)
                        pending.add(e.y)
                        sendStroke(0, pending.toFloatArray())
                        sendStroke(2, null)
                        onStrokeStarted?.invoke()
                    }

                    Mode.STROKING -> sendStroke(2, collectPoints(e))
                    else -> Unit
                }
                pending.clear()
                mode = Mode.NONE
            }

            MotionEvent.ACTION_CANCEL -> {
                if (mode == Mode.STROKING) sendStroke(2, null)
                pending.clear()
                mode = Mode.NONE
            }
        }
        return true
    }

    companion object {
        const val COMMIT_DELAY_MS = 70L
    }
}
