package com.criapix.volt.drums

import kotlinx.serialization.Serializable

/**
 * One step of a tonal track (engine drums/style.h TonalStep; acomp design 3). [kind] is a [TStep] constant,
 * [velocity] 1..127, [degree] 1..9 for a bass note (else 0).
 */
@Serializable
data class TStep(val kind: Int = REST, val velocity: Int = 100, val degree: Int = 0) {
  companion object {
    const val REST = 0
    const val NOTE = 1
    const val TIE = 2
    const val HOLD = 3
    const val APPROACH_UP = 4    // '^': a semitone below the next bass note
    const val APPROACH_DOWN = 5  // 'v': a semitone above the next bass note
    const val INTS = 3
  }
}

/** A tonal track of one part: [length] steps (0 = the layer is silent in that part). [steps] holds [Pattern.MAX_STEPS]. */
@Serializable
data class TonalTrack(val length: Int = 0, val steps: List<TStep> = List(Pattern.MAX_STEPS) { TStep() }) {
  fun isEmpty() = length <= 0 || steps.take(length).all { it.kind == TStep.REST }

  fun toInts(out: IntArray, at: Int): Int {
    var i = at
    out[i++] = length.coerceIn(0, Pattern.MAX_STEPS)
    for (s in 0 until Pattern.MAX_STEPS) {
      val st = steps.getOrNull(s) ?: TStep()
      out[i++] = st.kind; out[i++] = st.velocity.coerceIn(1, 127); out[i++] = st.degree.coerceIn(0, 9)
    }
    return i
  }

  companion object {
    const val INTS = 1 + Pattern.MAX_STEPS * TStep.INTS  // 193
  }
}

/** The three tonal tracks of a part: bass, chord, pad ([com.criapix.volt.accomp.Layers] order). */
@Serializable
data class Harmony(
  val bass: TonalTrack = TonalTrack(),
  val chord: TonalTrack = TonalTrack(),
  val pad: TonalTrack = TonalTrack(),
) {
  val layers: List<TonalTrack> get() = listOf(bass, chord, pad)
  fun isEmpty() = bass.isEmpty() && chord.isEmpty() && pad.isEmpty()
  fun withLayer(layer: Int, t: TonalTrack) = when (layer) { 0 -> copy(bass = t); 1 -> copy(chord = t); else -> copy(pad = t) }
}
