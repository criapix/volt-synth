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
  /** The track of [layer] (0 bass, 1 chord, 2 pad). */
  fun layer(layer: Int): TonalTrack = when (layer) { 0 -> bass; 1 -> chord; else -> pad }
  fun isEmpty() = bass.isEmpty() && chord.isEmpty() && pad.isEmpty()
  fun withLayer(layer: Int, t: TonalTrack) = when (layer) { 0 -> copy(bass = t); 1 -> copy(chord = t); else -> copy(pad = t) }
}

/**
 * The one-character notation of tonal steps (acomp design 3) and the tap cycle of the HARMONIA grid, shared by
 * [RitmoText] and the UI. [layer] is a [com.criapix.volt.accomp.Layers] index (0 bass, 1 chord, 2 pad).
 *
 * BAI: `.` rest, `1`..`9` degree, `^` / `v` approach from below / above, `-` tie, `g` ghost root.
 * ACO: `.` `x` `X` `g` `-`. PAD: the same plus `w` (hold).
 */
object TonalSymbols {
  const val BASS = 0
  const val CHORD = 1
  const val PAD = 2

  /** The symbols each layer's track accepts. */
  val ALLOWED = listOf(".123456789^v-g", ".xXg-", ".xXg-w")
  /** The order a tap on a cell walks through (the HARMONIA grid): BAI `. 1 3 5 7 8 ^ -`, ACO `. x X -`, PAD `. w x -`. */
  val CYCLE = listOf(
    listOf('.', '1', '3', '5', '7', '8', '^', '-'),
    listOf('.', 'x', 'X', '-'),
    listOf('.', 'w', 'x', '-'),
  )
  /** The symbols the long-press dialog offers. */
  val PICK = listOf(
    listOf('.', '1', '2', '3', '4', '5', '6', '7', '8', '9', '^', 'v', 'g', '-'),
    listOf('.', 'x', 'X', 'g', '-'),
    listOf('.', 'x', 'X', 'g', '-', 'w'),
  )

  /** The step a symbol stands for, or null when [layer] does not accept [c]. */
  fun step(layer: Int, c: Char): TStep? {
    if (layer !in 0..2 || c !in ALLOWED[layer]) return null
    return when (c) {
      '.' -> TStep()
      '-' -> TStep(TStep.TIE, 100, 0)
      'g' -> TStep(TStep.NOTE, 45, if (layer == BASS) 1 else 0)
      'x' -> TStep(TStep.NOTE, 100, 0)
      'X' -> TStep(TStep.NOTE, 124, 0)
      'w' -> TStep(TStep.HOLD, 100, 0)
      '^' -> TStep(TStep.APPROACH_UP, 90, 0)
      'v' -> TStep(TStep.APPROACH_DOWN, 90, 0)
      else -> TStep(TStep.NOTE, 100, c - '0')  // '1'..'9'
    }
  }

  /** The symbol closest to [s] on [layer] (what the grid draws; velocities other than the notation's are rounded). */
  fun symbol(layer: Int, s: TStep): Char = when (s.kind) {
    TStep.NOTE ->
      if (layer == BASS) (if (s.degree == 1 && s.velocity <= 60) 'g' else '0' + s.degree.coerceIn(1, 9))
      else if (s.velocity <= 60) 'g' else if (s.velocity >= 112) 'X' else 'x'
    TStep.TIE -> '-'
    TStep.HOLD -> if (layer == PAD) 'w' else if (layer == BASS) '1' else 'x'
    TStep.APPROACH_UP -> if (layer == BASS) '^' else '.'
    TStep.APPROACH_DOWN -> if (layer == BASS) 'v' else '.'
    else -> '.'
  }

  /** The step after a tap on a cell holding [s]: the next symbol of [CYCLE]; a symbol outside the cycle goes to a rest. */
  fun next(layer: Int, s: TStep): TStep {
    val cycle = CYCLE.getOrNull(layer) ?: return TStep()
    val i = cycle.indexOf(symbol(layer, s))
    return step(layer, if (i < 0) '.' else cycle[(i + 1) % cycle.size]) ?: TStep()
  }
}
