package com.rarodoce.sonarbass

import android.app.Application
import android.content.Context
import android.net.Uri
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.provider.OpenableColumns
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.AndroidViewModel
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.concurrent.Executors
import kotlin.math.log2
import kotlin.math.roundToInt

class MainViewModel(app: Application) : AndroidViewModel(app) {
    private val prefs = app.getSharedPreferences("sonarbass", Context.MODE_PRIVATE)
    private val main = Handler(Looper.getMainLooper())
    private val io = Executors.newSingleThreadExecutor()
    private val presetsFile = File(app.filesDir, "presets.json")

    // ---------------- efeitos ----------------
    val fx: List<FxDef> = parseFx(Engine.nativeDescribe())
    val fxOn = mutableStateListOf<Boolean>().apply { addAll(fx.map { it.id in DEFAULT_ON }) }
    val fxValues = mutableStateListOf<List<Float>>().apply { addAll(fx.map { d -> d.params.map { it.def } }) }
    val order = mutableStateListOf<Int>().apply { addAll(fx.indices) }
    val fxMeters = mutableStateListOf(*Array(fx.size) { 0f })
    var irName by mutableStateOf(prefs.getString("irName", null)); private set

    // ---------------- presets ----------------
    val presets = mutableStateListOf<Preset>()
    var presetIndex by mutableIntStateOf(-1); private set
    var presetName by mutableStateOf("Sem nome"); private set
    var dirty by mutableStateOf(false); private set

    // ---------------- áudio ----------------
    var hasPermission by mutableStateOf(false)
    var running by mutableStateOf(false); private set
    var inputs by mutableStateOf<List<AudioDev>>(emptyList()); private set
    var outputs by mutableStateOf<List<AudioDev>>(emptyList()); private set
    var inputKey by mutableStateOf(prefs.getString("inputKey", null)); private set
    var outputKey by mutableStateOf(prefs.getString("outputKey", null)); private set
    var inChannel by mutableIntStateOf(prefs.getInt("inChannel", 0)); private set   // 0 = entrada 1, 1 = entrada 2, 2 = as duas
    var inGainDb by mutableFloatStateOf(prefs.getFloat("inGain", 0f)); private set
    var masterDb by mutableFloatStateOf(prefs.getFloat("master", 0f)); private set
    var bufferMul by mutableIntStateOf(prefs.getInt("bufferMul", 2)); private set
    var compatMode by mutableStateOf(prefs.getBoolean("compatMode", false)); private set
    var openedOut by mutableStateOf<String?>(null); private set
    var openedIn by mutableStateOf<String?>(null); private set
    var streamInfo by mutableStateOf(IntArray(14)); private set
    var inLevel by mutableFloatStateOf(0f); private set
    var outLevelL by mutableFloatStateOf(0f); private set
    var outLevelR by mutableFloatStateOf(0f); private set
    var cpu by mutableIntStateOf(0); private set
    private val meterBuf = FloatArray(4 + fx.size)
    private var cpuMax = 0f; private var cpuFrames = 0
    private val devices = AudioDevices(app) { refreshDevices(restartIfNeeded = true) }

    // ---------------- afinador e tap ----------------
    var tunerOpen by mutableStateOf(false); private set
    var tunerHz by mutableFloatStateOf(0f); private set
    var refA by mutableIntStateOf(prefs.getInt("refA", 440)); private set
    var tunerMute by mutableStateOf(prefs.getBoolean("tunerMute", true)); private set
    var bpm by mutableFloatStateOf(prefs.getFloat("bpm", 120f)); private set
    private var taps = ArrayList<Long>()
    private val tunerThread = HandlerThread("afinador").apply { start() }
    private val tunerHandler = Handler(tunerThread.looper)
    private val recent = ArrayDeque<Float>()

    // ---------------- MIDI ----------------
    val mappings = mutableStateListOf<Mapping>()
    var learn by mutableStateOf<Target?>(null); private set
    @Volatile private var learnSnap: Target? = null
    @Volatile private var mapSnap: List<Mapping> = emptyList()
    var midiSources by mutableStateOf<List<MidiSource>>(emptyList()); private set
    var midiConnected by mutableStateOf<MidiSource?>(null); private set
    private val midi = MidiHub(app,
        onSourcesChanged = { l -> main.post { midiSources = l } },
        onConnected = { s -> main.post { midiConnected = s } },
        onMessage = ::onMidi)

    var toast by mutableStateOf<String?>(null)

    init {
        loadLibrary()
        restoreWorking()
        applyAll()
        Engine.nativeSetInput(inGainDb, inChannel)
        Engine.nativeSetMaster(masterDb)
        Engine.nativeSetBpm(bpm)
        midi.preferredKey = prefs.getString("midiKey", null)
        midi.start()
    }

    // =====================================================================================
    // áudio

    /** Chamado depois que o usuário permite o uso da entrada de áudio. */
    fun startAudio() {
        hasPermission = true
        refreshDevices(restartIfNeeded = false)
        devices.start()
        restart()
    }

    private fun refreshDevices(restartIfNeeded: Boolean) {
        val oldIn = pickInput()?.id; val oldOut = pickOutput()?.id
        inputs = devices.inputs(); outputs = devices.outputs()
        if (restartIfNeeded && running && (pickInput()?.id != oldIn || pickOutput()?.id != oldOut)) restart()
    }

    /** Placa escolhida, ou a primeira USB se estiver em automático. */
    private fun pickInput() = inputs.firstOrNull { it.key == inputKey } ?: inputs.firstOrNull { it.isUsb && inputKey == null }
    private fun pickOutput() = outputs.firstOrNull { it.key == outputKey } ?: outputs.firstOrNull { it.isUsb && outputKey == null }

    fun restart() {
        if (!hasPermission) return
        running = Engine.nativeStart(pickInput()?.id ?: 0, pickOutput()?.id ?: 0, bufferMul, compatMode)
        applyAll()
        main.postDelayed({
            streamInfo = Engine.nativeStreamInfo()
            openedOut = if (running) devices.nameOf(streamInfo[4], false) else null
            openedIn = if (running) devices.nameOf(streamInfo[5], true) else null
        }, 400)
        if (!running) toast = "Não consegui abrir a entrada/saída de áudio"
    }

    fun selectInput(d: AudioDev?) { inputKey = d?.key; prefs.edit().putString("inputKey", d?.key).apply(); restart() }
    fun selectOutput(d: AudioDev?) { outputKey = d?.key; prefs.edit().putString("outputKey", d?.key).apply(); restart() }
    fun changeInChannel(c: Int) { inChannel = c; prefs.edit().putInt("inChannel", c).apply(); Engine.nativeSetInput(inGainDb, c) }
    fun changeInGain(db: Float) { inGainDb = db; prefs.edit().putFloat("inGain", db).apply(); Engine.nativeSetInput(db, inChannel) }
    fun changeMaster(db: Float) { masterDb = db; prefs.edit().putFloat("master", db).apply(); Engine.nativeSetMaster(db) }
    fun changeCompat(on: Boolean) { compatMode = on; prefs.edit().putBoolean("compatMode", on).apply(); restart() }
    fun beep() { Engine.nativeBeep() }
    fun changeBuffer(m: Int) { bufferMul = m; prefs.edit().putInt("bufferMul", m).apply(); restart() }

    fun pollMeters() {
        Engine.nativeReadMeters(meterBuf)
        inLevel = decay(inLevel, meterBuf[0]); outLevelL = decay(outLevelL, meterBuf[1]); outLevelR = decay(outLevelR, meterBuf[2])
        cpuMax = maxOf(cpuMax, meterBuf[3])
        if (++cpuFrames >= 24) { cpu = (cpuMax * 100).toInt().coerceIn(0, 999); cpuMax = 0f; cpuFrames = 0 }
        for (i in fx.indices) if (fxMeters[i] != meterBuf[4 + i]) fxMeters[i] = meterBuf[4 + i]
    }

    private fun decay(shown: Float, peak: Float): Float {
        var n = if (peak > shown) peak else shown * 0.88f
        if (n < 0.001f) n = 0f
        return n
    }

    // =====================================================================================
    // efeitos

    private fun applyAll() {
        Engine.nativeSetOrder(order.toIntArray())
        fx.indices.forEach { i ->
            fxValues[i].forEachIndexed { p, v -> Engine.nativeSetParam(i, p, v) }
            Engine.nativeSetOn(i, fxOn[i])
        }
    }

    fun setParam(i: Int, p: Int, v: Float) {
        val d = fx[i].params[p]
        val value = v.coerceIn(d.min, d.max)
        fxValues[i] = fxValues[i].toMutableList().also { it[p] = value }
        Engine.nativeSetParam(i, p, value)
        changed()
    }

    fun toggle(i: Int) = setOn(i, !fxOn[i])
    fun setOn(i: Int, on: Boolean) { fxOn[i] = on; Engine.nativeSetOn(i, on); changed() }

    /** Move o efeito na cadeia (dir = -1 para antes, +1 para depois). */
    fun move(i: Int, dir: Int) {
        val pos = order.indexOf(i); val to = pos + dir
        if (pos < 0 || to !in order.indices) return
        order.removeAt(pos); order.add(to, i)
        Engine.nativeSetOrder(order.toIntArray())
        changed()
    }

    fun resetFx(i: Int) {
        fxValues[i] = fx[i].params.map { it.def }
        fxValues[i].forEachIndexed { p, v -> Engine.nativeSetParam(i, p, v) }
        changed()
    }

    fun importIR(uri: Uri) {
        val ctx = getApplication<Application>()
        val name = ctx.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
            ?.use { c -> if (c.moveToFirst()) c.getString(0) else null } ?: "IR"
        io.execute {
            val dest = File(ctx.filesDir, "ir_atual")
            val ok = runCatching {
                ctx.contentResolver.openInputStream(uri)!!.use { i -> dest.outputStream().use { i.copyTo(it) } }
                loadIRFile(dest)
            }.isSuccess
            main.post {
                if (ok) {
                    irName = name; prefs.edit().putString("irName", name).apply()
                    val cab = fx.indexOfFirst { it.id == "cab" }
                    setParam(cab, 0, fx[cab].params[0].choices.lastIndex.toFloat())   // "IR carregado"
                    toast = "IR \"$name\" carregado"
                } else toast = "Não consegui ler esse IR (use WAV)"
            }
        }
    }

    private fun loadIRFile(f: File) {
        val r = AudioDecoder.decode(f.absolutePath)
        val mono = FloatArray(r.data.size / 2) { (r.data[it * 2] + r.data[it * 2 + 1]) * 0.5f }
        Engine.nativeLoadIR(mono, r.sampleRate)
    }

    private fun loadLibrary() {
        presets.clear()
        if (presetsFile.exists()) runCatching {
            val a = JSONArray(presetsFile.readText())
            for (i in 0 until a.length()) presets.add(Preset.fromJson(a.getJSONObject(i)))
        }
        mappings.clear()
        prefs.getString("mappings", null)?.let { s -> runCatching { val a = JSONArray(s); for (i in 0 until a.length()) Mapping.fromJson(a.getJSONObject(i))?.let(mappings::add) } }
        mapSnap = mappings.toList()
        val ir = File(getApplication<Application>().filesDir, "ir_atual")
        if (ir.exists()) io.execute { runCatching { loadIRFile(ir) } }
    }

    // =====================================================================================
    // presets

    private fun currentAsPreset(name: String) = Preset(
        name, order.map { fx[it].id },
        fx.indices.associate { fx[it].id to FxState(fxOn[it], fxValues[it]) },
    )

    private fun applyPreset(p: Preset) {
        val ids = fx.map { it.id }
        val newOrder = p.order.mapNotNull { id -> ids.indexOf(id).takeIf { it >= 0 } }.toMutableList()
        fx.indices.filter { it !in newOrder }.forEach { newOrder.add(it) }   // efeitos novos vão para o fim
        order.clear(); order.addAll(newOrder)
        fx.forEachIndexed { i, d ->
            val s = p.fx[d.id]
            fxOn[i] = s?.on ?: (d.id in DEFAULT_ON)
            fxValues[i] = d.params.mapIndexed { j, pd -> s?.values?.getOrNull(j) ?: pd.def }
        }
        applyAll()
    }

    fun savePreset(name: String) {
        val clean = name.trim().ifEmpty { "Preset ${presets.size + 1}" }
        val p = currentAsPreset(clean)
        val idx = presets.indexOfFirst { it.name.equals(clean, true) }
        if (idx >= 0) presets[idx] = p else presets.add(p)
        presetIndex = presets.indexOf(p); presetName = clean; dirty = false
        persistPresets(); saveWorking()
        toast = "Preset \"$clean\" salvo"
    }

    fun loadPreset(i: Int) {
        val p = presets.getOrNull(i) ?: return
        applyPreset(p); presetIndex = i; presetName = p.name; dirty = false
        saveWorking()
    }

    fun nextPreset() { if (presets.isNotEmpty()) loadPreset(if (presetIndex < 0) 0 else (presetIndex + 1) % presets.size) }
    fun prevPreset() { if (presets.isNotEmpty()) loadPreset(if (presetIndex <= 0) presets.lastIndex else presetIndex - 1) }

    fun deletePreset(i: Int) {
        if (i !in presets.indices) return
        presets.removeAt(i)
        if (presetIndex == i) { presetIndex = -1; dirty = true } else if (presetIndex > i) presetIndex--
        persistPresets(); saveWorking()
    }

    fun newPreset() {
        applyPreset(Preset("Novo", fx.map { it.id }, emptyMap()))
        presetIndex = -1; presetName = "Novo"; dirty = true; saveWorking()
    }

    private fun persistPresets() {
        val json = JSONArray().apply { presets.forEach { put(it.toJson()) } }.toString()
        io.execute { presetsFile.writeText(json) }
    }

    private val saveTask = Runnable { saveWorking() }
    private fun changed() { dirty = true; main.removeCallbacks(saveTask); main.postDelayed(saveTask, 500) }

    /** A pedaleira lembra como estava ao abrir de novo. */
    private fun saveWorking() {
        prefs.edit().putString("working", currentAsPreset(presetName).toJson().toString())
            .putInt("presetIndex", presetIndex).putBoolean("dirty", dirty).apply()
    }

    private fun restoreWorking() {
        val s = prefs.getString("working", null) ?: return
        runCatching {
            val p = Preset.fromJson(JSONObject(s))
            applyPreset(p); presetName = p.name
            presetIndex = prefs.getInt("presetIndex", -1).takeIf { it in presets.indices } ?: -1
            dirty = prefs.getBoolean("dirty", false)
        }
    }

    // =====================================================================================
    // afinador e tap tempo

    fun openTuner(open: Boolean) {
        tunerOpen = open
        Engine.nativeSetTunerMute(open && tunerMute)
        if (open) tunerHandler.post(tunerLoop) else { tunerHandler.removeCallbacks(tunerLoop); tunerHz = 0f }
    }

    private val tunerLoop = object : Runnable {
        override fun run() {
            val f = Engine.nativeTuner()
            if (f > 0) { recent.addLast(f); if (recent.size > 3) recent.removeFirst() } else recent.clear()
            val med = if (recent.isEmpty()) 0f else recent.sorted()[recent.size / 2]
            main.post { tunerHz = med }
            if (tunerOpen) tunerHandler.postDelayed(this, 60)
        }
    }

    fun changeRefA(a: Int) { refA = a.coerceIn(430, 450); prefs.edit().putInt("refA", refA).apply() }
    fun changeTunerMute(m: Boolean) { tunerMute = m; prefs.edit().putBoolean("tunerMute", m).apply(); Engine.nativeSetTunerMute(tunerOpen && m) }

    /** Nota e desvio em cents para a frequência atual. */
    fun tunerNote(): Pair<String, Float>? {
        if (tunerHz <= 0) return null
        val n = 12 * log2(tunerHz / refA) + 69
        val r = n.roundToInt()
        val names = arrayOf("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
        return names[((r % 12) + 12) % 12] + (r / 12 - 1) to (n - r) * 100
    }

    fun tap() {
        val now = System.currentTimeMillis()
        if (taps.isNotEmpty() && now - taps.last() > 2000) taps.clear()
        taps.add(now); if (taps.size > 5) taps.removeAt(0)
        if (taps.size >= 2) {
            val avg = (taps.last() - taps.first()).toFloat() / (taps.size - 1)
            bpm = (60000f / avg).coerceIn(30f, 300f)
            Engine.nativeSetBpm(bpm)
            prefs.edit().putFloat("bpm", bpm).apply()
        }
    }

    // =====================================================================================
    // MIDI

    private fun onMidi(status: Int, d1: Int, d2: Int) {
        val type = status and 0xF0; val ch = status and 0x0F
        val kind = when (type) { 0xB0 -> SourceKind.CC; 0x90 -> SourceKind.NOTE; else -> return }
        val pressed = kind == SourceKind.CC || d2 > 0
        learnSnap?.let { t ->
            if (kind == SourceKind.NOTE && !pressed) return
            main.post { finishLearn(Mapping(kind, ch, d1, t)) }
            return
        }
        val hits = mapSnap.filter { it.matches(kind, ch, d1) }
        if (hits.isNotEmpty()) main.post { hits.forEach { applyMapping(it.target, d2, pressed, kind) } }
    }

    private fun applyMapping(t: Target, value: Int, pressed: Boolean, kind: SourceKind) {
        val v = value / 127f
        val i = fx.indexOfFirst { it.id == t.fx }
        when (t.kind) {
            // botão CC: 127 liga, 0 desliga; pad/nota: cada toque alterna
            TargetKind.FX_TOGGLE -> if (i >= 0) { if (kind == SourceKind.CC) setOn(i, value >= 64) else if (pressed) toggle(i) }
            TargetKind.PARAM -> if (i >= 0) { val p = fx[i].index(t.param); if (p >= 0) setParam(i, p, fx[i].params[p].fromPos(v)) }
            TargetKind.PRESET_NEXT -> if (pressed && value > 0) nextPreset()
            TargetKind.PRESET_PREV -> if (pressed && value > 0) prevPreset()
            TargetKind.TAP -> if (pressed && value > 0) tap()
            TargetKind.TUNER -> if (pressed && value > 0) openTuner(!tunerOpen)
            TargetKind.MASTER -> changeMaster(-40f + v * 46f)
            TargetKind.RECORD -> if (pressed && value > 0) toggleRecording()
        }
    }

    fun startLearn(t: Target) { learn = t; learnSnap = t }
    fun cancelLearn() { learn = null; learnSnap = null }
    fun mappingFor(t: Target) = mappings.firstOrNull { it.target == t }
    fun removeMapping(m: Mapping) { mappings.remove(m); saveMappings() }

    private fun finishLearn(m: Mapping) {
        mappings.removeAll { (it.kind == m.kind && it.channel == m.channel && it.number == m.number) || it.target == m.target }
        mappings.add(m); saveMappings(); cancelLearn()
    }

    private fun saveMappings() {
        mapSnap = mappings.toList()
        prefs.edit().putString("mappings", JSONArray().apply { mappings.forEach { put(it.toJson()) } }.toString()).apply()
    }

    fun connectMidi(s: MidiSource) { midi.preferredKey = s.key; prefs.edit().putString("midiKey", s.key).apply(); midi.connect(s) }

    // ---------------- gravação ----------------

    var recording by mutableStateOf(false); private set
    var recSeconds by mutableStateOf(0); private set
    /** Também salva o sinal limpo do baixo (DI), para reamplificar depois. */
    var recordDi by mutableStateOf(prefs.getBoolean("recordDi", false)); private set
    fun changeRecordDi(on: Boolean) { recordDi = on; prefs.edit().putBoolean("recordDi", on).apply() }

    fun toggleRecording() = if (recording) stopRecording() else startRecording()

    private fun startRecording() {
        val ctx = getApplication<Application>()
        val wet = File(ctx.cacheDir, "gravacao.wav")
        val dry = File(ctx.cacheDir, "gravacao_di.wav")
        val withDi = recordDi
        val rate = Engine.nativeStreamInfo()[0].takeIf { it > 0 } ?: 48000
        recording = true; recSeconds = 0
        Engine.nativeRecord(true)
        Thread({
            val buf = FloatArray(3 * 8192)
            val bw = java.nio.ByteBuffer.allocate(8192 * 6).order(java.nio.ByteOrder.LITTLE_ENDIAN)
            val bd = java.nio.ByteBuffer.allocate(8192 * 3).order(java.nio.ByteOrder.LITTLE_ENDIAN)
            var frames = 0L
            val fw = java.io.RandomAccessFile(wet, "rw"); fw.setLength(0); fw.write(ByteArray(44))
            val fd = if (withDi) java.io.RandomAccessFile(dry, "rw").also { it.setLength(0); it.write(ByteArray(44)) } else null
            var lastTick = 0L
            while (true) {
                val n = Engine.nativeRecRead(buf)
                if (n > 0) {
                    bw.clear(); bd.clear()
                    var i = 0
                    while (i < n) {   // WAV 24 bits: estéreo com efeitos + mono limpo
                        put24(bw, buf[i]); put24(bw, buf[i + 1])
                        if (fd != null) put24(bd, buf[i + 2])
                        i += 3
                    }
                    fw.write(bw.array(), 0, bw.position())
                    fd?.write(bd.array(), 0, bd.position())
                    frames += n / 3
                } else if (!recording) break
                else Thread.sleep(25)
                val secs = frames / rate
                if (secs != lastTick) { lastTick = secs; main.post { recSeconds = secs.toInt() } }
            }
            wavHeader(fw, frames, rate, 2); fw.close()
            fd?.let { wavHeader(it, frames, rate, 1); it.close() }
            val stamp = java.text.SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", java.util.Locale.US).format(java.util.Date())
            val where = saveToMusic(wet, "SonarBass_$stamp.wav")
            if (withDi) saveToMusic(dry, "SonarBass_${stamp}_DI.wav")
            main.post { toast = if (where != null) "Gravação salva em $where" else "Não consegui salvar a gravação" }
        }, "gravacao").apply { priority = Thread.NORM_PRIORITY + 1; start() }
    }

    fun stopRecording() {
        if (!recording) return
        recording = false
        Engine.nativeRecord(false)
    }

    private fun put24(b: java.nio.ByteBuffer, x: Float) {
        val v = (x.coerceIn(-1f, 1f) * 8_388_607f).toInt()
        b.put(v.toByte()); b.put((v shr 8).toByte()); b.put((v shr 16).toByte())
    }

    private fun wavHeader(f: java.io.RandomAccessFile, frames: Long, rate: Int, ch: Int) {
        val data = frames * ch * 3
        val h = java.nio.ByteBuffer.allocate(44).order(java.nio.ByteOrder.LITTLE_ENDIAN)
        h.put("RIFF".toByteArray()); h.putInt((36 + data).toInt()); h.put("WAVE".toByteArray())
        h.put("fmt ".toByteArray()); h.putInt(16); h.putShort(1); h.putShort(ch.toShort()); h.putInt(rate)
        h.putInt(rate * ch * 3); h.putShort((ch * 3).toShort()); h.putShort(24)
        h.put("data".toByteArray()); h.putInt(data.toInt())
        f.seek(0); f.write(h.array())
    }

    /** Copia para Música/SonarBass (Android 10+) ou a pasta de música do app. Retorna onde salvou. */
    private fun saveToMusic(tmp: File, name: String): String? {
        val ctx = getApplication<Application>()
        val r = runCatching {
            if (android.os.Build.VERSION.SDK_INT >= 29) {
                val values = android.content.ContentValues().apply {
                    put(android.provider.MediaStore.Audio.Media.DISPLAY_NAME, name)
                    put(android.provider.MediaStore.Audio.Media.MIME_TYPE, "audio/wav")
                    put(android.provider.MediaStore.Audio.Media.RELATIVE_PATH, "Music/SonarBass")
                }
                val uri = ctx.contentResolver.insert(android.provider.MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, values)!!
                ctx.contentResolver.openOutputStream(uri)!!.use { out -> tmp.inputStream().use { it.copyTo(out, 1 shl 16) } }
                "Música/SonarBass"
            } else {
                val dir = ctx.getExternalFilesDir(android.os.Environment.DIRECTORY_MUSIC)!!
                tmp.copyTo(File(dir, name), overwrite = true)
                dir.absolutePath
            }
        }.getOrNull()
        tmp.delete()
        return r
    }

    override fun onCleared() {
        stopRecording()
        saveWorking()
        midi.release(); devices.stop(); tunerThread.quitSafely()
        Engine.nativeStop()
        io.shutdown()
    }
}
