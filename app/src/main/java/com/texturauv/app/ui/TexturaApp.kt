package com.texturauv.app.ui

import android.content.res.Configuration
import android.widget.Toast
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideInVertically
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.slideOutVertically
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Brush
import androidx.compose.material.icons.filled.CenterFocusStrong
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.FileDownload
import androidx.compose.material.icons.filled.Flip
import androidx.compose.material.icons.filled.FolderOpen
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.OpenWith
import androidx.compose.material.icons.filled.Palette
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Visibility
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import com.texturauv.app.PaintGLView
import com.texturauv.app.PaintViewModel
import com.texturauv.app.R
import kotlinx.coroutines.delay
import kotlin.math.roundToInt

private enum class Panel { NONE, COLOR, BRUSH, SYMMETRY, VIEW }

private val AppColors = darkColorScheme(
    primary = Color(0xFF8AA4FF),
    onPrimary = Color(0xFF0B1B55),
    secondary = Color(0xFFFFB4A8),
    background = Color(0xFF15171A),
    surface = Color(0xFF1F2328),
    onSurface = Color(0xFFE6E8EB),
    surfaceVariant = Color(0xFF2B3036),
    onSurfaceVariant = Color(0xFFC3C7CD),
)

@Composable
fun TexturaApp(vm: PaintViewModel, glView: PaintGLView) {
    MaterialTheme(colorScheme = AppColors) {
        val openLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
            if (uri != null) vm.onModelPicked(uri)
        }
        val exportLauncher = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("image/png")) { uri ->
            if (uri != null) vm.exportTo(uri)
        }
        var panel by remember { mutableStateOf(Panel.NONE) }
        var showSettings by remember { mutableStateOf(false) }
        var confirmClear by remember { mutableStateOf(false) }
        val landscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE
        val hasModel = vm.model is PaintViewModel.ModelState.Ready

        Box(Modifier.fillMaxSize().background(Color(0xFF262A2E))) {
            AndroidView(factory = { glView }, modifier = Modifier.fillMaxSize())

            Box(Modifier.fillMaxSize().safeDrawingPadding()) {
                // ---- Barra superior ----
                Row(
                    Modifier.align(Alignment.TopStart).padding(8.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    RoundIconButton(Icons.Filled.FolderOpen, stringResource(R.string.action_open)) {
                        openLauncher.launch(arrayOf("*/*"))
                    }
                    RoundIconButton(Icons.Filled.FileDownload, stringResource(R.string.action_export)) {
                        if (hasModel) exportLauncher.launch("textura.png") else vm.showMessage(
                            glView.context.getString(R.string.export_no_model),
                        )
                    }
                }
                Row(
                    Modifier.align(Alignment.TopEnd).padding(8.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    RoundIconButton(Icons.Filled.Info, stringResource(R.string.action_help)) { vm.openTutorial() }
                    RoundIconButton(Icons.Filled.Settings, stringResource(R.string.action_settings)) { showSettings = true }
                }

                // ---- Estados: vazio / carregando ----
                when (vm.model) {
                    is PaintViewModel.ModelState.Empty -> EmptyCard(
                        onOpen = { openLauncher.launch(arrayOf("*/*")) },
                        modifier = Modifier.align(Alignment.Center),
                    )

                    is PaintViewModel.ModelState.Loading -> Surface(
                        modifier = Modifier.align(Alignment.Center),
                        shape = RoundedCornerShape(16.dp),
                        color = MaterialTheme.colorScheme.surface.copy(alpha = 0.92f),
                    ) {
                        Row(Modifier.padding(20.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                            CircularProgressIndicator(Modifier.size(28.dp))
                            Text(stringResource(R.string.loading))
                        }
                    }

                    else -> Unit
                }

                // ---- Mensagem temporária ----
                val msg = vm.message
                LaunchedEffect(msg) {
                    if (msg != null) {
                        delay(if (msg.length > 80) 7000 else 3500)
                        vm.clearMessage()
                    }
                }
                AnimatedVisibility(
                    visible = msg != null,
                    enter = fadeIn(),
                    exit = fadeOut(),
                    modifier = Modifier.align(Alignment.TopCenter).padding(top = 64.dp, start = 16.dp, end = 16.dp),
                ) {
                    Surface(
                        shape = RoundedCornerShape(12.dp),
                        color = MaterialTheme.colorScheme.surfaceVariant,
                        shadowElevation = 6.dp,
                        onClick = { vm.clearMessage() },
                    ) {
                        Text(msg ?: "", Modifier.padding(horizontal = 16.dp, vertical = 12.dp).widthIn(max = 420.dp), textAlign = TextAlign.Center)
                    }
                }

                // ---- Painel ----
                val panelModifier = if (landscape) {
                    Modifier.align(Alignment.CenterEnd).padding(end = 80.dp).widthIn(max = 340.dp)
                } else {
                    Modifier.align(Alignment.BottomCenter).padding(bottom = 76.dp).widthIn(max = 520.dp)
                }
                AnimatedVisibility(
                    visible = panel != Panel.NONE,
                    enter = if (landscape) slideInHorizontally { it } + fadeIn() else slideInVertically { it } + fadeIn(),
                    exit = if (landscape) slideOutHorizontally { it } + fadeOut() else slideOutVertically { it } + fadeOut(),
                    modifier = panelModifier,
                ) {
                    Surface(
                        shape = RoundedCornerShape(20.dp),
                        color = MaterialTheme.colorScheme.surface.copy(alpha = 0.96f),
                        shadowElevation = 12.dp,
                    ) {
                        Column(
                            Modifier
                                .padding(16.dp)
                                .heightIn(max = if (landscape) 320.dp else 420.dp)
                                .verticalScroll(rememberScrollState()),
                        ) {
                            when (panel) {
                                Panel.COLOR -> ColorPicker(
                                    color = vm.color,
                                    history = vm.colorHistory,
                                    advanced = vm.advanced,
                                    onColor = vm::updateColor,
                                    onCommit = vm::commitColorToHistory,
                                )

                                Panel.BRUSH -> BrushPanel(vm)
                                Panel.SYMMETRY -> SymmetryPanel(vm)
                                Panel.VIEW -> ViewPanel(vm, onClear = { confirmClear = true })
                                Panel.NONE -> Unit
                            }
                        }
                    }
                }

                // ---- Barra de ferramentas ----
                val toolbarItems: @Composable () -> Unit = {
                    val ctx = LocalContext.current
                    fun tip(id: Int) = Toast.makeText(ctx, ctx.getString(id), Toast.LENGTH_SHORT).show()

                    ToolButton(Icons.Filled.Brush, stringResource(R.string.tool_paint), vm.tool == PaintGLView.Tool.PAINT, { tip(R.string.tip_paint) }) {
                        vm.selectTool(PaintGLView.Tool.PAINT)
                    }
                    ToolButton(null, stringResource(R.string.tool_erase), vm.tool == PaintGLView.Tool.ERASE, { tip(R.string.tip_erase) }, customIcon = { EraserIcon(it) }) {
                        vm.selectTool(PaintGLView.Tool.ERASE)
                    }
                    ToolButton(Icons.Filled.OpenWith, stringResource(R.string.tool_navigate), vm.tool == PaintGLView.Tool.NAVIGATE, { tip(R.string.tip_navigate) }) {
                        vm.selectTool(PaintGLView.Tool.NAVIGATE)
                    }
                    ToolButton(null, stringResource(R.string.tool_color), panel == Panel.COLOR, { tip(R.string.tip_color) }, customIcon = { ColorDot(Color(vm.color)) }) {
                        panel = if (panel == Panel.COLOR) Panel.NONE else Panel.COLOR
                    }
                    ToolButton(Icons.Filled.Palette, stringResource(R.string.tool_brush), panel == Panel.BRUSH, { tip(R.string.tip_brush) }) {
                        panel = if (panel == Panel.BRUSH) Panel.NONE else Panel.BRUSH
                    }
                    ToolButton(Icons.Filled.Flip, stringResource(R.string.tool_symmetry), panel == Panel.SYMMETRY || vm.symX || vm.symY || vm.symZ, { tip(R.string.tip_symmetry) }) {
                        panel = if (panel == Panel.SYMMETRY) Panel.NONE else Panel.SYMMETRY
                    }
                    ToolButton(Icons.Filled.Visibility, stringResource(R.string.tool_view), panel == Panel.VIEW, { tip(R.string.tip_view) }) {
                        panel = if (panel == Panel.VIEW) Panel.NONE else Panel.VIEW
                    }
                }
                Surface(
                    modifier = if (landscape) Modifier.align(Alignment.CenterEnd).padding(end = 4.dp) else Modifier.align(Alignment.BottomCenter).padding(bottom = 4.dp),
                    shape = RoundedCornerShape(24.dp),
                    color = MaterialTheme.colorScheme.surface.copy(alpha = 0.94f),
                    shadowElevation = 8.dp,
                ) {
                    if (landscape) {
                        Column(
                            Modifier.padding(6.dp).heightIn(max = 340.dp).verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(2.dp),
                            horizontalAlignment = Alignment.CenterHorizontally,
                        ) { toolbarItems() }
                    } else {
                        Row(
                            Modifier.padding(horizontal = 6.dp, vertical = 4.dp),
                            horizontalArrangement = Arrangement.spacedBy(2.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) { toolbarItems() }
                    }
                }
            }
        }

        // ---- Diálogos ----
        vm.pendingUri?.let { ResolutionDialog(onCancel = vm::cancelPending, onConfirm = vm::confirmOpen) }
        if (vm.showTutorial) TutorialDialog(onClose = vm::closeTutorial)
        if (showSettings) SettingsDialog(vm, onClose = { showSettings = false })
        if (confirmClear) {
            AlertDialog(
                onDismissRequest = { confirmClear = false },
                title = { Text(stringResource(R.string.clear_confirm_title)) },
                text = { Text(stringResource(R.string.clear_confirm_body)) },
                confirmButton = {
                    TextButton(onClick = { vm.clearTexture(); confirmClear = false }) { Text(stringResource(R.string.clear_texture)) }
                },
                dismissButton = { TextButton(onClick = { confirmClear = false }) { Text(stringResource(R.string.cancel)) } },
            )
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Componentes
// ---------------------------------------------------------------------------------------------

@Composable
private fun RoundIconButton(icon: ImageVector, description: String, onClick: () -> Unit) {
    Surface(shape = CircleShape, color = MaterialTheme.colorScheme.surface.copy(alpha = 0.9f), shadowElevation = 4.dp) {
        IconButton(onClick = onClick, modifier = Modifier.size(48.dp)) {
            Icon(icon, contentDescription = description)
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun ToolButton(
    icon: ImageVector?,
    label: String,
    selected: Boolean,
    onLongPress: () -> Unit,
    customIcon: (@Composable (Color) -> Unit)? = null,
    onClick: () -> Unit,
) {
    val tint = if (selected) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface
    Column(
        Modifier
            .size(width = 56.dp, height = 56.dp)
            .background(if (selected) MaterialTheme.colorScheme.primary.copy(alpha = 0.16f) else Color.Transparent, RoundedCornerShape(16.dp))
            .combinedClickable(onClick = onClick, onLongClick = onLongPress),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        if (customIcon != null) customIcon(tint) else if (icon != null) Icon(icon, contentDescription = label, tint = tint, modifier = Modifier.size(24.dp))
        Text(label, style = MaterialTheme.typography.labelSmall, color = tint, maxLines = 1)
    }
}

@Composable
private fun ColorDot(color: Color) {
    Box(
        Modifier
            .size(24.dp)
            .background(color, CircleShape)
            .border(2.dp, Color.White.copy(alpha = 0.85f), CircleShape),
    )
}

@Composable
private fun EraserIcon(tint: Color) {
    androidx.compose.foundation.Canvas(Modifier.size(24.dp).rotate(-35f)) {
        val w = size.width * 0.78f
        val h = size.height * 0.46f
        val tl = Offset((size.width - w) / 2f, (size.height - h) / 2f)
        drawRoundRect(tint.copy(alpha = 0.45f), tl, Size(w, h), CornerRadius(4f, 4f))
        drawRoundRect(tint, tl, Size(w * 0.45f, h), CornerRadius(4f, 4f))
    }
}

@Composable
private fun EmptyCard(onOpen: () -> Unit, modifier: Modifier = Modifier) {
    Surface(modifier = modifier.padding(24.dp).widthIn(max = 360.dp), shape = RoundedCornerShape(24.dp), color = MaterialTheme.colorScheme.surface.copy(alpha = 0.94f), shadowElevation = 8.dp) {
        Column(Modifier.padding(24.dp), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text(stringResource(R.string.empty_title), style = MaterialTheme.typography.titleLarge)
            Text(stringResource(R.string.empty_body), textAlign = TextAlign.Center, color = MaterialTheme.colorScheme.onSurfaceVariant)
            Button(onClick = onOpen, modifier = Modifier.heightIn(min = 48.dp)) { Text(stringResource(R.string.empty_button)) }
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Painéis
// ---------------------------------------------------------------------------------------------

@Composable
private fun BrushPanel(vm: PaintViewModel) {
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(stringResource(R.string.brush_size, vm.sizePx.roundToInt()))
        Slider(value = vm.sizePx, onValueChange = vm::updateSize, valueRange = 4f..240f)
        Text(stringResource(R.string.brush_opacity, (vm.opacity * 100).roundToInt()))
        Slider(value = vm.opacity, onValueChange = vm::updateOpacity, valueRange = 0.05f..1f)
        if (vm.advanced) {
            Text(stringResource(R.string.brush_hardness, (vm.hardness * 100).roundToInt()))
            Slider(value = vm.hardness, onValueChange = vm::updateHardness, valueRange = 0f..1f)
        }
    }
}

@Composable
private fun SwitchRow(label: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    Row(
        Modifier.fillMaxWidth().heightIn(min = 48.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween,
    ) {
        Text(label, Modifier.weight(1f).padding(end = 12.dp))
        Switch(checked = checked, onCheckedChange = onChange)
    }
}

@Composable
private fun SymmetryPanel(vm: PaintViewModel) {
    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Text(stringResource(R.string.sym_hint), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        SwitchRow(stringResource(R.string.sym_x), vm.symX) { vm.updateSymmetry(x = it) }
        SwitchRow(stringResource(R.string.sym_y), vm.symY) { vm.updateSymmetry(y = it) }
        SwitchRow(stringResource(R.string.sym_z), vm.symZ) { vm.updateSymmetry(z = it) }
        SwitchRow(stringResource(R.string.sym_show), vm.showPlane) { vm.updateSymmetry(plane = it) }
        if (vm.advanced) {
            if (vm.symX) {
                Text(stringResource(R.string.sym_origin, "X: " + "%.2f".format(vm.originX)))
                Slider(value = vm.originX, onValueChange = { vm.updateSymmetry(ox = it) }, valueRange = -1f..1f)
            }
            if (vm.symY) {
                Text(stringResource(R.string.sym_origin, "Y: " + "%.2f".format(vm.originY)))
                Slider(value = vm.originY, onValueChange = { vm.updateSymmetry(oy = it) }, valueRange = -1f..1f)
            }
            if (vm.symZ) {
                Text(stringResource(R.string.sym_origin, "Z: " + "%.2f".format(vm.originZ)))
                Slider(value = vm.originZ, onValueChange = { vm.updateSymmetry(oz = it) }, valueRange = -1f..1f)
            }
        }
    }
}

@Composable
private fun ViewPanel(vm: PaintViewModel, onClear: () -> Unit) {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Text(stringResource(R.string.view_lighting), style = MaterialTheme.typography.titleSmall)
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            FilterChip(selected = vm.lit, onClick = { vm.updateShading(lit = true) }, label = { Text(stringResource(R.string.view_lit)) })
            FilterChip(selected = !vm.lit, onClick = { vm.updateShading(lit = false) }, label = { Text(stringResource(R.string.view_flat)) })
        }
        if (vm.advanced) SwitchRow(stringResource(R.string.view_pixel), vm.pixelPerfect) { vm.updateShading(pixelPerfect = it) }

        Text(stringResource(R.string.view_presets), style = MaterialTheme.typography.titleSmall)
        val presets = listOf(
            R.string.view_front to 0, R.string.view_back to 1, R.string.view_right to 2,
            R.string.view_left to 3, R.string.view_top to 4, R.string.view_bottom to 5,
        )
        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            for (row in presets.chunked(3)) {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    for ((label, id) in row) {
                        OutlinedButton(onClick = { vm.setViewPreset(id) }, modifier = Modifier.heightIn(min = 48.dp)) { Text(stringResource(label)) }
                    }
                }
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = vm::frameModel, modifier = Modifier.heightIn(min = 48.dp)) {
                Icon(Icons.Filled.CenterFocusStrong, contentDescription = null, modifier = Modifier.size(18.dp))
                Text(stringResource(R.string.view_frame), Modifier.padding(start = 6.dp))
            }
            OutlinedButton(onClick = onClear, modifier = Modifier.heightIn(min = 48.dp)) {
                Icon(Icons.Filled.Delete, contentDescription = null, modifier = Modifier.size(18.dp))
                Text(stringResource(R.string.clear_texture), Modifier.padding(start = 6.dp))
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Diálogos
// ---------------------------------------------------------------------------------------------

@Composable
private fun ResolutionDialog(onCancel: () -> Unit, onConfirm: (Int) -> Unit) {
    var selected by remember { mutableIntStateOf(1024) }
    val options = listOf(
        512 to R.string.res_512,
        1024 to R.string.res_1024,
        2048 to R.string.res_2048,
        4096 to R.string.res_4096,
    )
    AlertDialog(
        onDismissRequest = onCancel,
        title = { Text(stringResource(R.string.res_title)) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Text(stringResource(R.string.res_body), color = MaterialTheme.colorScheme.onSurfaceVariant)
                for ((size, label) in options) {
                    Row(
                        Modifier.fillMaxWidth().heightIn(min = 48.dp).combinedClickableNoRipple { selected = size },
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        RadioButton(selected = selected == size, onClick = { selected = size })
                        Text(stringResource(label))
                    }
                }
                if (selected == 4096) Text(stringResource(R.string.res_4096_warn), color = MaterialTheme.colorScheme.secondary, style = MaterialTheme.typography.bodySmall)
            }
        },
        confirmButton = { TextButton(onClick = { onConfirm(selected) }) { Text(stringResource(R.string.res_confirm)) } },
        dismissButton = { TextButton(onClick = onCancel) { Text(stringResource(R.string.cancel)) } },
    )
}

@OptIn(ExperimentalFoundationApi::class)
private fun Modifier.combinedClickableNoRipple(onClick: () -> Unit): Modifier = this.combinedClickable(onClick = onClick)

@Composable
private fun SettingsDialog(vm: PaintViewModel, onClose: () -> Unit) {
    AlertDialog(
        onDismissRequest = onClose,
        title = { Text(stringResource(R.string.settings_title)) },
        text = {
            Column {
                SwitchRow(stringResource(R.string.mode_advanced), vm.advanced) { vm.updateAdvanced(it) }
                Text(stringResource(R.string.mode_hint), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        },
        confirmButton = { TextButton(onClick = onClose) { Text(stringResource(R.string.ok)) } },
    )
}

@Composable
private fun TutorialDialog(onClose: () -> Unit) {
    val steps = listOf(R.string.tutorial_1, R.string.tutorial_2, R.string.tutorial_3, R.string.tutorial_4, R.string.tutorial_5)
    var index by remember { mutableIntStateOf(0) }
    val last = index == steps.lastIndex
    AlertDialog(
        onDismissRequest = onClose,
        title = { Text(stringResource(R.string.tutorial_title)) },
        text = { Text(stringResource(steps[index]), style = MaterialTheme.typography.bodyLarge, modifier = Modifier.heightIn(min = 96.dp)) },
        confirmButton = {
            TextButton(onClick = { if (last) onClose() else index++ }) {
                Text(stringResource(if (last) R.string.tutorial_done else R.string.tutorial_next))
            }
        },
        dismissButton = { TextButton(onClick = onClose) { Icon(Icons.Filled.Close, contentDescription = stringResource(R.string.action_close)) } },
    )
}
