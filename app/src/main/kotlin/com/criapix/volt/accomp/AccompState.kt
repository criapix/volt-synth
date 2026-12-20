package com.criapix.volt.accomp

import com.criapix.volt.drums.Ritmo
import java.io.File
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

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

  fun setLayerPreset(layer: Int, id: String) {}
  fun setLevel(layer: Int, level: Float) {}
  fun setMute(layer: Int, on: Boolean) {}
  fun setOctave(layer: Int, octave: Int) {}
  fun setTimbreLock(on: Boolean) { _timbreLock.value = on }

  /** DrumState.onRitmoLoaded: a rhythm was loaded; [chosen] = picked by the user (apply its presets unless locked). */
  fun onRitmo(r: Ritmo, chosen: Boolean) {}

  /** Reads the engine state; retries engine calls that failed. Call with DrumState.poll. */
  fun poll() { out.state(buf); _view.value = AccompView.of(buf) }

  /** Sends everything again (after the audio stream restarts). */
  fun reapply() {}
  fun restore() {}
  fun persist() {}
}
