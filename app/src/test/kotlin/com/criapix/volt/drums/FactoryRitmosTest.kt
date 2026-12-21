package com.criapix.volt.drums

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Test

/** Every rhythm file in assets/ritmos must parse with the app's own parser (same rules as tools/check-ritmos.py). */
class FactoryRitmosTest {
  companion object {
    /** The integrator raises this to 40 once the composers have landed. */
    const val MIN_COUNT = 40
    val root = File("src/main/assets/ritmos")
    fun files(): List<File> = root.walkTopDown().filter { it.isFile && it.name.endsWith(".txt") }.sortedBy { it.path }.toList()
    fun kitIds(): Set<String> =
      (File("src/main/assets/drumkits").listFiles().orEmpty().filter { it.name.endsWith(".json") }.map { it.name.removeSuffix(".json") } + listOf("09-estudio", "10-latino")).toSet()
    /** The factory preset stems (assets/presets/factory), for the BAIXO, ACORDE and PAD header keys. */
    fun presetStems(): Set<String> =
      File("src/main/assets/presets/factory").listFiles().orEmpty().filter { it.name.endsWith(".json") }.map { it.name.removeSuffix(".json") }.toSet()
    /** The check "every rhythm has a BAI line in A" runs once this many rhythms have one (the composers land in parallel). */
    const val BAI_GATE = 20
    /** The names in assets/percussao.json, or the design list while the file is absent. */
    fun percNames(): Set<String> {
      val f = File("src/main/assets/percussao.json")
      return if (f.exists()) Percussion.parse(f.readText()).names() else Percussion.NAMES
    }
  }

  @Test fun everyRhythmParsesWithAAndFills() {
    val fs = files()
    assertTrue("only ${fs.size} rhythm files", fs.size >= MIN_COUNT)
    val kits = kitIds(); val perc = percNames()
    val problems = ArrayList<String>()
    for (f in fs) {
      val r = try { RitmoText.parse(f.readText(), kits, perc, presetStems()) } catch (e: RitmoParseException) { problems += "${f.path}: ${e.message}"; continue }
      val folder = f.parentFile.name
      RitmoCategories.FOLDERS.entries.firstOrNull { it.value == folder }?.let { if (r.category != it.key) problems += "${f.path}: categoria '${r.category}' em vez de '${it.key}'" }
      if (!r.has(Parts.A)) problems += "${f.path}: sem A"
      if ((Parts.FILL_AA..Parts.FILL_BB).none { r.has(it) }) problems += "${f.path}: sem virada"
      for (p in Parts.FILL_AA..Parts.FILL_BB) r.part(p)?.let { if (it.length != r.barSteps) problems += "${f.path}: virada ${Parts.LABELS[p]} com ${it.length} passos" }
      r.perc.filterNotNull().forEach { if (it !in perc) problems += "${f.path}: som '$it' desconhecido" }
    }
    assertEquals(problems.joinToString("\n"), 0, problems.size)
  }

  @Test fun everyBassLineUsesDegreesThatFitItsPart() {
    // The parser already checks symbols and lengths; this checks what a composer can get wrong that it cannot see.
    val problems = ArrayList<String>()
    for (f in files()) {
      val r = RitmoText.parse(f.readText(), kitIds(), percNames())
      for (p in 0 until Parts.COUNT) {
        val h = r.harmony.getOrNull(p) ?: continue
        val len = r.part(p)?.length ?: continue
        for (layer in 0 until 3) {
          val t = h.layer(layer)
          if (t.length != 0 && t.length != len) problems += "${f.path} [${Parts.KEYS[p]}] ${com.criapix.volt.accomp.Layers.SHORT[layer]}: ${t.length} passos em vez de $len"
        }
      }
      // A layer that plays somewhere needs its suggested preset in the header (BAIXO, ACORDE, PAD).
      for (layer in 0 until 3) {
        val used = r.harmony.any { it != null && !it.layer(layer).isEmpty() }
        if (used && r.presets[layer] == null) problems += "${f.path}: a camada ${com.criapix.volt.accomp.Layers.SHORT[layer]} toca mas falta ${com.criapix.volt.accomp.Layers.LABELS[layer]} = ... no cabeçalho"
      }
    }
    assertEquals(problems.joinToString("\n"), 0, problems.size)
  }

  @Test fun everyRhythmHasABassLineInPartA() {
    val rs = files().map { it to RitmoText.parse(it.readText(), kitIds(), percNames()) }
    val with = rs.count { (_, r) -> r.harmony.getOrNull(Parts.A)?.bass?.isEmpty() == false }
    assumeTrue("only $with of ${rs.size} rhythms have a BAI line in A (the check starts at $BAI_GATE)", with >= BAI_GATE)
    val missing = rs.filter { (_, r) -> r.harmony.getOrNull(Parts.A)?.bass?.isEmpty() != false }.map { it.first.path }
    assertEquals("sem BAI em [A]:\n" + missing.joinToString("\n"), 0, missing.size)
  }

  @Test fun everyRhythmFormatsAndReadsBack() {
    val kits = kitIds()
    for (f in files()) {
      val r = RitmoText.parse(f.readText(), kits)
      assertEquals(f.path, r, RitmoText.parse(RitmoText.format(r), kits))
    }
  }

  @Test fun idsAreUniqueAndFileSafe() {
    val ids = files().map { it.parentFile.name + "-" + it.name.removeSuffix(".txt") }
    assertEquals(ids.size, ids.toSet().size)
  }
}
