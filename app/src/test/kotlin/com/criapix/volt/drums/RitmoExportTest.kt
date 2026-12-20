package com.criapix.volt.drums

import java.io.File
import java.util.Locale
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/**
 * With VOLT_RITMO_EXPORT=<dir> writes <dir>/<id>.ritmo.txt for every factory rhythm (what `volt_render --ritmos`
 * reads: "bpm", "kit" with the 258 normalized values, "style"). Without it, only checks the writer on a temp dir.
 */
class RitmoExportTest {
  @get:Rule val tmp = TemporaryFolder()

  private fun export(dir: File): Int {
    dir.mkdirs()
    val params = TestDrumParams.params
    val kits = DrumKitLibrary(TestAssets.kits, File(tmp.root, "nokits"))
    val perc = TestAssets.percussion()
    val lib = RitmoLibrary(TestAssets.ritmos, File(tmp.root, "noritmos"))
    var n = 0
    for ((ref, r) in lib.factoryRitmos()) {
      val values = r.kitId?.let { id ->
        runCatching { DrumKitCodec.toValues(kits.read(DrumKitLibrary.FACTORY + id), params) }.getOrNull()
      } ?: FloatArray(params.all.size) { params.all[it].let { p -> p.toNorm(p.def) } }
      r.perc.forEachIndexed { i, name -> if (name != null) perc.apply(values, i, name, params) }
      val kitLine = values.joinToString(" ") { String.format(Locale.ROOT, "%.6f", it) }
      val text = "bpm ${String.format(Locale.ROOT, "%.2f", r.bpm)}\nkit $kitLine\nstyle ${r.toStyleInts(1).joinToString(" ")}\n"
      File(dir, "${RitmoLibrary.fileSafe(ref.id)}.ritmo.txt").writeText(text)
      n++
    }
    return n
  }

  @Test fun exportsWhenAsked() {
    val dir = System.getenv("VOLT_RITMO_EXPORT")
    if (dir.isNullOrBlank()) return
    assertTrue(export(File(dir)) >= 1)
  }

  @Test fun theWriterProducesThreeLinesPerRhythm() {
    val dir = File(tmp.root, "out")
    val n = export(dir)
    val files = dir.listFiles().orEmpty().filter { it.name.endsWith(".ritmo.txt") }
    assertEquals(n, files.size)
    assertTrue(n >= 1)
    val f = files.first()
    val lines = f.readLines()
    assertEquals(3, lines.size)
    assertTrue(lines[0].startsWith("bpm "))
    val kit = lines[1].split(' ')
    assertEquals("kit", kit[0]); assertEquals(1 + TestDrumParams.params.all.size, kit.size)
    assertEquals(258, TestDrumParams.params.all.size)
    val style = lines[2].split(' ')
    assertEquals("style", style[0])
    assertEquals(2, style[1].toInt()); assertEquals(8, style[3].toInt()); assertEquals(1, style[4].toInt())  // version, parts, serial (style[2] = barSteps)
    assertTrue(!f.name.contains('/') && f.name.contains('-'))
  }
}
