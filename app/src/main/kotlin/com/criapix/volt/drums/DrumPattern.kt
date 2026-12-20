package com.criapix.volt.drums

import kotlinx.serialization.Serializable

/** One step of a track. Ranges and meaning as in engine drums/pattern.h. */
@Serializable
data class Step(
  val on: Boolean = false,
  val velocity: Int = 100,     // 1..127
  val accent: Boolean = false,
  val ratchet: Int = 1,        // 1..4 evenly spaced hits inside the step
  val flam: Boolean = false,   // a grace hit 20 ms before, at half the velocity
  val probability: Int = 100,  // 0..100 %
  val micro: Int = 0,          // -50..+50 % of a step
) {
  fun clamped() = copy(
    velocity = velocity.coerceIn(1, 127), ratchet = ratchet.coerceIn(1, 4),
    probability = probability.coerceIn(0, 100), micro = micro.coerceIn(-50, 50),
  )
}

/** A drum track of a pattern: [voice] is the drum track 0..11. [steps] always holds [Pattern.MAX_STEPS] steps. */
@Serializable
data class Track(
  val voice: Int,
  val length: Int = 16,  // 1..64: the track wraps at its own length (polyrhythm)
  val mute: Boolean = false,
  val solo: Boolean = false,
  val steps: List<Step> = List(Pattern.MAX_STEPS) { Step() },
) {
  fun clamped() = copy(
    voice = voice.coerceIn(0, DrumTracks.COUNT - 1), length = length.coerceIn(1, Pattern.MAX_STEPS),
    steps = List(Pattern.MAX_STEPS) { steps.getOrNull(it)?.clamped() ?: Step() },
  )
}

/** A pattern: the bar is [length] steps; [stepsPerBeat] is 4 (sixteenths) or 3 (triplets). */
@Serializable
data class Pattern(
  val length: Int = 16,         // 1..64
  val stepsPerBeat: Int = 4,    // 4 or 3
  val swing: Int = 50,          // 50..75 %, only with 4 steps per beat
  val tracks: List<Track> = emptyList(),
) {
  companion object {
    const val MAX_STEPS = 64
    const val MAX_TRACKS = 16
    const val VERSION = 1

    /** An empty bar with the 12 drum tracks. */
    fun empty() = Pattern(tracks = List(DrumTracks.COUNT) { Track(voice = it) })
  }

  fun clamped() = copy(
    length = length.coerceIn(1, MAX_STEPS),
    stepsPerBeat = if (stepsPerBeat == 3) 3 else 4,
    swing = swing.coerceIn(50, 75),
    tracks = tracks.take(MAX_TRACKS).map { it.clamped() },
  )

  /** The flat int encoding of drums/pattern.h (what [DrumOut.pattern] takes). */
  fun toInts(): IntArray {
    val p = clamped()
    val out = IntArray(5 + p.tracks.size * (6 + MAX_STEPS * 7))
    var i = 0
    out[i++] = VERSION; out[i++] = p.length; out[i++] = p.stepsPerBeat; out[i++] = p.swing; out[i++] = p.tracks.size
    for (t in p.tracks) {
      out[i++] = 0  // kind: drum track
      out[i++] = t.voice
      out[i++] = 60  // note: reserved
      out[i++] = t.length
      out[i++] = if (t.mute) 1 else 0
      out[i++] = if (t.solo) 1 else 0
      for (s in t.steps) {
        out[i++] = if (s.on) 1 else 0
        out[i++] = s.velocity
        out[i++] = if (s.accent) 1 else 0
        out[i++] = s.ratchet
        out[i++] = if (s.flam) 1 else 0
        out[i++] = s.probability
        out[i++] = s.micro
      }
    }
    return out
  }
}
