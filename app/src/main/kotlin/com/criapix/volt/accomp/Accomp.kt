package com.criapix.volt.accomp

/** Accompaniment modes (engine accomp/accomp.h Mode; acomp design 1). */
object AccMode {
  const val MANUAL = 0
  const val AUTO = 1
  const val SPLIT = 2
  val LABELS = listOf("MANUAL", "AUTO", "SPLIT")
}

/** The three accompaniment layers (engine drums/style.h Layer). */
object Layers {
  const val BASS = 0
  const val CHORD = 1
  const val PAD = 2
  const val COUNT = 3
  val LABELS = listOf("BAIXO", "ACORDE", "PAD")
  /** Track names in the rhythm notation. */
  val SHORT = listOf("BAI", "ACO", "PAD")
  /** The layer voice limits (acomp design 7.1), for the UI. */
  val VOICES = listOf(2, 6, 6)
}

/** Commands of [AccompOut.cmd] (engine accomp/accomp.h AccCommand). */
object AccCmd {
  const val MODE = 0          // value = AccMode
  const val SPLIT = 1         // value = note
  const val LEARN_SPLIT = 2   // the next key sets the split
  const val MEMORY = 3        // value 0/1
  const val KEY = 4           // value -1 = detect; 0..11 major, 12..23 minor = locked
  const val LAYER_LEVEL = 5   // layer, value 0..1
  const val LAYER_MUTE = 6    // layer, value 0/1
  const val LAYER_OCTAVE = 7  // layer, value -1/0/+1
}

/** Chord types, in engine order (accomp/chord.h ChordType). */
object ChordTypes {
  val SUFFIX = listOf("", "m", "7", "m7", "M7", "mM7", "6", "m6", "9", "m9", "M9", "add9",
    "sus4", "7sus4", "sus2", "dim", "dim7", "m7b5", "aug", "7#5", "7b9")
}

private val ROOTS = listOf("C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B")
private val ROOTS_PT = listOf("Dó", "Dó#", "Ré", "Mi♭", "Mi", "Fá", "Fá#", "Sol", "Lá♭", "Lá", "Si♭", "Si")

/** "Am7", "F#", "Bbdim7"; "—" when there is no chord. */
fun chordName(root: Int, type: Int): String =
  if (root !in 0..11) "—" else ROOTS[root] + (ChordTypes.SUFFIX.getOrNull(type) ?: "")

/** "Sol maior", "Lá menor"; null when undefined. [key] 0..11 major, 12..23 minor. */
fun keyName(key: Int): String? = when (key) {
  in 0..11 -> "${ROOTS_PT[key]} maior"
  in 12..23 -> "${ROOTS_PT[key - 12]} menor"
  else -> null
}

/** The engine's accompaniment state (Native.accompState, layout of engine accomp/accomp.h). */
data class AccompView(
  val root: Int = -1,
  val type: Int = 0,
  val key: Int = -1,
  val keyLocked: Boolean = false,
  val learningSplit: Boolean = false,
  val memory: Boolean = true,
  val mode: Int = AccMode.MANUAL,
  val split: Int = DEFAULT_SPLIT,
  val levels: List<Float> = List(Layers.COUNT) { 0f },
) {
  val chord: String get() = chordName(root, type)

  companion object {
    const val STATE_INTS = 12
    const val DEFAULT_SPLIT = 54  // F#3
    fun of(s: IntArray) = AccompView(
      root = s[0], type = s[1], key = s[2],
      keyLocked = s[3] and 1 != 0, learningSplit = s[3] and 2 != 0, memory = s[3] and 4 != 0,
      mode = s[4], split = s[5], levels = List(Layers.COUNT) { s[6 + it] / 1000f },
    )
  }
}

/** What the accompaniment needs from the engine (Native in the app, a fake in tests). */
interface AccompOut {
  /** An [AccCmd]; [layer] only for the layer commands. */
  fun cmd(cmd: Int, layer: Int, value: Float)
  /** A whole synth patch, normalized in synth param order, for [layer]. False when the engine queue is full. */
  fun layerPatch(layer: Int, values: FloatArray): Boolean
  /** Fills [AccompView.STATE_INTS] ints. */
  fun state(out: IntArray)
}
