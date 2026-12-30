package com.criapix.volt.ui

import com.criapix.volt.accomp.AccMode
import com.criapix.volt.drums.DrumTracks
import com.criapix.volt.drums.EngineView
import com.criapix.volt.drums.Parts
import com.criapix.volt.mix.MixBus
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class LiveCardsUiTest {
  private fun view(playing: Boolean, part: Int = Parts.A, bar: Int = 0, step: Int = 0) = EngineView(
    playing, step, 0f, IntArray(DrumTracks.COUNT) { -1 }, IntArray(DrumTracks.COUNT), FloatArray(DrumTracks.COUNT), part = part, bar = bar,
  )

  @Test fun somTitleFollowsTheEngine() {
    assertEquals("SOM · ANALÓGICO", LiveCardsUi.som("Baixo", false, false).title)
    assertEquals("SOM · FM", LiveCardsUi.som("Baixo", false, true).title)
  }

  @Test fun somMarksADirtyPreset() {
    assertEquals("Baixo", LiveCardsUi.som("Baixo", false, false).value)
    assertEquals("Baixo •", LiveCardsUi.som("Baixo", true, false).value)
  }

  @Test fun ritmoStoppedShowsOnlyTheNameOrADash() {
    val t = LiveCardsUi.ritmo("Rock", view(false), 4, 16)
    assertEquals("RITMO", t.title)
    assertEquals("Rock", t.value)
    assertEquals("—", LiveCardsUi.ritmo(null, view(false), 4, 16).value)
  }

  @Test fun ritmoPlayingShowsPartBarAndBeat() {
    // part B, second bar (bar is 0-based), step 9 of 16 → beat 3
    val t = LiveCardsUi.ritmo("Rock", view(true, Parts.B, bar = 1, step = 9), 4, 16)
    assertEquals("RITMO · B · 2.3", t.title)
  }

  @Test fun ritmoPlayingUsesThePartLabel() {
    assertEquals("RITMO · A→B · 1.1", LiveCardsUi.ritmo("R", view(true, Parts.FILL_AB, 0, 0), 4, 16).title)
  }

  @Test fun ritmoBeatWrapsInsideTheBarAndHandlesTriplets() {
    // 12-step bar of triplets: step 7 → beat 3
    assertEquals("RITMO · A · 1.3", LiveCardsUi.ritmo("R", view(true, Parts.A, 0, 7), 3, 12).title)
    // globalStep past the bar wraps
    assertEquals("RITMO · A · 3.2", LiveCardsUi.ritmo("R", view(true, Parts.A, 2, 20), 4, 16).title)
  }

  @Test fun ritmoWithoutBarStepsOrPartOmitsWhatItCannotKnow() {
    assertEquals("RITMO · A · 1", LiveCardsUi.ritmo("R", view(true, Parts.A, 0, 5), 4, null).title)
    assertEquals("RITMO", LiveCardsUi.ritmo("R", view(true, -1), 4, 16).title)
  }

  @Test fun acompTitleNamesTheMode() {
    assertEquals("ACOMP · MAN", LiveCardsUi.acomp(AccMode.MANUAL, "—").title)
    assertEquals("ACOMP · AUTO", LiveCardsUi.acomp(AccMode.AUTO, "Am7").title)
    assertEquals("ACOMP · SPLIT", LiveCardsUi.acomp(AccMode.SPLIT, "C").title)
  }

  @Test fun acompChordDimsInManualOrWithoutChord() {
    assertTrue(LiveCardsUi.acomp(AccMode.MANUAL, "C").dim)
    assertTrue(LiveCardsUi.acomp(AccMode.AUTO, "—").dim)
    assertFalse(LiveCardsUi.acomp(AccMode.AUTO, "Am7").dim)
    assertEquals("Am7", LiveCardsUi.acomp(AccMode.AUTO, "Am7").value)
  }

  @Test fun mixWarnsOnlyWhenTheLimitIsBelowSixteen() {
    assertNull(LiveCardsUi.mix(5, 16).warn)
    assertEquals("12/12", LiveCardsUi.mix(12, 12).warn)
    assertEquals("MIX", LiveCardsUi.mix(1, 8).title)
    assertEquals("", LiveCardsUi.mix(1, 8).value)
  }

  @Test fun busOfMapsModulesToBuses() {
    assertEquals(MixBus.SYNTH, LiveCardsUi.busOf(Module.SOM))
    assertEquals(MixBus.DRUMS, LiveCardsUi.busOf(Module.RITMO))
    assertEquals(MixBus.ACCOMP, LiveCardsUi.busOf(Module.ACOMP))
    assertNull(LiveCardsUi.busOf(Module.MIX))
    assertNull(LiveCardsUi.busOf(Module.PALCO))
  }
}
