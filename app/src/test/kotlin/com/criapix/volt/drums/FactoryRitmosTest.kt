package com.criapix.volt.drums

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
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
      val r = try { RitmoText.parse(f.readText(), kits, perc) } catch (e: RitmoParseException) { problems += "${f.path}: ${e.message}"; continue }
      val folder = f.parentFile.name
      RitmoCategories.FOLDERS.entries.firstOrNull { it.value == folder }?.let { if (r.category != it.key) problems += "${f.path}: categoria '${r.category}' em vez de '${it.key}'" }
      if (!r.has(Parts.A)) problems += "${f.path}: sem A"
      if ((Parts.FILL_AA..Parts.FILL_BB).none { r.has(it) }) problems += "${f.path}: sem virada"
      for (p in Parts.FILL_AA..Parts.FILL_BB) r.part(p)?.let { if (it.length != r.barSteps) problems += "${f.path}: virada ${Parts.LABELS[p]} com ${it.length} passos" }
      r.perc.filterNotNull().forEach { if (it !in perc) problems += "${f.path}: som '$it' desconhecido" }
    }
    assertEquals(problems.joinToString("\n"), 0, problems.size)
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
