package com.criapix.volt.drums

/** The pattern bank: 16 slots. Slots 1..4 start with a groove each, the rest are empty. */
object DefaultBank {
  const val SIZE = 16

  fun patterns(): List<Pattern> =
    listOf(rock(), fourOnTheFloor(), jazz(), boomBap()) + List(SIZE - 4) { Pattern.empty() }

  private const val KICK = 0
  private const val SNARE = 1
  private const val CLAP = 2
  private const val HHC = 6
  private const val HHO = 7
  private const val RIDE = 9

  /** Turns steps on in [track] (velocity [vel], accents on the indexes in [accent]). */
  private fun Pattern.put(track: Int, steps: List<Int>, vel: Int = 100, accent: Set<Int> = emptySet()): Pattern {
    val t = tracks[track]
    val ns = t.steps.mapIndexed { i, s -> if (i in steps) s.copy(on = true, velocity = vel, accent = i in accent) else s }
    return copy(tracks = tracks.mapIndexed { i, x -> if (i == track) t.copy(steps = ns) else x })
  }

  private fun base(length: Int, perBeat: Int, swing: Int = 50): Pattern {
    val e = Pattern.empty()
    return e.copy(length = length, stepsPerBeat = perBeat, swing = swing, tracks = e.tracks.map { it.copy(length = length) })
  }

  private fun rock() = base(16, 4)
    .put(KICK, listOf(0, 8, 10), 110, setOf(0))
    .put(SNARE, listOf(4, 12), 112, setOf(4, 12))
    .put(HHC, (0 until 16 step 2).toList(), 85, setOf(0, 4, 8, 12))

  private fun fourOnTheFloor() = base(16, 4)
    .put(KICK, listOf(0, 4, 8, 12), 115, setOf(0))
    .put(CLAP, listOf(4, 12), 105)
    .put(HHO, listOf(2, 6, 10, 14), 90)
    .put(HHC, listOf(0, 4, 8, 12), 70)

  // 12 steps, 3 per beat: a triplet ride with the foot hat on 2 and 4.
  private fun jazz() = base(12, 3)
    .put(RIDE, listOf(0, 3, 5, 6, 9, 11), 90, setOf(0, 3, 6, 9))
    .put(HHC, listOf(3, 9), 70)
    .put(KICK, listOf(0, 7), 70)
    .put(SNARE, listOf(5, 11), 60)

  private fun boomBap() = base(16, 4, swing = 58)
    .put(KICK, listOf(0, 7, 10), 112, setOf(0))
    .put(SNARE, listOf(4, 12), 110, setOf(4, 12))
    .put(HHC, (0 until 16 step 2).toList(), 80, setOf(0, 8))
}
