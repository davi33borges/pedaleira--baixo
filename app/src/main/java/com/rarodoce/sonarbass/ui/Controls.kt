package com.rarodoce.sonarbass.ui

import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rarodoce.sonarbass.MainViewModel
import com.rarodoce.sonarbass.Target
import kotlin.math.cos
import kotlin.math.log10
import kotlin.math.sin

val Mono = FontFamily.Monospace

/** Knob: arraste para cima/baixo; toque duplo volta ao padrão. [value] de 0 a 1. */
@Composable
fun Knob(
    value: Float, onChange: (Float) -> Unit, color: Color, size: Dp = 48.dp,
    bipolar: Boolean = false, default: Float = 0f,
) {
    val v by rememberUpdatedState(value)
    val change by rememberUpdatedState(onChange)
    Canvas(
        Modifier.size(size)
            .pointerInput(Unit) { detectVerticalDragGestures { c, dy -> c.consume(); change((v - dy / 200.dp.toPx()).coerceIn(0f, 1f)) } }
            .pointerInput(Unit) { detectTapGestures(onDoubleTap = { change(default) }) },
    ) {
        val stroke = 4.dp.toPx()
        val r = this.size.minDimension / 2 - stroke
        val tl = Offset(center.x - r, center.y - r); val sz = Size(r * 2, r * 2)
        drawArc(Line, 135f, 270f, false, tl, sz, style = Stroke(stroke, cap = StrokeCap.Round))
        if (bipolar) {
            val sweep = (v - 0.5f) * 270f
            if (kotlin.math.abs(sweep) > 0.5f) drawArc(color, 270f, sweep, false, tl, sz, style = Stroke(stroke, cap = StrokeCap.Round))
        } else if (v > 0.002f) drawArc(color, 135f, v * 270f, false, tl, sz, style = Stroke(stroke, cap = StrokeCap.Round))
        drawCircle(PanelHi, r * 0.72f)
        val a = Math.toRadians((135f + v * 270f).toDouble())
        drawLine(Ink, Offset(center.x + r * 0.2f * cos(a).toFloat(), center.y + r * 0.2f * sin(a).toFloat()),
            Offset(center.x + r * 0.62f * cos(a).toFloat(), center.y + r * 0.62f * sin(a).toFloat()), 2.5.dp.toPx(), cap = StrokeCap.Round)
    }
}

@Composable
fun SmallButton(text: String, color: Color, modifier: Modifier = Modifier, filled: Boolean = false, onClick: () -> Unit) {
    Text(
        text, color = if (filled) Bg else color, fontSize = 12.sp, fontWeight = FontWeight.Bold, maxLines = 1,
        textAlign = TextAlign.Center,
        modifier = modifier.clip(RoundedCornerShape(8.dp)).background(if (filled) color else Color.Transparent)
            .border(1.dp, color.copy(alpha = if (filled) 0f else 0.45f), RoundedCornerShape(8.dp))
            .clickable(onClick = onClick).padding(horizontal = 10.dp, vertical = 7.dp),
    )
}

@Composable
fun SectionTitle(text: String, modifier: Modifier = Modifier) {
    Text(text, color = InkDim, fontSize = 10.sp, fontWeight = FontWeight.Bold, letterSpacing = 1.5.sp, modifier = modifier)
}

/** Pílula "MIDI": toque para aprender, toque longo para apagar. */
@OptIn(ExperimentalFoundationApi::class)
@Composable
fun LearnChip(vm: MainViewModel, target: Target, color: Color, modifier: Modifier = Modifier, prefix: String? = null) {
    val m = vm.mappingFor(target)
    val learning = vm.learn == target
    val pulse by rememberInfiniteTransition(label = "chip").animateFloat(0.3f, 1f, infiniteRepeatable(tween(500), RepeatMode.Reverse), label = "c")
    Text(
        (prefix?.let { "$it " } ?: "") + when { learning -> "•••"; m != null -> m.shortLabel(); else -> "MIDI" },
        color = when { learning -> Bg; m != null -> color; else -> InkDim },
        fontSize = 9.sp, fontFamily = Mono, fontWeight = FontWeight.Bold, maxLines = 1, textAlign = TextAlign.Center,
        modifier = modifier.widthIn(min = 42.dp).clip(RoundedCornerShape(5.dp))
            .background(when { learning -> Accent.copy(alpha = pulse); m != null -> color.copy(alpha = 0.2f); else -> Color.Transparent })
            .border(1.dp, if (m != null || learning) Color.Transparent else Line, RoundedCornerShape(5.dp))
            .combinedClickable(onClick = { if (learning) vm.cancelLearn() else vm.startLearn(target) }, onLongClick = { m?.let(vm::removeMapping) })
            .padding(horizontal = 5.dp, vertical = 4.dp),
    )
}

/** Medidor vertical de nível (pico linear 0..1+), de -48 a +6 dB. */
@Composable
fun LevelMeter(level: () -> Float, modifier: Modifier = Modifier) {
    Box(modifier.width(8.dp).clip(RoundedCornerShape(3.dp)).background(Color.Black.copy(alpha = 0.35f)).drawBehind {
        val lv = level()
        if (lv > 0.0005f) {
            val frac = ((20f * log10(lv) + 48f) / 54f).coerceIn(0f, 1f)
            val h = frac * size.height
            drawRoundRect(
                Brush.verticalGradient(0f to Danger, 0.12f to Accent, 0.3f to Ok, 1f to Ok, startY = 0f, endY = size.height),
                Offset(0f, size.height - h), Size(size.width, h), CornerRadius(3.dp.toPx()),
            )
        }
    })
}

@Composable
fun KnobCell(label: String, valueText: String, pos: Float, onPos: (Float) -> Unit, color: Color, default: Float,
             bipolar: Boolean = false, chip: (@Composable () -> Unit)? = null) {
    Column(Modifier.width(78.dp).padding(vertical = 4.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        Text(label, color = Ink, fontSize = 11.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, textAlign = TextAlign.Center)
        Knob(pos, onPos, color, bipolar = bipolar, default = default)
        Text(valueText, color = InkDim, fontSize = 10.sp, fontFamily = Mono, maxLines = 1)
        if (chip != null) Box(Modifier.padding(top = 3.dp)) { chip() }
    }
}
