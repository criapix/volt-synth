package com.criapix.volt.accomp

import com.criapix.volt.drums.Ritmo
import java.io.File
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/** Where the layers' sounds come from: the synth preset library (the app wires PresetLibrary + PresetCodec). */
interface LayerPresets {
  /** Every preset a layer may use: (id, name, category). */
  fun all(): List<LayerPresetRef>
  /** The normalized synth values of preset [id] (a full id, or a factory stem like "011-baixo-redondo"), null when unknown. */
  fun values(id: String): FloatArray?
  /** The full id for [id] (a stem resolves to its factory id), null when unknown. */
  fun resolve(id: String): String?
  /** True for presets heavy on CPU (acomp design 7.7: marked ⚠ in the picker). */
  fun heavy(id: String): Boolean = false
}

data class LayerPresetRef(val id: String, val name: String, val category: String)

/** The sound of one layer. */
data class LayerSlot(
  val presetId: String? = null,
  val presetName: String = "—",
  val level: Float = 0.8f,
  val muted: Boolean = false,
  val octave: Int = 0,
)

@Serializable
private data class LayerSlotFile(
  val presetId: String? = null,
  val level: Float = 0.8f,
  val muted: Boolean = false,
  val octave: Int = 0,
)

/** accomp-session.json (acomp design 9). Unknown keys are ignored and missing ones take these defaults. */
@Serializable
private data class AccompSessionFile(
  val mode: Int = AccMode.MANUAL,
  val split: Int = AccompView.DEFAULT_SPLIT,
  val memory: Boolean = true,
  val lockedKey: Int = -1,
  val layers: List<LayerSlotFile> = emptyList(),
  val timbreLock: Boolean = false,
)

/**
 * The accompaniment's UI state (acomp design 8 and 9). No Android types: unit-tested on the JVM. Call from the UI thread.
 *
 * SPINE CONTRACT (plan 9): the UI front codes against this API; front K-ACC fills in the bodies (preset loading,
 * retries when the engine queue is full, the session file, the timbre lock, [onRitmo]).
 */
class AccompState(
  private val out: AccompOut,
  private val presets: LayerPresets,
  private val sessionFile: File,
  private val log: (String) -> Unit = {},
) {
  private val _mode = MutableStateFlow(AccMode.MANUAL)
  private val _split = MutableStateFlow(AccompView.DEFAULT_SPLIT)
  private val _memory = MutableStateFlow(true)
  private val _lockedKey = MutableStateFlow(-1)
  private val _layers = MutableStateFlow(List(Layers.COUNT) { LayerSlot() })
  private val _timbreLock = MutableStateFlow(false)
  private val _view = MutableStateFlow(AccompView())
  private val buf = IntArray(AccompView.STATE_INTS)

  val mode: StateFlow<Int> = _mode
  val split: StateFlow<Int> = _split
  val memory: StateFlow<Boolean> = _memory
  /** -1 = the key is detected (AUTO); 0..11 major, 12..23 minor = locked. */
  val lockedKey: StateFlow<Int> = _lockedKey
  val layers: StateFlow<List<LayerSlot>> = _layers
  val timbreLock: StateFlow<Boolean> = _timbreLock
  /** What the engine reports (chord, detected key, learning split...), refreshed by [poll]. */
  val view: StateFlow<AccompView> = _view

  fun presetList(): List<LayerPresetRef> = presets.all()
  fun isHeavy(id: String): Boolean = presets.heavy(id)

  fun setMode(m: Int) { _mode.value = m.coerceIn(AccMode.MANUAL, AccMode.SPLIT); out.cmd(AccCmd.MODE, 0, _mode.value.toFloat()) }
  /** MANUAL → AUTO → SPLIT → MANUAL (the MIDI action). */
  fun cycleMode() = setMode((_mode.value + 1) % 3)
  fun setSplit(note: Int) { _split.value = note.coerceIn(0, 127); out.cmd(AccCmd.SPLIT, 0, _split.value.toFloat()) }
  /** The next key pressed sets the split (it does not sound). */
  fun learnSplit() = out.cmd(AccCmd.LEARN_SPLIT, 0, 0f)
  fun setMemory(on: Boolean) { _memory.value = on; out.cmd(AccCmd.MEMORY, 0, if (on) 1f else 0f) }
  fun toggleMemory() = setMemory(!_memory.value)
  /** [key] -1 = detect; 0..23 = lock to that key. */
  fun setKey(key: Int) { _lockedKey.value = key.coerceIn(-1, 23); out.cmd(AccCmd.KEY, 0, _lockedKey.value.toFloat()) }
  /** Locks the detected key, or unlocks (the MIDI action and the 🔒 next to the key). */
  fun toggleKeyLock() = setKey(if (_lockedKey.value >= 0) -1 else _view.value.key)

  /** The sounds a layer gets when neither the session nor the rhythm names one (all light, see the plan 9 stems). */
  private val defaultStems = listOf("011-baixo-redondo", "071-piano-eletrico", "050-cordas-suaves")

  // A patch the engine queue refused, per layer, retried by [poll].
  private val pendingPatch = arrayOfNulls<FloatArray>(Layers.COUNT)

  private fun slotOf(layer: Int) = _layers.value[layer]
  private fun updateSlot(layer: Int, fn: (LayerSlot) -> LayerSlot) {
    _layers.value = _layers.value.mapIndexed { i, s -> if (i == layer) fn(s) else s }
  }

  private fun sendPatch(layer: Int, values: FloatArray) {
    pendingPatch[layer] = if (out.layerPatch(layer, values)) null else values
  }

  /**
   * Gives [layer] the sound of preset [id] (a full id or a factory stem). An unknown or unreadable preset is logged and
   * leaves the layer as it was. A full engine queue is retried by [poll].
   */
  fun setLayerPreset(layer: Int, id: String) {
    if (layer !in 0 until Layers.COUNT) return
    val full = presets.resolve(id)
    val values = full?.let { presets.values(it) }
    if (full == null || values == null) { log("ACOMP preset '$id' não carregou (camada ${Layers.LABELS[layer]})"); return }
    val name = presets.all().firstOrNull { it.id == full }?.name ?: full
    updateSlot(layer) { it.copy(presetId = full, presetName = name) }
    sendPatch(layer, values)
  }

  /** 0..1 (the engine default is 0.8). */
  fun setLevel(layer: Int, level: Float) {
    if (layer !in 0 until Layers.COUNT) return
    val v = level.coerceIn(0f, 1f)
    updateSlot(layer) { it.copy(level = v) }
    out.cmd(AccCmd.LAYER_LEVEL, layer, v)
  }

  fun setMute(layer: Int, on: Boolean) {
    if (layer !in 0 until Layers.COUNT) return
    updateSlot(layer) { it.copy(muted = on) }
    out.cmd(AccCmd.LAYER_MUTE, layer, if (on) 1f else 0f)
  }

  /** -1, 0 or +1 octave (clamped). */
  fun setOctave(layer: Int, octave: Int) {
    if (layer !in 0 until Layers.COUNT) return
    val o = octave.coerceIn(-1, 1)
    updateSlot(layer) { it.copy(octave = o) }
    out.cmd(AccCmd.LAYER_OCTAVE, layer, o.toFloat())
  }

  /** With the lock closed, choosing another rhythm does not change the layers' sounds. */
  fun setTimbreLock(on: Boolean) { _timbreLock.value = on }

  /**
   * DrumState.onRitmoLoaded: a rhythm was loaded. When [chosen] (picked by the user, or the first start) and the timbre
   * lock is open, its suggested presets go to the layers (a null entry keeps the layer's sound). When not chosen (a
   * session restore brought it back) only layers that have no sound yet take its presets.
   */
  fun onRitmo(r: Ritmo, chosen: Boolean) {
    if (chosen && _timbreLock.value) return
    for (layer in 0 until Layers.COUNT) {
      val id = r.presets.getOrNull(layer) ?: continue
      if (!chosen && slotOf(layer).presetId != null) continue
      setLayerPreset(layer, id)
    }
  }

  /** Reads the engine state, first retrying the layer patches the engine queue refused. Call with DrumState.poll. */
  fun poll() {
    for (layer in 0 until Layers.COUNT) pendingPatch[layer]?.let { sendPatch(layer, it) }
    out.state(buf)
    _view.value = AccompView.of(buf)
  }

  /** Sends everything again (after the audio stream restarts): mode, split, memory, key, and each layer's sound and mix. */
  fun reapply() {
    out.cmd(AccCmd.MODE, 0, _mode.value.toFloat())
    out.cmd(AccCmd.SPLIT, 0, _split.value.toFloat())
    out.cmd(AccCmd.MEMORY, 0, if (_memory.value) 1f else 0f)
    out.cmd(AccCmd.KEY, 0, _lockedKey.value.toFloat())
    for (layer in 0 until Layers.COUNT) {
      val s = slotOf(layer)
      s.presetId?.let { id -> presets.values(id)?.let { sendPatch(layer, it) } }
      out.cmd(AccCmd.LAYER_LEVEL, layer, s.level)
      out.cmd(AccCmd.LAYER_MUTE, layer, if (s.muted) 1f else 0f)
      out.cmd(AccCmd.LAYER_OCTAVE, layer, s.octave.toFloat())
    }
  }

  /**
   * Loads accomp-session.json and sends everything to the engine. Without a session the defaults stand (MANUAL, split
   * 54, memory on, and the layer sounds the first rhythm loaded brought through [onRitmo], which runs before this
   * because DrumState.restore comes first). With one, the session overrides what [onRitmo] set. Layers still without
   * a sound get the default stems.
   */
  fun restore() {
    val f = if (sessionFile.exists()) runCatching { sessionJson.decodeFromString(AccompSessionFile.serializer(), sessionFile.readText()) }
      .onFailure { log("ACOMP sessão ilegível: ${it.message}") }.getOrNull() else null
    if (f != null) {
      _mode.value = f.mode.coerceIn(AccMode.MANUAL, AccMode.SPLIT)
      _split.value = f.split.coerceIn(0, 127)
      _memory.value = f.memory
      _lockedKey.value = f.lockedKey.coerceIn(-1, 23)
      _timbreLock.value = f.timbreLock
      for (layer in 0 until Layers.COUNT) {
        val sf = f.layers.getOrNull(layer) ?: continue
        val full = sf.presetId?.let { presets.resolve(it) }
        val name = full?.let { id -> presets.all().firstOrNull { it.id == id }?.name }
        updateSlot(layer) { cur ->
          cur.copy(
            presetId = full ?: cur.presetId, presetName = if (full != null) name ?: full else cur.presetName,
            level = sf.level.coerceIn(0f, 1f), muted = sf.muted, octave = sf.octave.coerceIn(-1, 1),
          )
        }
      }
    }
    for (layer in 0 until Layers.COUNT) {
      if (slotOf(layer).presetId != null) continue
      val full = presets.resolve(defaultStems[layer]) ?: continue
      updateSlot(layer) { it.copy(presetId = full, presetName = presets.all().firstOrNull { p -> p.id == full }?.name ?: full) }
    }
    reapply()
  }

  /** Writes accomp-session.json (acomp design 9). */
  fun persist() {
    runCatching {
      val file = AccompSessionFile(
        mode = _mode.value, split = _split.value, memory = _memory.value, lockedKey = _lockedKey.value,
        layers = _layers.value.map { LayerSlotFile(it.presetId, it.level, it.muted, it.octave) },
        timbreLock = _timbreLock.value,
      )
      sessionFile.absoluteFile.parentFile?.mkdirs()
      val tmp = File(sessionFile.absoluteFile.parentFile, sessionFile.name + ".tmp")
      tmp.writeText(sessionJson.encodeToString(AccompSessionFile.serializer(), file))
      if (!tmp.renameTo(sessionFile)) { sessionFile.delete(); tmp.renameTo(sessionFile) }
    }.onFailure { log("ACOMP não salvou a sessão: ${it.message}") }
  }

  private companion object {
    val sessionJson = Json { ignoreUnknownKeys = true; encodeDefaults = true }
  }
}
