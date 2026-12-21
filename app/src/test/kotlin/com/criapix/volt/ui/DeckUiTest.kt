package com.criapix.volt.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class DeckUiTest {
  @Test fun smallDragIsNoNotch() {
    assertEquals(0, DeckUi.notches(0f))
    assertEquals(0, DeckUi.notches(39f))
    assertEquals(0, DeckUi.notches(-39f))
  }

  @Test fun oneNotchPer40dp() {
    assertEquals(1, DeckUi.notches(40f))
    assertEquals(-1, DeckUi.notches(-40f))
    assertEquals(-2, DeckUi.notches(-95f))
    assertEquals(2, DeckUi.notches(80f))
  }

  @Test fun dragUpGrowsDragDownShrinks() {
    assertEquals(DeckHeight.CHEIO, DeckHeight.MINIMO.dragged(DeckUi.notches(-100f)))
    assertEquals(DeckHeight.COMPACTO, DeckHeight.CHEIO.dragged(DeckUi.notches(45f)))
    assertEquals(DeckHeight.MINIMO, DeckHeight.CHEIO.dragged(DeckUi.notches(200f)))
  }

  @Test fun rhythmLabel() {
    assertEquals("Bossa Nova", DeckUi.rhythmLabel("Bossa Nova"))
    assertEquals("escolha um ritmo", DeckUi.rhythmLabel(null))
    assertEquals("escolha um ritmo", DeckUi.rhythmLabel(""))
  }

  @Test fun rowContentByHeight() {
    val full = DeckUi.rowShows(DeckHeight.CHEIO, hasRitmo = true)
    assertTrue(full.name); assertTrue(full.buttons); assertFalse(full.keysShortcut)
    val min = DeckUi.rowShows(DeckHeight.MINIMO, hasRitmo = true)
    assertFalse(min.name); assertTrue(min.buttons); assertTrue(min.keysShortcut)
    val none = DeckUi.rowShows(DeckHeight.COMPACTO, hasRitmo = false)
    assertTrue(none.name); assertFalse(none.buttons)
    val noneMin = DeckUi.rowShows(DeckHeight.MINIMO, hasRitmo = false)
    assertFalse(noneMin.name); assertFalse(noneMin.buttons); assertTrue(noneMin.keysShortcut)
  }

  @Test fun arrangerWeightsSum() {
    assertEquals(5.5f, ArrangerUi.Btn.entries.sumOf { it.weight.toDouble() }.toFloat(), 0.001f)
  }

  @Test fun fixedVelocityOverridesTouchHeight() {
    assertEquals(0.8f, DeckUi.velocity(0.8f, 5f, 100f), 0f)
    assertEquals(KeyboardLayout.velocity(50f, 100f), DeckUi.velocity(null, 50f, 100f), 0f)
  }
}
