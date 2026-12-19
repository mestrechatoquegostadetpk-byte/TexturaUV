package com.texturauv.app

/**
 * Ponte para o motor C++ (libtexturauv.so).
 *
 * Regra de threads: tudo que mexe em GL ou no estado do motor DEVE rodar na thread GL
 * (use [PaintGLView.runGl] / [PaintGLView.callGl]). A exceção é [nativeLoadObj], pesado,
 * que roda em thread de fundo e entrega o resultado ao motor com segurança.
 */
object NativeBridge {
    init {
        System.loadLibrary("texturauv")
    }

    // Ciclo de vida
    external fun nativeCreate(autosavePath: String)

    // Modelo (thread de fundo). Retorna 0 = ok, 1 = inválido, 2 = sem triângulos, 3 = grande demais.
    external fun nativeLoadObj(data: ByteArray, texSize: Int): Int

    /** [triângulos, vértices, tamanho da textura, temUV (0/1), uvGerada (0/1)] do último modelo. */
    external fun nativeLastInfo(): IntArray

    // Renderer (thread GL)
    external fun nativeSurfaceCreated()
    external fun nativeSurfaceChanged(width: Int, height: Int)
    external fun nativeDrawFrame()

    // Câmera (thread GL)
    external fun nativeOrbit(dx: Float, dy: Float)
    external fun nativePan(dx: Float, dy: Float)
    external fun nativeZoom(factor: Float)
    external fun nativeSetView(preset: Int)
    external fun nativeFrame()

    // Configurações (thread GL)
    external fun nativeSetBrush(
        r: Float, g: Float, b: Float,
        sizePx: Float, opacity: Float, hardness: Float, erase: Boolean,
    )

    external fun nativeSetSymmetry(
        x: Boolean, y: Boolean, z: Boolean, showPlane: Boolean,
        originX: Float, originY: Float, originZ: Float,
    )

    external fun nativeSetShading(lit: Boolean, pixelPerfect: Boolean)

    /** phase: 0 = início do traço, 1 = movimento, 2 = fim. points = pares (x, y) em pixels. */
    external fun nativeStroke(phase: Int, points: FloatArray?)

    // Arquivos (thread GL)
    external fun nativeExportPng(path: String): Int
    external fun nativeAutosave(): Boolean
    external fun nativeClearTexture()
}
