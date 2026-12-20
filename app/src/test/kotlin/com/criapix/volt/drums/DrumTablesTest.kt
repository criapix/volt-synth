package com.criapix.volt.drums

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test

class DrumTablesTest {
  private val p = TestDrumParams.params

  @Test fun theTableHasSixteenTracksAndTheGlobals() {
    assertEquals(16 * 15 + 18, p.all.size)
    assertEquals(258, p.all.size)
    assertEquals("kick.model", p.all[0].name)
    assertEquals("drum.volume", p.all.last().name)
  }

  @Test fun everyTrackKeyAndParameterOffsetMatchesTheTable() {
    for (t in 0 until DrumTracks.COUNT) {
      val key = DrumTracks.KEYS[t]
      assertEquals("$key.model", p.all[DrumParam.id(t, DrumParam.MODEL)].name)
      assertEquals("$key.level", p.all[DrumParam.id(t, DrumParam.LEVEL)].name)
      assertEquals("$key.pan", p.all[DrumParam.id(t, DrumParam.PAN)].name)
      assertEquals("$key.tune", p.all[DrumParam.id(t, DrumParam.TUNE)].name)
      assertEquals("$key.decay", p.all[DrumParam.id(t, DrumParam.DECAY)].name)
      assertEquals("$key.send", p.all[DrumParam.id(t, DrumParam.SEND)].name)
      assertEquals("$key.era", p.all[DrumParam.id(t, DrumParam.ERA)].name)
      for (k in 0 until 8) assertEquals("$key.p${k + 1}", p.all[DrumParam.id(t, DrumParam.P1 + k)].name)
    }
  }

  @Test fun theModelParameterRangeMatchesTheModelList() {
    val m = p["kick.model"]!!
    assertEquals(DrumModels.ALL.size - 1f, m.max, 0f)
    DrumModels.ALL.forEachIndexed { i, model -> assertEquals(i, model.index) }
    assertEquals("Caixa acústica", DrumModels.of(10).name)
    assertEquals(4, DrumModels.of(0).labels.size)
    assertEquals(8, DrumModels.of(8).labels.size)
    assertEquals(DrumModels.of(14), DrumModels.of(99))
  }

  @Test fun gmMapMatchesTheDesign() {
    val notes = listOf(36, 38, 39, 41, 45, 48, 42, 46, 49, 51, 56, 54, 63, 60, 70, 67)
    notes.forEachIndexed { t, n ->
      assertEquals(n, DrumTracks.noteForTrack(t))
      assertEquals(t, DrumTracks.trackForNote(n))
    }
    assertEquals(0, DrumTracks.trackForNote(35))
    assertEquals(1, DrumTracks.trackForNote(40))
    assertEquals(11, DrumTracks.trackForNote(75))
    assertNull(DrumTracks.trackForNote(65))
    assertEquals(DrumHit(12, 1), DrumTracks.hitForNote(62))
    assertEquals(DrumHit(15, 1), DrumTracks.hitForNote(68))
    assertNotNull(DrumTracks.trackForNote(44))
  }

  @Test fun labelsAndFamilies() {
    assertEquals(16, DrumTracks.LABELS.size)
    assertEquals(16, DrumTracks.SHORT.size)
    assertEquals(16, DrumTracks.KEYS.size)
    assertEquals(DrumFamily.GRAVES, DrumTracks.family(0))
    assertEquals(DrumFamily.GRAVES, DrumTracks.family(5))
    assertEquals(DrumFamily.CAIXA, DrumTracks.family(1))
    assertEquals(DrumFamily.CAIXA, DrumTracks.family(2))
    assertEquals(DrumFamily.METAIS, DrumTracks.family(6))
    assertEquals(DrumFamily.METAIS, DrumTracks.family(9))
    assertEquals(DrumFamily.PERC, DrumTracks.family(11))
    assertEquals(DrumFamily.PERC, DrumTracks.family(15))
  }
}
