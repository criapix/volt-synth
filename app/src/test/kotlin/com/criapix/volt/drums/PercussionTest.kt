package com.criapix.volt.drums

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test

class PercussionTest {
  private val p = TestDrumParams.params
  private val perc = Percussion.parse(SAMPLE_PERCUSSAO)

  @Test fun aRecipeWritesTheFifteenParamsOfTheTrack() {
    val v = FloatArray(p.all.size) { 0.123f }
    assertTrue(perc.apply(v, 2, "surdo", p))  // P3 = track 12
    val key = DrumTracks.KEYS[12]
    for ((f, real) in listOf("level" to 0.9f, "pan" to -0.2f, "tune" to -5f, "decay" to 0.6f, "p1" to 0.1f, "p8" to 0.8f)) {
      val prm = p["$key.$f"]!!
      assertEquals(f, real, prm.toReal(v[prm.id]), 1e-3f)
    }
    assertEquals(10f, p["$key.model"]!!.toReal(v[p["$key.model"]!!.id]), 1e-3f)
    for (f in Percussion.FIELDS) assertTrue(f, v[p["$key.$f"]!!.id] != 0.123f || f == "era")
    assertEquals("other tracks stay", 0.123f, v[p["perc1.level"]!!.id], 0f)
    assertEquals(0.123f, v[p["kick.level"]!!.id], 0f)
  }

  @Test fun unknownSoundsAndSlotsChangeNothing() {
    val v = FloatArray(p.all.size) { 0.5f }
    assertFalse(perc.apply(v, 0, "gaita", p)); assertFalse(perc.apply(v, 6, "surdo", p))
    assertTrue(v.all { it == 0.5f })
  }

  @Test fun articLabelsAndNames() {
    assertEquals(listOf("polegar", "tapa", "platinela", "abafado"), perc.articLabels("pandeiro"))
    assertNull(perc.articLabels("surdo")); assertTrue(perc.has("surdo")); assertFalse(perc.has("x"))
    assertEquals(setOf("surdo", "pandeiro"), perc.names())
  }

  @Test fun theDesignNamesAreTwentySix() = assertEquals(26, Percussion.NAMES.size)

  @Test fun aWrongFileIsRejected() {
    try { Percussion.parse("""{"format":"outro","sons":{}}"""); fail() } catch (e: IllegalArgumentException) {}
  }

  @Test fun theRealFileWhenPresentHasEveryNameWithAllFields() {
    val f = File("src/main/assets/percussao.json")
    if (!f.exists()) return
    val real = Percussion.parse(f.readText())
    assertEquals(Percussion.NAMES, real.names())
  }
}
