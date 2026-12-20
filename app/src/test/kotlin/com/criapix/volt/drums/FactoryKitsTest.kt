package com.criapix.volt.drums

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** The kits shipped in assets/drumkits: they decode, use only names of the drum table, stay in range and set everything. */
class FactoryKitsTest {
  private val p = TestDrumParams.params
  private val dir = File("src/main/assets/drumkits")  // Gradle runs unit tests from app/
  private val files: List<File> get() = dir.listFiles { f -> f.name.endsWith(".json") }.orEmpty().sortedBy { it.name }

  private fun decode(f: File): DrumKitFile = DrumKitCodec.decode(f.readText(Charsets.UTF_8))

  @Test fun theTenFactoryKitsArePresentInOrder() {
    assertEquals(
      listOf("Ritmo 808", "Ritmo 909", "Linn", "DMX", "Ritmo 707", "Rock", "Jazz (baqueta)", "Jazz (escovinha)", "Estúdio", "Latino"),
      files.map { decode(it).name },
    )
    assertEquals(
      listOf("01-ritmo-808", "02-ritmo-909", "03-linn", "04-dmx", "05-ritmo-707", "06-rock", "07-jazz-baqueta", "08-jazz-escovinha", "09-estudio", "10-latino"),
      files.map { it.nameWithoutExtension },
    )
  }

  @Test fun everyKitDecodesAndUsesOnlyKnownNames() {
    assertTrue("no kits found in ${dir.absolutePath}", files.isNotEmpty())
    for (f in files) {
      val kit = decode(f)
      assertEquals(DrumKitCodec.FORMAT, kit.format)
      assertTrue("${f.name}: empty name", kit.name.isNotBlank())
      assertTrue("${f.name}: category ${kit.category}", kit.category == "Eletrônica" || kit.category == "Acústica")
      for (name in kit.values.keys) assertTrue("${f.name}: unknown parameter $name", p[name] != null)
    }
  }

  @Test fun everyValueIsInRangeAndEveryParameterIsSet() {
    for (f in files) {
      val kit = decode(f)
      for ((name, v) in kit.values) {
        val q = p[name]!!
        assertTrue("${f.name}: $name = $v outside ${q.min}..${q.max}", v.isFinite() && v >= q.min - 1e-4f && v <= q.max + 1e-4f)
      }
      val missing = p.all.filter { it.name !in kit.values }.map { it.name }
      assertTrue("${f.name}: not set explicitly: $missing", missing.isEmpty())
    }
  }

  @Test fun toValuesRoundTripsTheFileValues() {
    for (f in files) {
      val kit = decode(f)
      val warnings = ArrayList<String>()
      val v = DrumKitCodec.toValues(kit, p, { warnings += it })
      assertTrue("${f.name}: $warnings", warnings.isEmpty())
      for ((name, real) in kit.values) {
        val q = p[name]!!
        val tol = (q.max - q.min) * 1e-3f
        assertEquals("${f.name}: $name", real, q.toReal(v[q.id]), tol.coerceAtLeast(1e-3f))
      }
    }
  }
}
