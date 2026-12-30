package com.criapix.volt.ui

import com.criapix.volt.accomp.AccMode
import com.criapix.volt.accomp.LayerPresetRef
import com.criapix.volt.accomp.Layers
import com.criapix.volt.drums.TStep
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class AccompUiTest {
  @Test fun split_colours_only_in_split_below_the_split_note() {
    assertTrue(AccompUi.isSplitKey(53, AccMode.SPLIT, 54))
    assertFalse(AccompUi.isSplitKey(54, AccMode.SPLIT, 54))  // the split key itself is the melody side
    assertFalse(AccompUi.isSplitKey(53, AccMode.AUTO, 54))
    assertFalse(AccompUi.isSplitKey(10, AccMode.MANUAL, 54))
    assertEquals(54, AccompUi.keyboardSplit(AccMode.SPLIT, 54))
    assertNull(AccompUi.keyboardSplit(AccMode.AUTO, 54))
    assertNull(AccompUi.keyboardSplit(AccMode.MANUAL, 54))
  }

  @Test fun labels() {
    assertEquals("SPLIT F#3", AccompUi.splitLabel(54, false))
    assertTrue(AccompUi.splitLabel(54, true).contains("tecla"))
    assertEquals("TOM Sol maior (auto)", AccompUi.keyLabel(7, -1))
    assertEquals("TOM Lá menor", AccompUi.keyLabel(7, 21))  // locked: the locked key wins, no "(auto)"
    assertEquals("TOM — (auto)", AccompUi.keyLabel(-1, -1))
    assertEquals("−1", AccompUi.octaveLabel(-1)); assertEquals("0", AccompUi.octaveLabel(0)); assertEquals("+1", AccompUi.octaveLabel(1))
    assertEquals("80 %", AccompUi.levelText(0.8f))
    assertEquals("100 %", AccompUi.levelText(3f))
  }

  @Test fun chord_readout_dims_without_a_chord() {
    assertTrue(AccompUi.chordDim(AccMode.MANUAL, "Am7"))
    assertTrue(AccompUi.chordDim(AccMode.AUTO, "—"))
    assertFalse(AccompUi.chordDim(AccMode.SPLIT, "C"))
    assertTrue(AccompUi.chordFontSp("C", false) > AccompUi.chordFontSp("Bbdim7", false))
    assertTrue(AccompUi.chordFontSp("C", false) > AccompUi.chordFontSp("C", true))
  }

  @Test fun glow_is_clamped() {
    assertEquals(0f, AccompUi.glow(0f), 0f)
    assertEquals(1f, AccompUi.glow(0.9f), 0f)
    assertEquals(0.75f, AccompUi.glow(0.5f), 1e-6f)
  }

  @Test fun preset_groups_put_the_layer_categories_first() {
    val list = listOf(
      LayerPresetRef("a", "Lead 1", "Lead"), LayerPresetRef("b", "Baixo 1", "Bass"), LayerPresetRef("c", "Cordas 1", "Strings"),
      LayerPresetRef("d", "Pad 1", "Pad"), LayerPresetRef("e", "Piano", "Keys"), LayerPresetRef("f", "Baixo 2", "Bass"),
    )
    val bass = AccompUi.presetGroups(list, Layers.BASS)
    assertEquals("Baixo", bass.first().first)
    assertEquals(listOf("b", "f"), bass.first().second.map { it.id })
    assertEquals(listOf("Pad", "Cordas"), AccompUi.presetGroups(list, Layers.PAD).map { it.first }.take(2))
    assertEquals("Teclas", AccompUi.presetGroups(list, Layers.CHORD).first().first)
    assertEquals(list.size, AccompUi.presetGroups(list, Layers.PAD).sumOf { it.second.size })
  }

  @Test fun bass_symbols() {
    assertEquals(".", HarmonyUi.symbol(Layers.BASS, TStep()))
    assertEquals("5", HarmonyUi.symbol(Layers.BASS, TStep(TStep.NOTE, 100, 5)))
    assertEquals("g", HarmonyUi.symbol(Layers.BASS, TStep(TStep.NOTE, 45, 1)))
    assertEquals("^", HarmonyUi.symbol(Layers.BASS, TStep(TStep.APPROACH_UP, 90, 0)))
    assertEquals("v", HarmonyUi.symbol(Layers.BASS, TStep(TStep.APPROACH_DOWN, 90, 0)))
    assertEquals("-", HarmonyUi.symbol(Layers.BASS, TStep(TStep.TIE, 100, 0)))
  }

  @Test fun chord_and_pad_symbols() {
    assertEquals("x", HarmonyUi.symbol(Layers.CHORD, TStep(TStep.NOTE, 100, 0)))
    assertEquals("X", HarmonyUi.symbol(Layers.CHORD, TStep(TStep.NOTE, 124, 0)))
    assertEquals("g", HarmonyUi.symbol(Layers.PAD, TStep(TStep.NOTE, 45, 0)))
    assertEquals("w", HarmonyUi.symbol(Layers.PAD, TStep(TStep.HOLD, 100, 0)))
  }

  @Test fun every_option_reads_back_as_its_own_symbol() {
    for (layer in 0 until Layers.COUNT) {
      val opts = HarmonyUi.options(layer)
      assertEquals(".", opts.first().first)
      assertEquals("symbols are unique", opts.size, opts.map { it.first }.toSet().size)
      for ((sym, step) in opts) assertEquals("layer $layer", sym, HarmonyUi.symbol(layer, step))
    }
    assertEquals(setOf("."," 1".trim(),"2","3","4","5","6","7","8","9","^","v","g","-"), HarmonyUi.options(Layers.BASS).map { it.first }.toSet())
    assertEquals(listOf(".", "x", "X", "g", "-"), HarmonyUi.options(Layers.CHORD).map { it.first })
    assertEquals(listOf(".", "x", "X", "g", "-", "w"), HarmonyUi.options(Layers.PAD).map { it.first })
  }

  @Test fun option_steps_are_valid_for_the_engine() {
    for (layer in 0 until Layers.COUNT) for ((_, s) in HarmonyUi.options(layer)) {
      assertTrue(s.velocity in 1..127)
      assertTrue(s.degree in 0..9)
      if (layer == Layers.BASS && s.kind == TStep.NOTE) assertTrue(s.degree in 1..9)
    }
  }

  @Test fun length_cycle() {
    assertEquals(listOf(16, 8, 32), HarmonyUi.lengthChoices(16))
    assertEquals(listOf(64, 32), HarmonyUi.lengthChoices(64))
    assertEquals(listOf(12, 6, 24), HarmonyUi.lengthChoices(12))
    assertEquals(listOf(1, 2), HarmonyUi.lengthChoices(1))
    assertEquals(8, HarmonyUi.nextLength(16, 16))
    assertEquals(32, HarmonyUi.nextLength(8, 16))
    assertEquals(16, HarmonyUi.nextLength(32, 16))
    assertEquals(16, HarmonyUi.nextLength(5, 16))  // unknown: back to the part's length
  }

  @Test fun columns_and_playhead() {
    assertEquals(16, HarmonyUi.columns(16, listOf(16, 8, 0)))
    assertEquals(32, HarmonyUi.columns(16, listOf(32, 8, 0)))
    assertEquals(64, HarmonyUi.columns(16, listOf(99, 0, 0)))
    assertEquals(-1, HarmonyUi.playhead(false, 1, 1, 3, 16))
    assertEquals(-1, HarmonyUi.playhead(true, 2, 1, 3, 16))  // another part sounds
    assertEquals(-1, HarmonyUi.playhead(true, 1, 1, 3, 0))
    assertEquals(3, HarmonyUi.playhead(true, 1, 1, 3, 16))
    assertEquals(3, HarmonyUi.playhead(true, 1, 1, 11, 8))   // a shorter track wraps at its own length
  }

  @Test fun cell_hit_testing() {
    val lengths = listOf(16, 8, 0)
    // 160 x 90, 16 columns of 10, 3 rows of 30.
    assertEquals(0 to 0, HarmonyUi.cellAt(1f, 1f, 160f, 90f, 16, 3, lengths))
    assertEquals(0 to 15, HarmonyUi.cellAt(159f, 29f, 160f, 90f, 16, 3, lengths))
    assertEquals(1 to 7, HarmonyUi.cellAt(79f, 31f, 160f, 90f, 16, 3, lengths))
    assertNull(HarmonyUi.cellAt(81f, 31f, 160f, 90f, 16, 3, lengths))  // past the 8-step track
    assertNotNull(HarmonyUi.cellAt(159f, 89f, 160f, 90f, 16, 3, lengths))  // length 0: every column
    assertNull(HarmonyUi.cellAt(-1f, 5f, 160f, 90f, 16, 3, lengths))
    assertNull(HarmonyUi.cellAt(5f, 90f, 160f, 90f, 16, 3, lengths))
  }

  @Test fun large_chord_readout_is_bigger_than_the_full_one() {
    assertTrue(AccompUi.chordFontSp("C", compact = false, large = true) > AccompUi.chordFontSp("C", compact = false))
    assertTrue(AccompUi.chordFontSp("C", false, true) > AccompUi.chordFontSp("Bbdim7", false, true))
    assertEquals(26f, AccompUi.chordFontSp("C", false, true), 0.01f)
  }

  @Test fun layer_rows_are_34_on_a_phone_and_38_on_a_tablet() {
    assertEquals(34f, AccompUi.layerRowDp(false), 0f)
    assertEquals(38f, AccompUi.layerRowDp(true), 0f)
  }

  @Test fun manual_hint_and_mode_extras() {
    assertTrue(AccompUi.MANUAL_HINT.contains("bateria"))
    assertTrue(AccompUi.MANUAL_HINT.contains("teclado"))
  }
}
