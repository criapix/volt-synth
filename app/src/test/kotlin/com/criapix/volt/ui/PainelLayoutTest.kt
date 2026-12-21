package com.criapix.volt.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class PainelLayoutTest {
  @Test fun phoneFullDeckIsCompact() {
    val l = PainelLayout.of(182f)
    assertTrue(l.compact)
    assertEquals(40f, l.familyStripDp, 0f)
    assertEquals(40f, l.operatorTileDp, 0f)
    assertTrue(l.fxSingleRow)
  }

  @Test fun phoneCompactDeckIsCompact() {
    val l = PainelLayout.of(222f)
    assertTrue(l.compact)
    assertEquals(40f, l.familyStripDp, 0f)
    assertTrue(l.fxSingleRow)
  }

  @Test fun tabletKeepsTodaysSizes() {
    val l = PainelLayout.of(544f)
    assertFalse(l.compact)
    assertEquals(58f, l.familyStripDp, 0f)
    assertEquals(52f, l.operatorTileDp, 0f)
    assertFalse(l.fxSingleRow)
  }

  @Test fun thresholdIsExclusiveAt260() {
    assertTrue(PainelLayout.of(259.9f).compact)
    assertFalse(PainelLayout.of(260f).compact)
  }

  @Test fun cardsAreaStaysPositiveEvenWhenTiny() {
    for (h in listOf(120f, 182f, 222f, 544f)) assertTrue(PainelLayout.of(h).cardsDp(h) > 0f)
  }

  @Test fun phoneCardsAreaIsAtLeastRoomForAKnobRow() {
    // the smallest phone upper area still leaves the cards a usable height (title row 28 dp + a small knob)
    assertTrue(PainelLayout.of(182f).cardsDp(182f) >= 100f)
  }
}
