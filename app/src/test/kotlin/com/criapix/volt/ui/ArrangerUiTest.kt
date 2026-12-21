package com.criapix.volt.ui

import com.criapix.volt.drums.ArrCmd
import com.criapix.volt.drums.DrumTracks
import com.criapix.volt.drums.EngineView
import com.criapix.volt.drums.Pattern
import com.criapix.volt.drums.Parts
import com.criapix.volt.drums.Ritmo
import com.criapix.volt.drums.RitmoCategories
import com.criapix.volt.drums.RitmoRef
import com.criapix.volt.drums.Step
import com.criapix.volt.drums.Track
import com.criapix.volt.midi.MidiAction
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class ArrangerUiTest {
  private fun notes(): Pattern = Pattern.empty().let { p ->
    p.copy(tracks = p.tracks.map { if (it.voice == 0) it.copy(steps = it.steps.mapIndexed { i, s -> if (i == 0) Step(on = true) else s }) else it })
  }

  /** A rhythm with INTRO, A, B, one fill and no FINAL. */
  private val ritmo = Ritmo("Teste", RitmoCategories.ROCK_POP)
    .withPart(Parts.INTRO, notes()).withPart(Parts.A, notes()).withPart(Parts.B, notes()).withPart(Parts.FILL_AB, notes())

  private fun view(part: Int = -1, pending: Int = -1, variation: Int = Parts.A, armed: Int = 0, fillTarget: Int = -1) =
    EngineView(part >= 0, 0, 0f, IntArray(DrumTracks.COUNT), IntArray(DrumTracks.COUNT), FloatArray(DrumTracks.COUNT), part, pending, 0, variation, armed, fillTarget)

  private fun st(b: ArrangerUi.Btn, r: Ritmo? = ritmo, v: EngineView = view()) = ArrangerUi.state(b, r, v)

  @Test fun no_rhythm_means_a_dark_bar() {
    for (b in ArrangerUi.Btn.entries) {
      val s = ArrangerUi.state(b, null, view(part = Parts.A, armed = 3))
      assertFalse(b.name, s.enabled); assertFalse(b.name, s.lit); assertFalse(b.name, s.blink); assertFalse(b.name, s.armed)
    }
  }

  @Test fun an_empty_part_is_disabled() {
    assertTrue(st(ArrangerUi.Btn.INTRO).enabled)
    assertFalse(st(ArrangerUi.Btn.FINAL).enabled)  // the rhythm has no FINAL
    assertTrue(st(ArrangerUi.Btn.FILL).enabled)    // some fill exists
    assertFalse(st(ArrangerUi.Btn.FILL, ritmo.withPart(Parts.FILL_AB, null)).enabled)
    assertTrue(st(ArrangerUi.Btn.SYNC).enabled)
    assertFalse(st(ArrangerUi.Btn.B, ritmo.withPart(Parts.B, null)).enabled)
  }

  @Test fun lit_follows_the_sounding_part_and_the_variation() {
    assertTrue(st(ArrangerUi.Btn.A, v = view(Parts.A)).lit)
    assertFalse(st(ArrangerUi.Btn.B, v = view(Parts.A)).lit)
    assertTrue(st(ArrangerUi.Btn.B, v = view(Parts.B, variation = Parts.B)).lit)
    assertTrue(st(ArrangerUi.Btn.INTRO, v = view(Parts.INTRO)).lit)
    assertFalse(st(ArrangerUi.Btn.A, v = view(Parts.INTRO)).lit)  // during the intro only INTRO is lit
    assertTrue(st(ArrangerUi.Btn.FILL, v = view(Parts.FILL_AB, variation = Parts.B)).lit)
    assertTrue(st(ArrangerUi.Btn.FINAL, ritmo.withPart(Parts.FINAL, notes()), view(Parts.FINAL)).lit)
  }

  @Test fun stopped_shows_the_chosen_start_variation() {
    assertTrue(st(ArrangerUi.Btn.A, v = view(variation = Parts.A)).lit)
    assertTrue(st(ArrangerUi.Btn.B, v = view(variation = Parts.B)).lit)
  }

  @Test fun blinking_is_pending_or_fill_target() {
    assertTrue(st(ArrangerUi.Btn.B, v = view(Parts.FILL_AB, fillTarget = Parts.B)).blink)
    assertFalse(st(ArrangerUi.Btn.A, v = view(Parts.FILL_AB, fillTarget = Parts.B)).blink)
    assertTrue(st(ArrangerUi.Btn.B, v = view(Parts.A, pending = Parts.B)).blink)
    assertTrue(st(ArrangerUi.Btn.INTRO, v = view(Parts.A, pending = Parts.INTRO)).blink)
    assertTrue(st(ArrangerUi.Btn.FINAL, v = view(Parts.A, pending = Parts.FINAL)).blink)
  }

  @Test fun armed_is_the_pulsing_outline() {
    assertTrue(st(ArrangerUi.Btn.INTRO, v = view(armed = 1)).armed)
    assertFalse(st(ArrangerUi.Btn.SYNC, v = view(armed = 1)).armed)
    assertTrue(st(ArrangerUi.Btn.SYNC, v = view(armed = 2)).armed)
    assertTrue(st(ArrangerUi.Btn.SYNC, v = view(armed = 3)).armed && st(ArrangerUi.Btn.INTRO, v = view(armed = 3)).armed)
  }

  @Test fun buttons_send_their_command_and_are_learn_targets() {
    val cmd = ArrangerUi.Btn.entries.associate { it to it.cmd }
    assertEquals(ArrCmd.INTRO, cmd[ArrangerUi.Btn.INTRO]); assertEquals(ArrCmd.A, cmd[ArrangerUi.Btn.A])
    assertEquals(ArrCmd.B, cmd[ArrangerUi.Btn.B]); assertEquals(ArrCmd.FILL, cmd[ArrangerUi.Btn.FILL])
    assertEquals(ArrCmd.FINAL, cmd[ArrangerUi.Btn.FINAL]); assertEquals(ArrCmd.SYNC, cmd[ArrangerUi.Btn.SYNC])
    assertEquals(
      listOf(MidiAction.ARR_INTRO, MidiAction.ARR_A, MidiAction.ARR_B, MidiAction.ARR_FILL, MidiAction.ARR_FINAL, MidiAction.ARR_SYNC),
      ArrangerUi.Btn.entries.map { it.action },
    )
  }

  @Test fun tabs_mark_edit_sounding_and_empty() {
    val t = ArrangerUi.tab(Parts.A, ritmo, Parts.A, view(Parts.A))
    assertTrue(t.selected); assertTrue(t.sounding); assertFalse(t.dim)
    val f = ArrangerUi.tab(Parts.FINAL, ritmo, Parts.A, view(Parts.A))
    assertFalse(f.selected); assertFalse(f.sounding); assertTrue(f.dim)
    assertTrue(ArrangerUi.tab(Parts.A, null, Parts.A, view()).dim)
    assertFalse(ArrangerUi.tab(Parts.A, ritmo, Parts.B, view()).sounding)  // stopped: nothing sounds
  }

  // ---- the picker ----

  private fun ref(id: String, cat: String, user: Boolean = false) = RitmoRef(id, id, cat, 100f, "4/4", user)

  @Test fun picker_tabs_group_by_category_and_user() {
    val all = listOf(ref("a", RitmoCategories.BRASIL), ref("b", RitmoCategories.GROOVE), ref("c", RitmoCategories.MINE, user = true))
    assertEquals(listOf("a"), RitmoPickerUi.inCategory(all, RitmoCategories.BRASIL).map { it.id })
    assertEquals(listOf("c"), RitmoPickerUi.inCategory(all, RitmoCategories.MINE).map { it.id })
    assertTrue(RitmoPickerUi.inCategory(all, RitmoCategories.LATINO_JAZZ).isEmpty())
  }

  @Test fun picker_opens_on_the_loaded_rhythms_tab() {
    val all = listOf(ref("b", RitmoCategories.GROOVE), ref("c", RitmoCategories.MINE, user = true))
    assertEquals(RitmoCategories.ALL.indexOf(RitmoCategories.GROOVE), RitmoPickerUi.firstTab(all, all[0]))
    assertEquals(RitmoCategories.ALL.indexOf(RitmoCategories.MINE), RitmoPickerUi.firstTab(all, all[1]))
    assertEquals(RitmoCategories.ALL.indexOf(RitmoCategories.GROOVE), RitmoPickerUi.firstTab(all, null))  // first tab with rhythms
    assertEquals(0, RitmoPickerUi.firstTab(emptyList(), null))
  }

  @Test fun picker_subtitle() {
    assertEquals("92 BPM · 6/8", RitmoPickerUi.subtitle(RitmoRef("x", "X", "c", 92.4f, "6/8", false)))
  }
}
