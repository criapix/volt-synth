package com.criapix.volt.ui

import com.criapix.volt.drums.DrumParam
import com.criapix.volt.drums.TestDrumParams
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class DrumUiTest {
  private val p = TestDrumParams.params

  @Test fun stepAndRowHitTesting() {
    assertEquals(0, DrumUi.stepAt(0f, 20f, 16))
    assertEquals(3, DrumUi.stepAt(79.9f, 20f, 16))
    assertEquals(15, DrumUi.stepAt(319f, 20f, 16))
    assertNull(DrumUi.stepAt(320f, 20f, 16))
    assertNull(DrumUi.stepAt(-1f, 20f, 16))
    assertEquals(11, DrumUi.rowAt(299f, 25f))
    assertNull(DrumUi.rowAt(300f, 25f))
  }

  @Test fun padsAreTwoRowsOfSix() {
    assertEquals(0, DrumUi.padAt(1f, 1f, 600f, 200f))
    assertEquals(5, DrumUi.padAt(599f, 99f, 600f, 200f))
    assertEquals(6, DrumUi.padAt(1f, 101f, 600f, 200f))
    assertEquals(11, DrumUi.padAt(599f, 199f, 600f, 200f))
    assertNull(DrumUi.padAt(600f, 10f, 600f, 200f))
  }

  @Test fun padVelocityRisesWithTouchHeight() {
    assertEquals(0.3f, DrumUi.padVelocity(0f, 100f), 1e-6f)
    assertEquals(1f, DrumUi.padVelocity(100f, 100f), 1e-6f)
    assertTrue(DrumUi.padVelocity(70f, 100f) > DrumUi.padVelocity(30f, 100f))
  }

  @Test fun stepDrawing() {
    assertEquals(1f, DrumUi.stepAlpha(127), 1e-6f)
    assertTrue(DrumUi.stepAlpha(1) in 0.35f..0.36f)
    assertEquals(-10f, DrumUi.microShift(-50, 20f), 1e-6f)
    assertEquals(5f, DrumUi.microShift(25, 20f), 1e-6f)
  }

  @Test fun bpmDragIsClampedAndWhole() {
    assertEquals(110f, DrumUi.dragValue(100f, 40f, 4f))
    assertEquals(240f, DrumUi.dragValue(230f, 4000f, 4f))
    assertEquals(40f, DrumUi.dragValue(50f, -4000f, 4f))
  }

  @Test fun flashDecaysAndRetriggers() {
    assertEquals(1f, DrumUi.flashNext(0.2f, true), 0f)
    assertTrue(DrumUi.flashNext(1f, false) < 1f)
    assertEquals(0f, DrumUi.flashNext(0.01f, false), 0f)
  }

  @Test fun formatsDrumParameters() {
    fun f(name: String, real: Float) = DrumUi.format(p[name]!!, real)
    assertEquals("-3 st", f("kick.tune", -3f))
    assertEquals("+25 %", f("snare.pan", 0.25f))
    assertEquals("50 %", f("kick.level", 0.5f))
    assertEquals("120 ms", f("kick.decay", 0.12f))
    assertEquals("12 bits", f("era.bits", 12f))
    assertEquals("24,0 kHz", f("era.rate", 24000f))
    assertEquals("-12 dB", f("comp.threshold", -12f))
    assertEquals("3,0:1", f("comp.ratio", 3f))
    assertEquals("lig.", f("kick.era", 1f))
    assertEquals("10 ms", f("room.predelay", 0.01f))
    assertEquals("800 ms", f("room.decay", 0.8f))
  }

  @Test fun everyDrumParameterHasText() {
    for (prm in p.all) assertTrue(prm.name, DrumUi.format(prm, prm.def).isNotEmpty())
    assertEquals("kick.p1", p.all[DrumParam.id(0, DrumParam.P1)].name)
  }

  @Test fun gridAndPadsFollowTheDrumPercussionSegment() {
    assertEquals(0, DrumUi.firstTrack(false)); assertEquals(10, DrumUi.trackCount(false))
    assertEquals(10, DrumUi.firstTrack(true)); assertEquals(6, DrumUi.trackCount(true))
    assertEquals(5, DrumUi.padCols(false)); assertEquals(3, DrumUi.padCols(true))
    // 10 drum pads: 5 x 2 in a 500 x 200 area
    assertEquals(0, DrumUi.padAt(1f, 1f, 500f, 200f, 5))
    assertEquals(4, DrumUi.padAt(499f, 99f, 500f, 200f, 5))
    assertEquals(5, DrumUi.padAt(1f, 101f, 500f, 200f, 5))
    assertEquals(9, DrumUi.padAt(499f, 199f, 500f, 200f, 5))
    // 6 percussion pads: 3 x 2
    assertEquals(2, DrumUi.padAt(299f, 10f, 300f, 200f, 3))
    assertEquals(5, DrumUi.padAt(299f, 150f, 300f, 200f, 3))
    assertNull(DrumUi.padAt(300f, 10f, 300f, 200f, 3))
    assertEquals(5, DrumUi.rowAt(149f, 25f, 6)); assertNull(DrumUi.rowAt(150f, 25f, 6))  // 6 rows of 25 px
  }

  @Test fun percussionRowsAreLabelledP1ToP6() {
    assertEquals(listOf("P1", "P2", "P3", "P4", "P5", "P6"), (10..15).map { DrumUi.rowLabel(it) })
    assertEquals("BUM", DrumUi.rowLabel(0))
  }

  @Test fun articulationLabelsAndDescription() {
    assertEquals(listOf("Normal", "Art. 1", "Art. 2", "Art. 3"), DrumUi.ARTIC_LABELS)
    assertEquals("vel 100", DrumUi.describe(com.criapix.volt.drums.Step(on = true)))
    assertEquals("vel 100 · Art. 2", DrumUi.describe(com.criapix.volt.drums.Step(on = true, artic = 2)))
  }
}
