package com.criapix.volt.preset

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class FactoryCategoriesTest {
  @Test fun everyBankHasOneKnownCategoryPerVoice() {
    for ((stem, codes) in FactoryCategories.BANKS) {
      assertEquals(stem, 32, codes.length)
      for (i in 0 until 32) assertTrue("$stem ${i + 1}", FactoryCategories.of(stem, i) in PresetCodec.CATEGORIES)
    }
  }

  @Test fun spotChecksAndUnknownCartridges() {
    assertEquals("Brass", FactoryCategories.of("rom1a", 0))      // BRASS 1
    assertEquals("Piano", FactoryCategories.of("ROM1A", 7))      // PIANO 1
    assertEquals("Bass", FactoryCategories.of("rom1b", 31))      // BASS 4
    assertEquals("FX", FactoryCategories.of("rom4b", 31))        // EXPLOSION
    assertNull(FactoryCategories.of("meu-banco", 0))
    assertNull(FactoryCategories.of("rom1a", 32))
  }

  /** With the real cartridges present, the table agrees with the obvious voice names. */
  @Test fun theTableAgreesWithTheVoiceNames() {
    val rules = listOf(
      Regex("^(SYN-?)?LEAD (GUITR|[0-9])|HEAVYMETAL") to "Lead",
      Regex("^(SYN-?)?BASS( |$)|E\\.BASS|FRETLESS|PLUCK BASS") to "Bass",
      Regex("^PIANO|E\\.GRAND|HONKY") to "Piano",
      Regex("E\\.PIANO|CLAV|HARPSICH|CELESTE") to "Keys",
      Regex("ORGAN|PIPES") to "Organ",
      Regex("GUIT|SITAR|KOTO|BANJO|^LUTE|^HARP ") to "Guitar",
      Regex("^(STRINGS|STRG ENS)") to "Strings",
      Regex("^(BRASS|SYNBRASS)") to "Brass",
      Regex("FLUTE|OBOE|CLARINET|BASSOON|PICCOLO|SAX") to "Winds",
      Regex("VIBE|MARIMBA|XYLOPHONE|GLOKENSPL|CHIMES|BELLS") to "Mallets",
      Regex("^VOICE") to "Voice",
    )
    for (f in Dx7Fixtures.cartridges()) {
      val stem = f.name.removeSuffix(".syx")
      if (stem.lowercase() !in FactoryCategories.BANKS) continue
      Dx7Codec.readBank(f.readBytes(), stem).presets.forEachIndexed { i, p ->
        val name = p.name.trim()
        // Layered voices ("HARP-FLUTE", "BRS-CHIME") are placed by ear; the first matching rule only covers plain names.
        if ('-' in name && !name.startsWith("SYN") && !name.startsWith("E.")) return@forEachIndexed
        rules.firstOrNull { it.first.containsMatchIn(name) }?.let { (_, cat) ->
          assertEquals("$stem ${i + 1} $name", cat, FactoryCategories.of(stem, i))
        }
      }
    }
  }
}
