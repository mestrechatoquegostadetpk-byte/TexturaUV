package com.texturauv.app.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.PointerInputChange
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.texturauv.app.R
import kotlin.math.atan2
import kotlin.math.hypot
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sqrt

private val PALETTE = listOf(
    0xFF000000, 0xFF424242, 0xFF9E9E9E, 0xFFFFFFFF,
    0xFFE53935, 0xFFFF7043, 0xFFFFB300, 0xFFFDD835,
    0xFF7CB342, 0xFF2E7D32, 0xFF00ACC1, 0xFF1E88E5,
    0xFF3949AB, 0xFF8E24AA, 0xFFD81B60, 0xFF6D4C41,
).map { it.toInt() }

private fun hsvToArgb(h: Float, s: Float, v: Float): Int =
    android.graphics.Color.HSVToColor(floatArrayOf(h.coerceIn(0f, 360f), s.coerceIn(0f, 1f), v.coerceIn(0f, 1f)))

/**
 * Seletor de cor: roda de matiz + quadrado de saturação/brilho, sliders HSV e RGB, código hex,
 * paleta e histórico. Trabalha com cores ARGB opacas (a opacidade é um controle do pincel).
 */
@Composable
fun ColorPicker(
    color: Int,
    history: List<Int>,
    advanced: Boolean,
    onColor: (Int) -> Unit,
    onCommit: () -> Unit,
) {
    var h by remember { mutableFloatStateOf(0f) }
    var s by remember { mutableFloatStateOf(1f) }
    var v by remember { mutableFloatStateOf(1f) }
    var hex by remember { mutableStateOf("") }

    // Sincroniza com mudanças externas (paleta, histórico, hex) sem perder o matiz quando s ou v = 0.
    LaunchedEffect(color) {
        if (hsvToArgb(h, s, v) != color) {
            val hsv = FloatArray(3)
            android.graphics.Color.colorToHSV(color, hsv)
            if (hsv[1] > 0.001f && hsv[2] > 0.001f) h = hsv[0]
            s = hsv[1]
            v = hsv[2]
        }
        hex = "%06X".format(color and 0xFFFFFF)
    }

    fun emitHsv() = onColor(hsvToArgb(h, s, v))

    fun emitRgb(r: Int, g: Int, b: Int) {
        val c = (0xFF shl 24) or (r.coerceIn(0, 255) shl 16) or (g.coerceIn(0, 255) shl 8) or b.coerceIn(0, 255)
        onColor(c)
    }

    val r = (color shr 16) and 0xFF
    val g = (color shr 8) and 0xFF
    val b = color and 0xFF

    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        HueSvWheel(
            h = h, s = s, v = v,
            onChange = { nh, ns, nv ->
                h = nh; s = ns; v = nv
                emitHsv()
            },
            onEnd = onCommit,
            modifier = Modifier
                .align(Alignment.CenterHorizontally)
                .size(220.dp),
        )

        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Box(
                Modifier
                    .size(44.dp)
                    .background(Color(color), RoundedCornerShape(8.dp))
                    .border(1.dp, Color.White.copy(alpha = 0.5f), RoundedCornerShape(8.dp)),
            )
            OutlinedTextField(
                value = hex,
                onValueChange = { t ->
                    val clean = t.uppercase().filter { it in "0123456789ABCDEF" }.take(6)
                    hex = clean
                    if (clean.length == 6) {
                        onColor((0xFF shl 24) or clean.toInt(16))
                        onCommit()
                    }
                },
                label = { Text(stringResource(R.string.color_hex)) },
                prefix = { Text("#") },
                singleLine = true,
                modifier = Modifier.weight(1f),
            )
        }

        Swatches(title = stringResource(R.string.color_palette), colors = PALETTE, current = color) {
            onColor(it)
            onCommit()
        }
        if (history.isNotEmpty()) {
            Swatches(title = stringResource(R.string.color_history), colors = history, current = color) {
                onColor(it)
                onCommit()
            }
        }

        LabeledSlider(stringResource(R.string.color_h), h, 0f, 360f, { h = it; emitHsv() }, onCommit)
        LabeledSlider(stringResource(R.string.color_s), s * 100f, 0f, 100f, { s = it / 100f; emitHsv() }, onCommit)
        LabeledSlider(stringResource(R.string.color_v), v * 100f, 0f, 100f, { v = it / 100f; emitHsv() }, onCommit)
        if (advanced) {
            LabeledSlider(stringResource(R.string.color_r), r.toFloat(), 0f, 255f, { emitRgb(it.roundToInt(), g, b) }, onCommit)
            LabeledSlider(stringResource(R.string.color_g), g.toFloat(), 0f, 255f, { emitRgb(r, it.roundToInt(), b) }, onCommit)
            LabeledSlider(stringResource(R.string.color_b), b.toFloat(), 0f, 255f, { emitRgb(r, g, it.roundToInt()) }, onCommit)
        }
    }
}

@Composable
private fun LabeledSlider(
    label: String,
    value: Float,
    min: Float,
    max: Float,
    onChange: (Float) -> Unit,
    onCommit: () -> Unit,
) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(label, style = MaterialTheme.typography.labelMedium, modifier = Modifier.size(width = 78.dp, height = 20.dp))
        Slider(
            value = value.coerceIn(min, max),
            onValueChange = onChange,
            onValueChangeFinished = onCommit,
            valueRange = min..max,
            modifier = Modifier
                .weight(1f)
                .height(40.dp),
        )
        Text(
            value.roundToInt().toString(),
            style = MaterialTheme.typography.labelMedium,
            modifier = Modifier
                .size(width = 36.dp, height = 20.dp)
                .padding(start = 4.dp),
        )
    }
}

@Composable
private fun Swatches(title: String, colors: List<Int>, current: Int, onPick: (Int) -> Unit) {
    Column {
        Text(title, style = MaterialTheme.typography.labelMedium)
        Row(
            Modifier
                .fillMaxWidth()
                .horizontalScroll(rememberScrollState())
                .padding(top = 4.dp),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            for (c in colors) {
                Box(
                    Modifier
                        .size(36.dp)
                        .background(Color(c), CircleShape)
                        .border(
                            width = if (c == current) 3.dp else 1.dp,
                            color = if (c == current) Color.White else Color.White.copy(alpha = 0.35f),
                            shape = CircleShape,
                        )
                        .clickable { onPick(c) },
                )
            }
        }
    }
}

/** Roda de matiz (anel) + quadrado de saturação/brilho (centro). */
@Composable
private fun HueSvWheel(
    h: Float,
    s: Float,
    v: Float,
    onChange: (Float, Float, Float) -> Unit,
    onEnd: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val hueColors = remember { List(13) { Color.hsv((it * 30f).coerceAtMost(360f), 1f, 1f) } }
    // O gesto roda numa corrotina que vive mais que uma recomposição: precisa ler valores atuais.
    val curH by rememberUpdatedState(h)
    val curS by rememberUpdatedState(s)
    val curV by rememberUpdatedState(v)
    val curOnChange by rememberUpdatedState(onChange)
    val curOnEnd by rememberUpdatedState(onEnd)

    // Geometria em função do tamanho em pixels (recalculada dentro dos lambdas).
    fun ringWidth(px: Float) = px * 0.11f

    Canvas(
        modifier = modifier.pointerInput(Unit) {
            awaitEachGesture {
                val down = awaitFirstDown()
                val side = min(size.width, size.height).toFloat()
                val center = Offset(size.width / 2f, size.height / 2f)
                val outer = side / 2f
                val inner = outer - ringWidth(side)
                val squareSide = inner * sqrt(2f) * 0.92f
                val dist0 = hypot(down.position.x - center.x, down.position.y - center.y)
                val onRing = dist0 >= inner - 2f

                fun update(p: Offset) {
                    if (onRing) {
                        var deg = Math.toDegrees(atan2((p.y - center.y).toDouble(), (p.x - center.x).toDouble())).toFloat()
                        if (deg < 0f) deg += 360f
                        curOnChange(deg, curS, curV)
                    } else {
                        val nx = ((p.x - (center.x - squareSide / 2f)) / squareSide).coerceIn(0f, 1f)
                        val ny = ((p.y - (center.y - squareSide / 2f)) / squareSide).coerceIn(0f, 1f)
                        curOnChange(curH, nx, 1f - ny)
                    }
                }
                update(down.position)
                down.consume()
                do {
                    val event = awaitPointerEvent()
                    event.changes.forEach { c: PointerInputChange ->
                        if (c.pressed) {
                            update(c.position)
                            c.consume()
                        }
                    }
                } while (event.changes.any { it.pressed })
                curOnEnd()
            }
        },
    ) {
        val side = min(size.width, size.height)
        val center = Offset(size.width / 2f, size.height / 2f)
        val ringW = ringWidth(side)
        val outer = side / 2f
        val inner = outer - ringW

        // Anel de matiz.
        drawCircle(
            brush = Brush.sweepGradient(hueColors, center),
            radius = outer - ringW / 2f,
            center = center,
            style = Stroke(width = ringW),
        )
        // Marcador do matiz.
        val ang = Math.toRadians(h.toDouble())
        val mid = outer - ringW / 2f
        val hp = Offset(center.x + (mid * Math.cos(ang)).toFloat(), center.y + (mid * Math.sin(ang)).toFloat())
        drawCircle(Color.White, radius = ringW * 0.45f, center = hp, style = Stroke(width = 3f))
        drawCircle(Color.Black.copy(alpha = 0.5f), radius = ringW * 0.45f + 2f, center = hp, style = Stroke(width = 1.5f))

        // Quadrado SV.
        val sq = inner * sqrt(2f) * 0.92f
        val topLeft = Offset(center.x - sq / 2f, center.y - sq / 2f)
        val sqSize = Size(sq, sq)
        drawRect(
            brush = Brush.horizontalGradient(listOf(Color.White, Color.hsv(h.coerceIn(0f, 360f), 1f, 1f)), startX = topLeft.x, endX = topLeft.x + sq),
            topLeft = topLeft,
            size = sqSize,
        )
        drawRect(
            brush = Brush.verticalGradient(listOf(Color.Transparent, Color.Black), startY = topLeft.y, endY = topLeft.y + sq),
            topLeft = topLeft,
            size = sqSize,
        )
        // Marcador S/V.
        val sp = Offset(topLeft.x + s * sq, topLeft.y + (1f - v) * sq)
        drawCircle(Color.White, radius = 11f, center = sp, style = Stroke(width = 3f))
        drawCircle(Color.Black.copy(alpha = 0.5f), radius = 13f, center = sp, style = Stroke(width = 1.5f))
    }
}
