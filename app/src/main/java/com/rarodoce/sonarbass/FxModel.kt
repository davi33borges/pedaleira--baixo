package com.rarodoce.sonarbass

import org.json.JSONArray
import org.json.JSONObject
import kotlin.math.ln
import kotlin.math.exp
import kotlin.math.roundToInt

enum class ParamType { KNOB, CHOICE, TOGGLE }

data class ParamDef(
    val key: String, val name: String, val unit: String,
    val min: Float, val max: Float, val def: Float,
    val type: ParamType, val log: Boolean, val choices: List<String>,
) {
    /** Valor -> posição do knob (0..1). */
    fun toPos(v: Float): Float = if (log && min > 0) ((ln(v / min)) / ln(max / min)).coerceIn(0f, 1f)
        else ((v - min) / (max - min)).coerceIn(0f, 1f)
    fun fromPos(p: Float): Float = if (log && min > 0) (min * exp(p.coerceIn(0f, 1f) * ln(max / min)))
        else min + p.coerceIn(0f, 1f) * (max - min)

    fun format(v: Float): String = when (type) {
        ParamType.CHOICE -> choices.getOrElse(v.roundToInt()) { "?" }
        ParamType.TOGGLE -> if (v > 0.5f) "Ligado" else "Desligado"
        ParamType.KNOB -> when {
            unit == "Hz" && v >= 1000 -> "%.1fk Hz".format(v / 1000)
            unit == "Hz" -> "${v.roundToInt()} Hz"
            unit == "ms" && v < 10 -> "%.1f ms".format(v)
            unit == "dB" -> (if (v > 0.05f) "+" else "") + "%.1f dB".format(v)
            unit == ":1" -> "%.1f:1".format(v)
            unit == "Q" -> "Q %.2f".format(v)
            unit == "s" -> "%.1f s".format(v)
            unit == "%" -> "${v.roundToInt()}%"
            max - min <= 5 -> "%.2f %s".format(v, unit).trim()
            else -> "${v.roundToInt()} $unit".trim()
        }
    }
}

data class FxDef(val id: String, val name: String, val stereo: Boolean, val params: List<ParamDef>) {
    fun index(key: String) = params.indexOfFirst { it.key == key }
}

fun parseFx(json: String): List<FxDef> {
    val a = JSONArray(json)
    return (0 until a.length()).map { i ->
        val o = a.getJSONObject(i)
        val ps = o.getJSONArray("params")
        FxDef(o.getString("id"), o.getString("name"), o.getBoolean("stereo"), (0 until ps.length()).map { j ->
            val p = ps.getJSONObject(j)
            ParamDef(
                p.getString("key"), p.getString("name"), p.getString("unit"),
                p.getDouble("min").toFloat(), p.getDouble("max").toFloat(), p.getDouble("def").toFloat(),
                ParamType.entries[p.getInt("type")], p.getBoolean("log"),
                p.getString("choices").split("|").filter { it.isNotEmpty() },
            )
        })
    }
}

/** Estado de um efeito na pedaleira. */
data class FxState(val on: Boolean, val values: List<Float>)

/** Um preset: ordem da cadeia + estado de cada efeito (pela id, para sobreviver a versões novas). */
data class Preset(val name: String, val order: List<String>, val fx: Map<String, FxState>) {
    fun toJson() = JSONObject().apply {
        put("name", name)
        put("order", JSONArray(order))
        put("fx", JSONObject().apply {
            fx.forEach { (id, s) -> put(id, JSONObject().apply { put("on", s.on); put("v", JSONArray(s.values.map { it.toDouble() })) }) }
        })
    }
    companion object {
        fun fromJson(o: JSONObject): Preset {
            val ord = o.getJSONArray("order").let { a -> (0 until a.length()).map { a.getString(it) } }
            val fxo = o.getJSONObject("fx")
            val m = fxo.keys().asSequence().associateWith { k ->
                val s = fxo.getJSONObject(k)
                val v = s.getJSONArray("v")
                FxState(s.getBoolean("on"), (0 until v.length()).map { v.getDouble(it).toFloat() })
            }
            return Preset(o.optString("name", "Preset"), ord, m)
        }
    }
}

/** Parâmetros resumidos no pedal (até 2), pela chave. */
val PEDAL_SUMMARY = mapOf(
    "gate" to listOf("thresh", "release"),
    "comp" to listOf("ratio", "thresh"),
    "oct" to listOf("sub1", "up"),
    "drive" to listOf("type", "gain"),
    "eq" to listOf("b1g", "b3g"),
    "amp" to listOf("model", "gain"),
    "cab" to listOf("type", "mix"),
    "chorus" to listOf("rate", "mix"),
    "delay" to listOf("time", "mix"),
    "reverb" to listOf("type", "mix"),
)

/** Ligados por padrão num preset novo: o básico para baixo. */
val DEFAULT_ON = setOf("comp", "eq", "amp", "cab")

// ---------------- MIDI ----------------

enum class TargetKind(val label: String, val continuous: Boolean) {
    FX_TOGGLE("Liga/desliga", false),
    PARAM("Parâmetro", true),
    PRESET_NEXT("Próximo preset", false),
    PRESET_PREV("Preset anterior", false),
    TAP("Tap tempo", false),
    TUNER("Afinador", false),
    MASTER("Volume geral", true),
    RECORD("Gravar", false),
}

data class Target(val kind: TargetKind, val fx: String = "", val param: String = "")

enum class SourceKind { CC, NOTE }

data class Mapping(val kind: SourceKind, val channel: Int, val number: Int, val target: Target) {
    fun shortLabel() = if (kind == SourceKind.CC) "CC $number" else "Nota $number"
    fun matches(k: SourceKind, ch: Int, n: Int) = kind == k && channel == ch && number == n
    fun toJson() = JSONObject().apply {
        put("kind", kind.name); put("ch", channel); put("n", number)
        put("t", target.kind.name); put("fx", target.fx); put("p", target.param)
    }
    companion object {
        fun fromJson(o: JSONObject) = runCatching {
            Mapping(SourceKind.valueOf(o.getString("kind")), o.getInt("ch"), o.getInt("n"),
                Target(TargetKind.valueOf(o.getString("t")), o.optString("fx"), o.optString("p")))
        }.getOrNull()
    }
}
