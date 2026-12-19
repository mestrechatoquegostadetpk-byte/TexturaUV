package com.texturauv.app

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.viewModels
import com.texturauv.app.ui.TexturaApp
import java.io.File

class MainActivity : ComponentActivity() {

    private val vm: PaintViewModel by viewModels()
    private lateinit var glView: PaintGLView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        // Arquivo onde o motor guarda a pintura ao ir para segundo plano (restauro se o contexto GL se perder).
        NativeBridge.nativeCreate(File(filesDir, "autosave.raw").absolutePath)
        glView = PaintGLView(this)
        vm.attach(glView)
        setContent { TexturaApp(vm, glView) }
    }

    override fun onResume() {
        super.onResume()
        glView.onResume()
    }

    override fun onPause() {
        // O evento é enfileirado ANTES de pausar a thread GL, então roda antes do contexto sair de cena.
        glView.queueEvent { NativeBridge.nativeAutosave() }
        glView.onPause()
        super.onPause()
    }

    override fun onDestroy() {
        vm.detach(glView)
        super.onDestroy()
    }
}
