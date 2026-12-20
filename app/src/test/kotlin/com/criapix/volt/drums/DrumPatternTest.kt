package com.criapix.volt.drums

import kotlinx.serialization.json.Json
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class DrumPatternTest {
  @Test fun theGoldenPrefixMatchesTheEngineTest() {
    // engine/tests/test_drum_spine.cpp, drum_pattern_encode_decode_round_trip.
    val steps0 = List(Pattern.MAX_STEPS) { i -> if (i == 0) Step(on = true, velocity = 127, accent = true, ratchet = 2, flam = true, probability = 50, micro = -25, artic = 2) else Step() }
    val p = Pattern(
      length = 12, stepsPerBeat = 3, swing = 60,
      tracks = listOf(Track(voice = 0, length = 16, steps = steps0), Track(voice = 6, length = 12, mute = true)),
    )
    val v = p.toInts()
    assertEquals(5 + 2 * 518, v.size)
    assertArrayEquals(
      intArrayOf(2, 12, 3, 60, 2, 0, 0, 60, 16, 0, 0, 1, 127, 1, 2, 1, 50, -25, 2, 0, 100),
      v.copyOfRange(0, 21),
    )
    // the second track's header starts at 5 + 518
    assertArrayEquals(intArrayOf(0, 6, 60, 12, 1, 0), v.copyOfRange(523, 529))
  }

  @Test fun emptyHasSixteenDrumTracksOf64Steps() {
    val e = Pattern.empty()
    assertEquals(16, e.tracks.size)
    assertEquals(List(16) { it }, e.tracks.map { it.voice })
    assertTrue(e.tracks.all { it.steps.size == 64 && it.steps.none { s -> s.on } })
    assertEquals(5 + 16 * 518, e.toInts().size)
  }

  @Test fun clampedBringsEveryFieldIntoRange() {
    val wild = Pattern(
      length = 999, stepsPerBeat = 7, swing = 10,
      tracks = listOf(Track(voice = 40, length = 0, steps = listOf(Step(velocity = 500, ratchet = 9, probability = -3, micro = 80, artic = 7)))),
    ).clamped()
    assertEquals(64, wild.length)
    assertEquals(4, wild.stepsPerBeat)
    assertEquals(50, wild.swing)
    val t = wild.tracks[0]
    assertEquals(15, t.voice)
    assertEquals(1, t.length)
    assertEquals(64, t.steps.size)
    assertEquals(Step(velocity = 127, ratchet = 4, probability = 0, micro = 50, artic = 3), t.steps[0])
    assertEquals(3, Pattern(stepsPerBeat = 3).clamped().stepsPerBeat)
    assertEquals(75, Pattern(swing = 99).clamped().swing)
    assertEquals(16, Pattern(tracks = List(20) { Track(it % 12) }).clamped().tracks.size)
  }

  @Test fun jsonRoundTripKeepsEverything() {
    val json = Json { encodeDefaults = false }
    for (p in DefaultBank.patterns()) {
      assertEquals(p, json.decodeFromString(Pattern.serializer(), json.encodeToString(Pattern.serializer(), p)))
    }
  }

  @Test fun theDefaultBankHasSixteenPatternsWithFourGrooves() {
    val b = DefaultBank.patterns()
    assertEquals(16, b.size)
    for (i in 0..3) assertTrue("groove ${i + 1}", b[i].tracks.any { t -> t.steps.any { it.on } })
    for (i in 4..15) assertTrue(b[i].tracks.none { t -> t.steps.any { it.on } })
    assertTrue(b.all { it.clamped() == it })
    assertEquals(16, b[0].length)
    assertEquals(12, b[2].length); assertEquals(3, b[2].stepsPerBeat)
    assertEquals(58, b[3].swing)
    assertTrue(b[1].tracks[0].steps.filter { it.on }.size == 4)  // four on the floor
    assertTrue(b[2].tracks.all { it.length == 12 })
    assertFalse(b[0].tracks[1].steps[0].on)
  }
}
