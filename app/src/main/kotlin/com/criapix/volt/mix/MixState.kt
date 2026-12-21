package com.criapix.volt.mix

import com.criapix.volt.accomp.AccompState
import com.criapix.volt.accomp.Layers
import java.io.File
import kotlin.math.log10
import kotlin.math.pow
import kotlin.math.roundToInt
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/** The three mix buses (engine bus 0 synth, 1 drums, 2 accompaniment). */
object MixBus {
  const val SYNTH = 0
  const val DRUMS = 1
  const val ACCOMP = 2
  const val COUNT = 3
  val LABELS = listOf("INSTRUMENTO", "BATERIA", "ACOMP")
}

/** What the mixer needs from the engine (Native in the app, a fake in tests). */
interface MixOut {
  /** Sets the linear gain of [bus]. False when the engine queue is full. */
  fun level(bus: Int, gain: Float): Boolean
  /** Fills 3 ints: each bus's block peak after its gain * 1000. */
  fun state(out: IntArray)
}

/**
 * The fader law. Position 0..1 (bottom to top): below [OFF_BELOW] the bus is off (−∞); from there to [UNITY_POS] the level
 * climbs from [MIN_DB] to 0 dB; the last stretch goes from 0 dB up to [MAX_DB]. Values snap to [STEP_DB] so 0 dB is reachable.
 */
object MixScale {
  const val MIN_DB = -40f
  const val MAX_DB = 6f
  /** The stored level of an "off" bus. */
  const val OFF_DB = -100f
  const val UNITY_POS = 0.78f
  const val OFF_BELOW = 0.02f
  const val STEP_DB = 0.5f

  fun isOff(db: Float) = db <= OFF_DB

  fun posToDb(pos: Float): Float {
    val p = pos.coerceIn(0f, 1f)
    if (p < OFF_BELOW) return OFF_DB
    val raw = if (p <= UNITY_POS) MIN_DB + (p - OFF_BELOW) / (UNITY_POS - OFF_BELOW) * -MIN_DB
    else (p - UNITY_POS) / (1f - UNITY_POS) * MAX_DB
    return ((raw / STEP_DB).roundToInt() * STEP_DB).coerceIn(MIN_DB, MAX_DB)
  }

  fun dbToPos(db: Float): Float {
    if (isOff(db)) return 0f
    val d = db.coerceIn(MIN_DB, MAX_DB)
    return if (d <= 0f) OFF_BELOW + (d - MIN_DB) / -MIN_DB * (UNITY_POS - OFF_BELOW)
    else UNITY_POS + d / MAX_DB * (1f - UNITY_POS)
  }

  /** The linear gain of [db]; 0 when off. */
  fun gain(db: Float): Float = if (isOff(db)) 0f else 10f.pow(db / 20f)

  /** A linear peak (1 = 0 dB) as a fader-scale position, for the meters. */
  fun peakToPos(peak: Float): Float = if (peak <= 0.0001f) 0f else dbToPos((20f * log10(peak)).coerceAtLeast(MIN_DB))

  /** "0 dB", "−12 dB", "+3 dB", "−6,5 dB", "−∞". */
  fun format(db: Float): String {
    if (isOff(db)) return "−∞"
    val r = (db / STEP_DB).roundToInt() * STEP_DB
    val body = if (r % 1f == 0f) r.toInt().toString().removePrefix("-") else "%.1f".format(java.util.Locale.ROOT, kotlin.math.abs(r)).replace('.', ',')
    return when {
      r > 0f -> "+$body dB"
      r < 0f -> "−$body dB"
      else -> "0 dB"
    }
  }
}

data class MixBusState(val db: Float = 0f, val muted: Boolean = false) {
  /** The gain the engine gets: silent when muted or off. */
  val gain: Float get() = if (muted) 0f else MixScale.gain(db)
}

@Serializable
private data class MixBusFile(val db: Float = 0f, val muted: Boolean = false)

/** mix-session.json. Unknown keys are ignored and missing ones take these defaults. */
@Serializable
private data class MixSessionFile(val buses: List<MixBusFile> = emptyList())

/**
 * The global mixer: a level and a mute per bus, independent of preset, kit and rhythm, saved in its own file. No Android
 * types: unit-tested on the JVM. Call from the UI thread.
 */
class MixState(
  private val out: MixOut,
  private val sessionFile: File,
  private val log: (String) -> Unit = {},
) {
  private val _buses = MutableStateFlow(List(MixBus.COUNT) { MixBusState() })
  private val _peaks = MutableStateFlow(List(MixBus.COUNT) { 0f })
  private val buf = IntArray(MixBus.COUNT)
  // A gain the engine queue refused, retried by [poll].
  private val pending = BooleanArray(MixBus.COUNT)

  val buses: StateFlow<List<MixBusState>> = _buses
  /** Each bus's peak after its gain (1 = 0 dB, up to 4), refreshed by [poll]. */
  val peaks: StateFlow<List<Float>> = _peaks

  private fun send(bus: Int) { pending[bus] = !out.level(bus, _buses.value[bus].gain) }
  private fun update(bus: Int, fn: (MixBusState) -> MixBusState) {
    _buses.value = _buses.value.mapIndexed { i, s -> if (i == bus) fn(s) else s }
    send(bus)
  }

  fun setDb(bus: Int, db: Float) {
    if (bus !in 0 until MixBus.COUNT) return
    val v = if (MixScale.isOff(db)) MixScale.OFF_DB else db.coerceIn(MixScale.MIN_DB, MixScale.MAX_DB)
    update(bus) { it.copy(db = v) }
  }

  /** The fader position 0..1 (see [MixScale]). */
  fun setPosition(bus: Int, pos: Float) = setDb(bus, MixScale.posToDb(pos))
  fun position(bus: Int): Float = MixScale.dbToPos(_buses.value[bus].db)

  fun setMute(bus: Int, on: Boolean) {
    if (bus !in 0 until MixBus.COUNT) return
    update(bus) { it.copy(muted = on) }
  }

  /** Back to 0 dB (the double tap). The mute is left as it is. */
  fun reset(bus: Int) = setDb(bus, 0f)

  /** Retries refused gains, then reads the bus peaks. Call with the other states' poll. */
  fun poll() {
    for (b in 0 until MixBus.COUNT) if (pending[b]) send(b)
    out.state(buf)
    _peaks.value = List(MixBus.COUNT) { buf[it] / 1000f }
  }

  /** Sends every bus's gain again (after the audio stream restarts). */
  fun reapply() { for (b in 0 until MixBus.COUNT) send(b) }

  /** Loads mix-session.json (defaults when missing or corrupt) and sends everything to the engine. */
  fun restore() {
    val f = if (sessionFile.exists()) runCatching { sessionJson.decodeFromString(MixSessionFile.serializer(), sessionFile.readText()) }
      .onFailure { log("MIX sessão ilegível: ${it.message}") }.getOrNull() else null
    if (f != null) {
      _buses.value = List(MixBus.COUNT) { i ->
        val s = f.buses.getOrNull(i) ?: return@List MixBusState()
        val db = if (s.db.isNaN()) 0f else if (MixScale.isOff(s.db)) MixScale.OFF_DB else s.db.coerceIn(MixScale.MIN_DB, MixScale.MAX_DB)
        MixBusState(db, s.muted)
      }
    }
    reapply()
  }

  /** Writes mix-session.json. */
  fun persist() {
    runCatching {
      val file = MixSessionFile(_buses.value.map { MixBusFile(it.db, it.muted) })
      sessionFile.absoluteFile.parentFile?.mkdirs()
      val tmp = File(sessionFile.absoluteFile.parentFile, sessionFile.name + ".tmp")
      tmp.writeText(sessionJson.encodeToString(MixSessionFile.serializer(), file))
      if (!tmp.renameTo(sessionFile)) { sessionFile.delete(); tmp.renameTo(sessionFile) }
    }.onFailure { log("MIX não salvou a sessão: ${it.message}") }
  }

  private companion object {
    val sessionJson = Json { ignoreUnknownKeys = true; encodeDefaults = true }
  }
}

/** The MIDI Learn targets of the mixer (Target.Param names) and where a controller value goes. */
object MixTargets {
  const val SYNTH = "mix.synth"
  const val DRUMS = "mix.drums"
  const val ACCOMP = "mix.accomp"
  const val BASS = "mix.bass"
  const val CHORD = "mix.chord"
  const val PAD = "mix.pad"
  const val PREFIX = "mix."
  val BUSES = listOf(SYNTH, DRUMS, ACCOMP)
  val LAYERS = listOf(BASS, CHORD, PAD)

  fun isMix(name: String) = name.startsWith(PREFIX)

  /** "Volume INSTRUMENTO · MIXER"; null for a name that is not a mixer target. */
  fun label(name: String): String? {
    BUSES.indexOf(name).takeIf { it >= 0 }?.let { return "Volume ${MixBus.LABELS[it]} · MIXER" }
    LAYERS.indexOf(name).takeIf { it >= 0 }?.let { return "Volume ${Layers.LABELS[it]} · MIXER" }
    return null
  }

  /** Moves the fader named [name] to [pos] (0..1; a CC is value / 127). False for an unknown name. Call from the UI thread. */
  fun apply(name: String, pos: Float, mix: MixState, accomp: AccompState?): Boolean {
    BUSES.indexOf(name).takeIf { it >= 0 }?.let { mix.setPosition(it, pos); return true }
    LAYERS.indexOf(name).takeIf { it >= 0 }?.let { accomp?.setLevel(it, pos); return true }
    return false
  }
}
