package com.criapix.volt.drums

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * [Ritmo.toStyleInts] against the C++ v2 layout of engine drums/style.h, compared int by int. The expected arrays are
 * built here from the layout comment of style.h, not with the code under test.
 */
class HarmonyEncodingTest {
  private val text = """
    nome = H
    categoria = Brasil
    bpm = 100
    compasso = 4/4
    passos = 16
    kit = 06-rock
    troca = 1,3
    setima = sim
    BAIXO = 011-baixo-redondo
    [A]
    BUM  X...x...X...x...
    BAI  1...5.^.1.-.7.vg
    PAD  w...............
    [AA]
    BUM  X...............
  """.trimIndent()
  private val r = RitmoText.parse(text)

  /** One tonal track as style.h lays it out: length, then 64 x (kind, velocity, degree). */
  private fun track(length: Int, vararg at: Pair<Int, Triple<Int, Int, Int>>): List<Int> {
    val steps = MutableList(64) { Triple(0, 100, 0) }
    for ((i, t) in at) steps[i] = t
    return listOf(length) + steps.flatMap { listOf(it.first, it.second, it.third) }
  }

  @Test fun theHeaderHasSixInts() {
    val ints = r.toStyleInts(serial = 42)
    assertEquals(listOf(2, 16, 8, 42, 0b101, 1), ints.take(6))
  }

  @Test fun everyPartIsPatternThenTonalBlock() {
    val ints = r.toStyleInts(7)
    var i = 6
    val bass = track(16, 0 to Triple(1, 100, 1), 4 to Triple(1, 100, 5), 6 to Triple(4, 90, 0), 8 to Triple(1, 100, 1),
      10 to Triple(2, 100, 0), 12 to Triple(1, 100, 7), 14 to Triple(5, 90, 0), 15 to Triple(1, 45, 1))
    val chord = track(0)
    val pad = track(16, 0 to Triple(3, 100, 0))
    for (p in 0 until Parts.COUNT) {
      val pattern = r.part(p)?.toInts()
      val n = pattern?.size ?: 0
      assertEquals("part $p n", n, ints[i++])
      if (pattern != null) { assertArrayEquals("part $p pattern", pattern, ints.copyOfRange(i, i + n)); i += n }
      val t = ints[i++]
      if (p == Parts.A) {
        assertEquals(3 * 193, t)
        assertEquals("bass", bass, ints.slice(i until i + 193)); i += 193
        assertEquals("chord", chord, ints.slice(i until i + 193)); i += 193
        assertEquals("pad", pad, ints.slice(i until i + 193)); i += 193
      } else {
        assertEquals("part $p t", 0, t)
      }
    }
    assertEquals("nothing after the last part", ints.size, i)
  }

  @Test fun aRhythmWithoutTonalTracksWritesZeroAfterEachPattern() {
    val plain = RitmoText.parse(text.lines().filter { !it.startsWith("BAI") && !it.startsWith("PAD") && !it.startsWith("troca") && !it.startsWith("setima") }.joinToString("\n"))
    val ints = plain.toStyleInts(1)
    var i = 6
    for (p in 0 until Parts.COUNT) {
      val n = ints[i++]; i += n
      assertEquals("part $p t", 0, ints[i++])
    }
    assertEquals(ints.size, i)
    assertEquals(0, ints[4]) // no change mask
  }

  @Test fun noChangeMaskAndNoSeventhsWriteZeros() {
    val plain = r.copy(changeBeats = emptyList(), sevenths = false).toStyleInts(1)
    assertEquals(0, plain[4]); assertEquals(0, plain[5])
  }

  @Test fun valuesAreClampedLikeTheEngineDecodes() {
    val wild = r.withHarmony(Parts.A, Harmony(bass = TonalTrack(length = 99, steps = List(64) { TStep(kind = 1, velocity = 500, degree = 40) })))
    val ints = wild.toStyleInts(1)
    var i = 6
    for (p in 0 until Parts.A) { i += 1 + ints[i]; i += 1 + ints[i] }  // INTRO is empty: n = 0, t = 0
    val n = ints[i++]; i += n
    assertEquals(3 * 193, ints[i++])
    assertEquals(64, ints[i])                 // length clamped
    assertEquals(127, ints[i + 2])            // velocity clamped
    assertEquals(9, ints[i + 3])              // degree clamped
  }

  @Test fun theTotalSizeMatchesTheLayout() {
    val ints = r.toStyleInts(1)
    val patterns = (0 until Parts.COUNT).sumOf { r.part(it)?.toInts()?.size ?: 0 }
    assertEquals(6 + 2 * Parts.COUNT + patterns + 3 * 193, ints.size)
    assertTrue(Ritmo.STYLE_VERSION == 2)
  }
}
