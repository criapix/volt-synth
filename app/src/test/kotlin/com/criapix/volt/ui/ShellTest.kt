package com.criapix.volt.ui

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class ShellTest {
  @Test fun phoneAndTabletBreakpoints() {
    assertFalse(ShellLayout.of(800f, 360f).tablet)    // S25 Ultra in landscape, bars taken
    assertFalse(ShellLayout.of(914f, 411f).tablet)    // the emulator
    assertTrue(ShellLayout.of(1280f, 800f).tablet)    // a 10" tablet
    assertFalse(ShellLayout.of(1280f, 560f).tablet)   // wide but short: a phone layout
  }

  @Test fun phoneUpperAreaMatchesTheDesign() {
    val l = ShellLayout.of(800f, 360f)
    val full = l.upperDp(360f, DeckHeight.CHEIO)
    val compact = l.upperDp(360f, DeckHeight.COMPACTO)
    val min = l.upperDp(360f, DeckHeight.MINIMO)
    assertTrue("CHEIO leaves ~190 dp, got $full", full in 170f..200f)
    assertTrue("COMPACTO leaves ~225 dp, got $compact", compact in 205f..240f)
    assertTrue(min > compact && compact > full)
  }

  @Test fun tabletIsAlwaysFull() {
    val l = ShellLayout.of(1280f, 800f)
    assertEquals(DeckHeight.CHEIO, l.effective(DeckHeight.MINIMO))
    assertEquals(l.deckDp(DeckHeight.CHEIO), l.deckDp(DeckHeight.COMPACTO), 0f)
    assertTrue(l.upperDp(800f, DeckHeight.CHEIO) >= 450f)
  }

  @Test fun deckHeightCyclesAndDrags() {
    assertEquals(DeckHeight.COMPACTO, DeckHeight.CHEIO.next())
    assertEquals(DeckHeight.CHEIO, DeckHeight.MINIMO.next())
    assertEquals(DeckHeight.MINIMO, DeckHeight.CHEIO.dragged(5))
    assertEquals(DeckHeight.CHEIO, DeckHeight.COMPACTO.dragged(-1))
  }

  @Test fun deckPrefsDefaultsAndRoundTrip() {
    val map = HashMap<String, Int>()
    val prefs = DeckPrefs(object : DeckStore {
      override fun load(key: String) = map[key]
      override fun save(key: String, value: Int) { map[key] = value }
    })
    assertEquals(DeckHeight.CHEIO, prefs.get(Module.SOM))
    assertEquals(DeckHeight.COMPACTO, prefs.get(Module.RITMO))
    prefs.set(Module.SOM, DeckHeight.MINIMO)
    assertEquals(DeckHeight.MINIMO, prefs.get(Module.SOM))
    assertEquals(2, map["deck.som"])
    map["deck.acomp"] = 9  // garbage from an older version: back to the default
    assertEquals(DeckHeight.CHEIO, prefs.get(Module.ACOMP))
  }

  @Test fun cardGestures() {
    val slop = 8f
    assertEquals(CardGesture.Kind.PENDING, CardGesture.classify(2f, 2f, 100, released = false, slop = slop))
    assertEquals(CardGesture.Kind.TAP, CardGesture.classify(2f, 2f, 120, released = true, slop = slop))
    assertEquals(CardGesture.Kind.LONG, CardGesture.classify(1f, 3f, 500, released = false, slop = slop))
    assertEquals(CardGesture.Kind.VDRAG, CardGesture.classify(3f, -20f, 80, released = false, slop = slop))
    assertEquals(CardGesture.Kind.NONE, CardGesture.classify(20f, 3f, 80, released = false, slop = slop))
    // Moving decides before the long press does.
    assertEquals(CardGesture.Kind.VDRAG, CardGesture.classify(0f, 30f, 900, released = false, slop = slop))
  }

  @Test fun cardDragMovesTheFader() {
    assertEquals(1f, CardGesture.dragPos(0.5f, -60f * 3f, 3f), 1e-6f)  // 60 dp up = half the scale
    assertEquals(0.25f, CardGesture.dragPos(0.5f, 30f * 2f, 2f), 1e-6f)
    assertEquals(0f, CardGesture.dragPos(0.1f, 1000f, 2f), 1e-6f)
  }
}
