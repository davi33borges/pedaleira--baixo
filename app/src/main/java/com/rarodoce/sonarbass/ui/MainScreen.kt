package com.rarodoce.sonarbass.ui

import android.Manifest
import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedVisibility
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
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.RadioButton
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rarodoce.sonarbass.AudioDev
import com.rarodoce.sonarbass.MainViewModel
import com.rarodoce.sonarbass.PEDAL_SUMMARY
import com.rarodoce.sonarbass.ParamType
import com.rarodoce.sonarbass.Target
import com.rarodoce.sonarbass.TargetKind
import kotlin.math.abs
import kotlin.math.roundToInt

private val Cyan = StripColor

@Composable
fun MainScreen(vm: MainViewModel) {
    val snack = remember { SnackbarHostState() }
    var detail by remember { mutableIntStateOf(-1) }
    var showSettings by remember { mutableStateOf(false) }
    var showPresets by remember { mutableStateOf(false) }
    var midiEdit by remember { mutableStateOf(false) }

    val permission = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { ok ->
        if (ok) vm.startAudio() else vm.toast = "Sem permissão de áudio o baixo não entra no app"
    }
    LaunchedEffect(Unit) { permission.launch(Manifest.permission.RECORD_AUDIO) }
    LaunchedEffect(vm.toast) { vm.toast?.let { snack.showSnackbar(it); vm.toast = null } }
    LaunchedEffect(Unit) { while (true) { withFrameNanos { }; vm.pollMeters() } }

    Box(Modifier.fillMaxSize().background(AppGradient).safeDrawingPadding()) {
        Column(Modifier.fillMaxSize()) {
            TopBar(vm, onSettings = { showSettings = true }, onPresets = { showPresets = true })
            AnimatedVisibility(vm.learn != null) {
                Row(Modifier.fillMaxWidth().background(Accent.copy(alpha = 0.25f)).padding(horizontal = 16.dp, vertical = 2.dp),
                    verticalAlignment = Alignment.CenterVertically) {
                    Text("Mexa ou aperte o controle MIDI que vai comandar isso", color = Ink, fontSize = 13.sp, modifier = Modifier.weight(1f))
                    TextButton(onClick = vm::cancelLearn) { Text("Cancelar") }
                }
            }
            Box(Modifier.weight(1f)) {
                Pedalboard(vm, midiEdit, Modifier.fillMaxSize()) { detail = it }
                if (detail >= 0) { BackHandler { detail = -1 }; FxDetail(vm, detail) { detail = -1 } }
                if (vm.tunerOpen) { BackHandler { vm.openTuner(false) }; TunerPanel(vm) }
                if (showSettings) { BackHandler { showSettings = false }; SettingsPanel(vm) { showSettings = false } }
            }
            BottomBar(vm, midiEdit, onMidiEdit = { midiEdit = !midiEdit })
        }
        SnackbarHost(snack, Modifier.align(Alignment.BottomCenter).padding(12.dp))
    }
    if (showPresets) PresetsDialog(vm) { showPresets = false }
}

// ------------------------------------------------------------------ topo e base

@Composable
private fun TopBar(vm: MainViewModel, onSettings: () -> Unit, onPresets: () -> Unit) {
    Row(Modifier.fillMaxWidth().height(46.dp).padding(horizontal = 12.dp), verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        PedalLogo(Modifier.size(26.dp))
        Text("SonarBass", color = Ink, fontWeight = FontWeight.Black, fontSize = 17.sp)
        Pill(onClick = onPresets, modifier = Modifier.widthIn(max = 260.dp)) {
            Text((if (vm.presetIndex >= 0) "%02d · ".format(vm.presetIndex + 1) else "") + vm.presetName + if (vm.dirty) " *" else "",
                color = Ink, fontWeight = FontWeight.Bold, fontSize = 14.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        Spacer(Modifier.weight(1f))
        LevelMeter({ vm.inLevel }, Modifier.height(26.dp))
        val lat = vm.streamInfo[6] / 10f
        Pill(onClick = onSettings) {
            Box(Modifier.size(9.dp).clip(CircleShape).background(if (vm.running) Ok else Danger))
            Spacer(Modifier.width(6.dp))
            Text(if (!vm.hasPermission) "Sem permissão" else if (!vm.running) "Áudio parado" else if (lat > 0) "%.1f ms".format(lat) else "Áudio",
                color = Ink, fontSize = 13.sp, fontFamily = Mono)
        }
        val c = when { vm.cpu >= 80 -> Danger; vm.cpu >= 50 -> Accent; else -> Ok }
        Pill(onClick = onSettings) {
            Text("CPU ", color = InkDim, fontSize = 11.sp, fontWeight = FontWeight.Bold)
            Text("${vm.cpu}%", color = c, fontSize = 12.sp, fontFamily = Mono, fontWeight = FontWeight.Bold)
        }
    }
}

@Composable
private fun Pill(onClick: () -> Unit, modifier: Modifier = Modifier, content: @Composable () -> Unit) {
    Row(modifier.clip(RoundedCornerShape(50)).background(Color.White.copy(alpha = 0.14f)).border(1.dp, Line, RoundedCornerShape(50))
        .clickable(onClick = onClick).padding(horizontal = 12.dp, vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) { content() }
}

@Composable
private fun BottomBar(vm: MainViewModel, midiEdit: Boolean, onMidiEdit: () -> Unit) {
    Row(Modifier.fillMaxWidth().height(64.dp).padding(start = 8.dp, end = 8.dp, bottom = 8.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        BigButton("◀ Preset", Modifier.weight(1f), chip = if (midiEdit) Target(TargetKind.PRESET_PREV) else null, vm = vm) { vm.prevPreset() }
        BigButton("Afinador", Modifier.weight(1f), chip = if (midiEdit) Target(TargetKind.TUNER) else null, vm = vm) { vm.openTuner(!vm.tunerOpen) }
        BigButton("TAP ${vm.bpm.roundToInt()}", Modifier.weight(1f), chip = if (midiEdit) Target(TargetKind.TAP) else null, vm = vm, mono = true) { vm.tap() }
        BigButton("Preset ▶", Modifier.weight(1f), chip = if (midiEdit) Target(TargetKind.PRESET_NEXT) else null, vm = vm) { vm.nextPreset() }
        RecButton(vm, midiEdit)
        Column(Modifier.width(64.dp).fillMaxHeight().clip(RoundedCornerShape(12.dp)).background(if (midiEdit) Cyan else Panel)
            .clickable(onClick = onMidiEdit), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.Center) {
            Text("MIDI", color = if (midiEdit) Bg else Ink, fontWeight = FontWeight.Black, fontSize = 13.sp)
            Text(if (midiEdit) "pronto" else "mapear", color = if (midiEdit) Bg else InkDim, fontSize = 10.sp)
        }
    }
}

@Composable
private fun RecButton(vm: MainViewModel, midiEdit: Boolean) {
    val pulse by rememberInfiniteTransition(label = "rec").animateFloat(1f, 0.25f,
        infiniteRepeatable(tween(600), RepeatMode.Reverse), label = "recPulse")
    Box(Modifier.width(84.dp).fillMaxHeight().clip(RoundedCornerShape(12.dp))
        .background(if (vm.recording) Danger.copy(alpha = 0.28f) else Panel)
        .border(1.dp, if (vm.recording) Danger else Line, RoundedCornerShape(12.dp))
        .clickable { vm.toggleRecording() }, contentAlignment = Alignment.Center) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(11.dp).clip(CircleShape).background(Danger.copy(alpha = if (vm.recording) pulse else 1f)))
            Spacer(Modifier.width(6.dp))
            Text(if (vm.recording) "%02d:%02d".format(vm.recSeconds / 60, vm.recSeconds % 60) else "REC",
                color = Ink, fontWeight = FontWeight.Bold, fontSize = 14.sp, fontFamily = Mono)
        }
        if (midiEdit) LearnChip(vm, Target(TargetKind.RECORD), Cyan, Modifier.align(Alignment.BottomEnd).padding(4.dp))
    }
}

@Composable
private fun BigButton(text: String, modifier: Modifier, chip: Target?, vm: MainViewModel, mono: Boolean = false, onClick: () -> Unit) {
    Box(modifier.fillMaxHeight().clip(RoundedCornerShape(12.dp)).background(Panel).border(1.dp, Line, RoundedCornerShape(12.dp))
        .clickable(onClick = onClick), contentAlignment = Alignment.Center) {
        Text(text, color = Ink, fontWeight = FontWeight.Bold, fontSize = 15.sp, fontFamily = if (mono) Mono else null)
        if (chip != null) LearnChip(vm, chip, Cyan, Modifier.align(Alignment.BottomEnd).padding(4.dp))
    }
}

@Composable
private fun PedalLogo(modifier: Modifier) {
    Canvas(modifier) {
        val u = size.minDimension
        drawRoundRect(Color.White, Offset(u * 0.18f, u * 0.05f), Size(u * 0.64f, u * 0.9f), CornerRadius(u * 0.14f))
        for (x in listOf(0.34f, 0.5f, 0.66f)) drawCircle(Color(0xFF2A5BB5), u * 0.065f, Offset(u * x, u * 0.22f))
        drawCircle(Cyan, u * 0.045f, Offset(u * 0.5f, u * 0.42f))
        drawCircle(Color(0xFF2A5BB5), u * 0.13f, Offset(u * 0.5f, u * 0.7f))
    }
}

// ------------------------------------------------------------------ pedais

@Composable
private fun Pedalboard(vm: MainViewModel, midiEdit: Boolean, modifier: Modifier, onOpen: (Int) -> Unit) {
    BoxWithConstraints(modifier.padding(horizontal = 8.dp, vertical = 4.dp)) {
        val count = vm.order.size
        val w = maxOf(118.dp, (maxWidth - 8.dp * (count - 1)) / minOf(count, 6))
        Row(Modifier.fillMaxSize().horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            vm.order.forEachIndexed { pos, i -> Pedal(vm, i, pos, midiEdit, Modifier.width(w).fillMaxHeight()) { onOpen(i) } }
        }
    }
}

@Composable
private fun Pedal(vm: MainViewModel, i: Int, pos: Int, midiEdit: Boolean, modifier: Modifier, onOpen: () -> Unit) {
    val d = vm.fx[i]; val on = vm.fxOn[i]; val vals = vm.fxValues[i]
    Column(
        modifier.clip(RoundedCornerShape(16.dp)).background(if (on) Color.White.copy(alpha = 0.18f) else Panel)
            .border(if (on) 2.dp else 1.dp, if (on) Cyan else Line, RoundedCornerShape(16.dp)),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        // corpo do pedal: toque abre os ajustes
        Column(Modifier.fillMaxWidth().weight(1f).clickable(onClick = onOpen).padding(10.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(10.dp).clip(CircleShape).background(if (on) Ok else Color.Black.copy(alpha = 0.35f)))
                Spacer(Modifier.width(6.dp))
                Text("${pos + 1}", color = InkDim, fontSize = 11.sp, fontFamily = Mono)
            }
            Text(d.name, color = Ink, fontWeight = FontWeight.Black, fontSize = 15.sp, maxLines = 2, modifier = Modifier.padding(top = 4.dp))
            Spacer(Modifier.height(6.dp))
            PEDAL_SUMMARY[d.id].orEmpty().forEach { key ->
                val p = d.index(key)
                if (p >= 0) {
                    val pd = d.params[p]
                    val text = if (d.id == "delay" && key == "time" && vals[d.index("sync")] > 0.5f)
                        "TAP " + d.params[d.index("div")].format(vals[d.index("div")]) else pd.format(vals[p])
                    Text(text, color = if (on) Ink else InkDim, fontSize = 13.sp, fontFamily = Mono, maxLines = 1)
                    Text(pd.name, color = InkDim, fontSize = 9.sp, maxLines = 1)
                }
            }
            if (d.id == "comp" && on) GainReduction(vm.fxMeters[i] / 20f, "${vm.fxMeters[i].roundToInt()} dB")
            if (d.id == "gate" && on) GainReduction(vm.fxMeters[i], if (vm.fxMeters[i] > 0.5f) "fechado" else "aberto")
        }
        // botão de pisar: liga/desliga
        Box(Modifier.padding(bottom = 10.dp).size(54.dp).clip(CircleShape).background(Color.White)
            .border(5.dp, if (on) Cyan else Color(0xFF9DBBE8), CircleShape).clickable { vm.toggle(i) })
        if (midiEdit) LearnChip(vm, Target(TargetKind.FX_TOGGLE, d.id), Cyan, Modifier.padding(bottom = 8.dp))
    }
}

@Composable
private fun GainReduction(frac: Float, label: String) {
    Row(Modifier.padding(top = 6.dp), verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.weight(1f).height(6.dp).clip(RoundedCornerShape(3.dp)).background(Color.Black.copy(alpha = 0.3f))) {
            Box(Modifier.fillMaxWidth(frac.coerceIn(0f, 1f)).fillMaxHeight().background(Accent))
        }
        Spacer(Modifier.width(6.dp))
        Text(label, color = InkDim, fontSize = 10.sp, fontFamily = Mono)
    }
}

// ------------------------------------------------------------------ ajustes de um efeito

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun FxDetail(vm: MainViewModel, i: Int, onClose: () -> Unit) {
    val d = vm.fx[i]; val vals = vm.fxValues[i]; val on = vm.fxOn[i]
    val irPicker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? -> if (uri != null) vm.importIR(uri) }
    Sheet {
        Row(Modifier.fillMaxWidth().background(Cyan.copy(alpha = 0.16f)).padding(start = 14.dp, end = 2.dp, top = 2.dp, bottom = 2.dp),
            verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Box(Modifier.size(11.dp).clip(CircleShape).background(if (on) Ok else Color.Black.copy(alpha = 0.35f)))
            Text(d.name, color = Ink, fontWeight = FontWeight.Black, fontSize = 17.sp, modifier = Modifier.weight(1f))
            SmallButton(if (on) "LIGADO" else "DESLIGADO", if (on) Cyan else InkDim, filled = on) { vm.toggle(i) }
            LearnChip(vm, Target(TargetKind.FX_TOGGLE, d.id), Cyan)
            SmallButton("◀ antes", Ink) { vm.move(i, -1) }
            SmallButton("depois ▶", Ink) { vm.move(i, +1) }
            SmallButton("Padrão", InkDim) { vm.resetFx(i) }
            IconButton(onClick = onClose) { Icon(Icons.Rounded.Close, "Fechar", tint = Ink) }
        }
        Row(Modifier.weight(1f).fillMaxWidth().padding(10.dp), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Column(Modifier.weight(1f).fillMaxHeight().clip(RoundedCornerShape(14.dp)).background(Well).padding(10.dp)
                .verticalScroll(rememberScrollState())) {
                // escolhas (tipo, modelo...) e chaves
                d.params.forEachIndexed { p, pd ->
                    if (pd.type == ParamType.CHOICE) {
                        SectionTitle(pd.name.uppercase(), Modifier.padding(top = 2.dp, bottom = 4.dp))
                        Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                            pd.choices.forEachIndexed { c, label ->
                                SmallButton(label, Cyan, filled = vals[p].roundToInt() == c) { vm.setParam(i, p, c.toFloat()) }
                            }
                        }
                        Spacer(Modifier.height(8.dp))
                    }
                    if (pd.type == ParamType.TOGGLE) {
                        Row(Modifier.padding(bottom = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                            Text(pd.name, color = Ink, fontSize = 13.sp, modifier = Modifier.padding(end = 10.dp))
                            SmallButton(if (vals[p] > 0.5f) "Sim" else "Não", Cyan, filled = vals[p] > 0.5f) { vm.setParam(i, p, if (vals[p] > 0.5f) 0f else 1f) }
                            if (d.id == "delay" && pd.key == "sync") Text("  TAP: ${vm.bpm.roundToInt()} bpm", color = InkDim, fontSize = 12.sp)
                        }
                    }
                }
                if (d.id == "cab") {
                    Row(Modifier.padding(bottom = 8.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        SmallButton("Carregar IR (.wav)", Accent) { irPicker.launch(arrayOf("audio/*", "application/octet-stream")) }
                        Text(vm.irName ?: "Nenhum IR carregado", color = InkDim, fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                }
                FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    d.params.forEachIndexed { p, pd ->
                        if (pd.type == ParamType.KNOB) {
                            val bip = pd.min < 0 && pd.max > 0 && pd.unit == "dB"
                            KnobCell(pd.name, pd.format(vals[p]), pd.toPos(vals[p]), { pos -> vm.setParam(i, p, pd.fromPos(pos)) }, Cyan,
                                default = pd.toPos(pd.def), bipolar = bip,
                                chip = { LearnChip(vm, Target(TargetKind.PARAM, d.id, pd.key), Cyan) })
                        }
                    }
                }
            }
            if (d.id == "comp" || d.id == "gate") {
                Column(Modifier.width(78.dp).fillMaxHeight().clip(RoundedCornerShape(14.dp)).background(Well).padding(8.dp),
                    horizontalAlignment = Alignment.CenterHorizontally) {
                    Text(if (d.id == "comp") "Redução" else "Gate", color = Ink, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                    val frac = if (d.id == "comp") vm.fxMeters[i] / 20f else vm.fxMeters[i]
                    Box(Modifier.weight(1f).width(18.dp).padding(vertical = 6.dp).clip(RoundedCornerShape(4.dp)).background(Color.Black.copy(alpha = 0.3f))) {
                        Box(Modifier.fillMaxWidth().fillMaxHeight(frac.coerceIn(0f, 1f)).background(Accent))
                    }
                    Text(if (d.id == "comp") "−${vm.fxMeters[i].roundToInt()} dB" else if (vm.fxMeters[i] > 0.5f) "fechado" else "aberto",
                        color = InkDim, fontSize = 10.sp, fontFamily = Mono)
                }
            }
        }
    }
}

@Composable
private fun Sheet(content: @Composable androidx.compose.foundation.layout.ColumnScope.() -> Unit) {
    Column(
        Modifier.fillMaxSize().padding(horizontal = 8.dp).padding(bottom = 8.dp).clip(RoundedCornerShape(18.dp)).background(Sheet)
            .border(1.dp, Line, RoundedCornerShape(18.dp))
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) {},
        content = content,
    )
}

// ------------------------------------------------------------------ afinador

@Composable
private fun TunerPanel(vm: MainViewModel) {
    val note = vm.tunerNote()
    val cents = note?.second ?: 0f
    val inTune = note != null && abs(cents) <= 3f
    Sheet {
        Row(Modifier.fillMaxWidth().padding(start = 14.dp, end = 2.dp, top = 2.dp), verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("AFINADOR", color = Ink, fontWeight = FontWeight.Black, letterSpacing = 1.5.sp, modifier = Modifier.weight(1f))
            Text("Lá =", color = InkDim, fontSize = 13.sp)
            SmallButton("−", Ink) { vm.changeRefA(vm.refA - 1) }
            Text("${vm.refA} Hz", color = Ink, fontFamily = Mono, fontSize = 14.sp)
            SmallButton("+", Ink) { vm.changeRefA(vm.refA + 1) }
            SmallButton(if (vm.tunerMute) "Saída muda" else "Saída ligada", if (vm.tunerMute) Accent else InkDim, filled = vm.tunerMute) {
                vm.changeTunerMute(!vm.tunerMute)
            }
            IconButton(onClick = { vm.openTuner(false) }) { Icon(Icons.Rounded.Close, "Fechar", tint = Ink) }
        }
        Column(Modifier.fillMaxSize().padding(16.dp), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.Center) {
            Text(note?.first ?: "—", color = if (inTune) Ok else Ink, fontSize = 72.sp, fontWeight = FontWeight.Black)
            Canvas(Modifier.fillMaxWidth(0.8f).height(46.dp)) {
                val mid = size.width / 2
                drawRoundRect(Color.Black.copy(alpha = 0.25f), cornerRadius = CornerRadius(10f))
                for (c in -50..50 step 10) {
                    val x = mid + c / 50f * (mid - 10f)
                    drawLine(if (c == 0) Ok else Line, Offset(x, if (c == 0) 4f else 14f), Offset(x, size.height - if (c == 0) 4f else 14f), if (c == 0) 4f else 2f)
                }
                if (note != null) {
                    val x = mid + cents.coerceIn(-50f, 50f) / 50f * (mid - 10f)
                    drawRoundRect(if (inTune) Ok else Accent, Offset(x - 5f, 2f), Size(10f, size.height - 4f), CornerRadius(5f))
                }
            }
            Text(if (note == null) "Toque uma corda" else "%+.0f cents · %.1f Hz".format(cents, vm.tunerHz),
                color = InkDim, fontSize = 15.sp, fontFamily = Mono, modifier = Modifier.padding(top = 8.dp))
        }
    }
}

// ------------------------------------------------------------------ áudio, desempenho e MIDI

@Composable
private fun SettingsPanel(vm: MainViewModel, onClose: () -> Unit) {
    Sheet {
        Row(Modifier.fillMaxWidth().padding(start = 14.dp, end = 2.dp, top = 2.dp), verticalAlignment = Alignment.CenterVertically) {
            Text("ÁUDIO E MIDI", color = Ink, fontWeight = FontWeight.Black, letterSpacing = 1.5.sp, modifier = Modifier.weight(1f))
            IconButton(onClick = onClose) { Icon(Icons.Rounded.Close, "Fechar", tint = Ink) }
        }
        BoxWithConstraints(Modifier.weight(1f).fillMaxWidth().padding(8.dp)) {
            val colW = 260.dp; val wide = maxWidth >= colW * 4 + 24.dp
            Row(if (wide) Modifier.fillMaxSize() else Modifier.fillMaxSize().horizontalScroll(rememberScrollState()),
                horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                val m = { mod: Modifier -> if (wide) mod else mod.width(colW) }
                SettingsColumn("ENTRADA (BAIXO)", m(if (wide) Modifier.weight(1f) else Modifier)) {
                    DeviceList(vm.inputs, vm.inputKey) { vm.selectInput(it) }
                    if (vm.streamInfo[3] >= 2) {
                        SectionTitle("CANAL DA PLACA", Modifier.padding(top = 10.dp))
                        Row(Modifier.padding(top = 6.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                            listOf("Entrada 1", "Entrada 2", "1 + 2").forEachIndexed { c, l -> SmallButton(l, Cyan, filled = vm.inChannel == c) { vm.changeInChannel(c) } }
                        }
                    }
                    SectionTitle("GANHO DE ENTRADA", Modifier.padding(top = 10.dp))
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        KnobCell("Ganho", "%+.1f dB".format(vm.inGainDb), (vm.inGainDb + 12) / 36, { vm.changeInGain(it * 36 - 12) }, Cyan,
                            default = 12f / 36, bipolar = false)
                        LevelMeter({ vm.inLevel }, Modifier.height(70.dp))
                        Text("  Toque forte: a barra\n  não deve ficar vermelha.", color = InkDim, fontSize = 10.sp)
                    }
                }
                SettingsColumn("SAÍDA", m(if (wide) Modifier.weight(1f) else Modifier)) {
                    DeviceList(vm.outputs, vm.outputKey) { vm.selectOutput(it) }
                    SmallButton("Tocar bip de teste", Cyan, Modifier.fillMaxWidth().padding(top = 8.dp)) { vm.beep() }
                    Text("Se o bip não sair, a saída escolhida não está tocando (o problema não é o baixo).",
                        color = InkDim, fontSize = 10.sp)
                    SectionTitle("VOLUME GERAL", Modifier.padding(top = 10.dp))
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        KnobCell("Volume", "%+.1f dB".format(vm.masterDb), (vm.masterDb + 40) / 46, { vm.changeMaster(it * 46 - 40) }, Cyan,
                            default = 40f / 46, chip = { LearnChip(vm, Target(TargetKind.MASTER), Cyan) })
                        LevelMeter({ vm.outLevelL }, Modifier.height(70.dp)); Spacer(Modifier.width(3.dp)); LevelMeter({ vm.outLevelR }, Modifier.height(70.dp))
                    }
                    SectionTitle("GRAVAÇÃO", Modifier.padding(top = 10.dp))
                    Row(Modifier.fillMaxWidth().clip(RoundedCornerShape(10.dp)).clickable { vm.changeRecordDi(!vm.recordDi) }.padding(vertical = 6.dp),
                        verticalAlignment = Alignment.CenterVertically) {
                        Box(Modifier.size(18.dp).clip(RoundedCornerShape(4.dp)).background(if (vm.recordDi) Cyan else Color.Transparent)
                            .border(1.5.dp, if (vm.recordDi) Cyan else Line, RoundedCornerShape(4.dp)))
                        Spacer(Modifier.width(8.dp))
                        Text("Salvar também o sinal limpo (DI)", color = Ink, fontSize = 13.sp)
                    }
                    Text("O botão REC grava o som com efeitos em WAV 24 bits, na pasta Música/SonarBass.",
                        color = InkDim, fontSize = 10.sp)
                }
                SettingsColumn("DESEMPENHO", m(if (wide) Modifier.weight(1f) else Modifier)) {
                    val info = vm.streamInfo
                    Text(if (info[0] > 0) "${info[0]} Hz · buffer ${info[2]} amostras" else "Áudio parado", color = Ink, fontSize = 13.sp, fontFamily = Mono)
                    if (info[0] > 0) {
                        Text("Aberto de verdade:", color = InkDim, fontSize = 10.sp, modifier = Modifier.padding(top = 4.dp))
                        Text("saída → ${vm.openedOut ?: "id ${info[4]}"}", color = Ink, fontSize = 11.sp)
                        Text("entrada → ${vm.openedIn ?: "id ${info[5]}"}", color = Ink, fontSize = 11.sp)
                    }
                    Text("Atraso total estimado: %.1f ms".format(info[6] / 10f), color = if (info[6] > 200) Accent else Ok, fontSize = 13.sp,
                        modifier = Modifier.padding(top = 4.dp))
                    if (info[0] > 0) {
                        Text("Entrada %.1f ms · Saída %.1f ms".format(info[11] / 10f, info[12] / 10f), color = InkDim, fontSize = 11.sp, fontFamily = Mono)
                        val fast = info[9] == 1 && info[10] == 1
                        Text(
                            "Caminho rápido (MMAP): saída ${if (info[9] == 1) "sim" else "não"} · entrada ${if (info[10] == 1) "sim" else "não"}",
                            color = if (fast) Ok else Accent, fontSize = 11.sp, modifier = Modifier.padding(top = 2.dp),
                        )
                        Text("Bloco: saída ${info[1]} · entrada ${info[13]} amostras", color = InkDim, fontSize = 11.sp, fontFamily = Mono)
                    }
                    Text("Até ~15 ms é confortável para tocar. Se o caminho rápido aparecer \"não\", o aparelho/placa não oferece o modo de menor atraso.",
                        color = InkDim, fontSize = 10.sp, modifier = Modifier.padding(top = 2.dp))
                    SectionTitle("ESTABILIDADE", Modifier.padding(top = 10.dp))
                    Column(Modifier.padding(top = 6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        listOf(1 to "Ultra baixo (pode estalar)", 2 to "Mínimo atraso", 4 to "Equilibrado", 8 to "Aparelho fraco").forEach { (mul, l) ->
                            SmallButton(l, Accent, Modifier.fillMaxWidth(), filled = vm.bufferMul == mul) { vm.changeBuffer(mul) }
                        }
                    }
                    Text("Comece no Ultra baixo; se estalar, suba um nível.", color = InkDim, fontSize = 10.sp, modifier = Modifier.padding(top = 4.dp))
                    Row(Modifier.fillMaxWidth().padding(top = 10.dp).clip(RoundedCornerShape(10.dp)).clickable { vm.changeCompat(!vm.compatMode) }.padding(vertical = 6.dp),
                        verticalAlignment = Alignment.CenterVertically) {
                        Box(Modifier.size(18.dp).clip(RoundedCornerShape(4.dp)).background(if (vm.compatMode) Cyan else Color.Transparent)
                            .border(1.5.dp, if (vm.compatMode) Cyan else Line, RoundedCornerShape(4.dp)))
                        Spacer(Modifier.width(8.dp))
                        Text("Modo compatível (placa/pedal USB sem som)", color = Ink, fontSize = 13.sp)
                    }
                    Text("Abre a placa no modo compartilhado do Android. Use se o bip de teste não sair.", color = InkDim, fontSize = 10.sp)
                    SmallButton("Reiniciar áudio", Ink, Modifier.padding(top = 10.dp)) { vm.restart() }
                }
                SettingsColumn("MIDI", m(if (wide) Modifier.weight(1f) else Modifier)) {
                    if (vm.midiSources.isEmpty()) Text("Nenhum controlador MIDI conectado.", color = InkDim, fontSize = 12.sp)
                    vm.midiSources.forEach { s ->
                        Row(Modifier.fillMaxWidth().clickable { vm.connectMidi(s) }, verticalAlignment = Alignment.CenterVertically) {
                            RadioButton(selected = vm.midiConnected?.key == s.key, onClick = { vm.connectMidi(s) })
                            Text(s.label, color = Ink, fontSize = 13.sp)
                        }
                    }
                    SectionTitle("MAPEAMENTOS", Modifier.padding(top = 10.dp))
                    if (vm.mappings.isEmpty()) Text("Use o botão MIDI na barra de baixo ou a pílula MIDI de cada knob.", color = InkDim, fontSize = 11.sp)
                    vm.mappings.toList().forEach { m2 ->
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            val name = vm.fx.firstOrNull { it.id == m2.target.fx }?.let { f ->
                                f.name + (if (m2.target.param.isNotEmpty()) " · " + (f.params.firstOrNull { it.key == m2.target.param }?.name ?: "") else "")
                            } ?: ""
                            Column(Modifier.weight(1f)) {
                                Text(m2.target.kind.label + if (name.isNotEmpty()) " · $name" else "", color = Ink, fontSize = 12.sp)
                                Text(m2.shortLabel() + " · canal ${m2.channel + 1}", color = InkDim, fontSize = 10.sp, fontFamily = Mono)
                            }
                            IconButton(onClick = { vm.removeMapping(m2) }) { Icon(Icons.Rounded.Delete, "Apagar", tint = InkDim) }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun SettingsColumn(title: String, modifier: Modifier, content: @Composable () -> Unit) {
    Column(modifier.fillMaxHeight().clip(RoundedCornerShape(14.dp)).background(Well).padding(10.dp).verticalScroll(rememberScrollState())) {
        SectionTitle(title, Modifier.padding(bottom = 6.dp)); content()
    }
}

@Composable
private fun DeviceList(list: List<AudioDev>, selected: String?, onSelect: (AudioDev?) -> Unit) {
    DeviceRow("Automático", "Usa a placa USB quando plugada", selected == null) { onSelect(null) }
    list.forEach { d -> DeviceRow(d.name, "${d.typeLabel} · ${d.channels} canais", selected == d.key) { onSelect(d) } }
    if (list.none { it.isUsb }) Text("Nenhuma placa USB encontrada.", color = Accent, fontSize = 11.sp, modifier = Modifier.padding(top = 4.dp))
}

@Composable
private fun DeviceRow(title: String, sub: String, sel: Boolean, onClick: () -> Unit) {
    Row(Modifier.fillMaxWidth().clip(RoundedCornerShape(8.dp)).background(if (sel) Cyan.copy(alpha = 0.15f) else Color.Transparent).clickable(onClick = onClick),
        verticalAlignment = Alignment.CenterVertically) {
        RadioButton(selected = sel, onClick = onClick)
        Column { Text(title, color = Ink, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1); Text(sub, color = InkDim, fontSize = 10.sp) }
    }
}

// ------------------------------------------------------------------ presets

@Composable
private fun PresetsDialog(vm: MainViewModel, onClose: () -> Unit) {
    var naming by remember { mutableStateOf(false) }
    var name by remember { mutableStateOf(vm.presetName) }
    if (naming) {
        AlertDialog(
            onDismissRequest = { naming = false },
            title = { Text("Salvar preset") },
            text = { OutlinedTextField(name, { name = it }, singleLine = true, placeholder = { Text("Ex.: Groove limpo") }) },
            confirmButton = { TextButton(onClick = { vm.savePreset(name); naming = false; onClose() }) { Text("Salvar") } },
            dismissButton = { TextButton(onClick = { naming = false }) { Text("Cancelar") } },
        )
        return
    }
    AlertDialog(
        onDismissRequest = onClose,
        title = { Text("Presets") },
        text = {
            LazyColumn(Modifier.heightIn(max = 360.dp)) {
                item { if (vm.presets.isEmpty()) Text("Nenhum preset salvo. Monte seu som e toque em \"Salvar\".", color = InkDim) }
                itemsIndexed(vm.presets.toList()) { idx, p ->
                    Row(Modifier.fillMaxWidth().padding(vertical = 2.dp).clip(RoundedCornerShape(10.dp))
                        .background(if (idx == vm.presetIndex) Cyan.copy(alpha = 0.2f) else Panel)
                        .clickable { vm.loadPreset(idx); onClose() }.padding(start = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                        Text("%02d".format(idx + 1), color = InkDim, fontFamily = Mono, fontSize = 13.sp)
                        Spacer(Modifier.width(10.dp))
                        Text(p.name, color = Ink, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                        IconButton(onClick = { vm.deletePreset(idx) }) { Icon(Icons.Rounded.Delete, "Apagar", tint = InkDim) }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = { name = vm.presetName; naming = true }) { Text("Salvar") } },
        dismissButton = { Row { TextButton(onClick = { vm.newPreset(); onClose() }) { Text("Novo") }; TextButton(onClick = onClose) { Text("Fechar") } } },
    )
}
