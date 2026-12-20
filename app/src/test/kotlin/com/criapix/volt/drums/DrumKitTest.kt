package com.criapix.volt.drums

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class DrumKitTest {
  @get:Rule val tmp = TemporaryFolder()
  private val p = TestDrumParams.params

  @Test fun missingValuesGetDefaultsAndUnknownOnesAreIgnoredWithAWarning() {
    val warnings = ArrayList<String>()
    val f = DrumKitFile(name = "x", values = mapOf("kick.decay" to 1.0f, "nope.param" to 3f))
    val v = DrumKitCodec.toValues(f, p, { warnings += it })
    val decay = p["kick.decay"]!!
    assertEquals(1.0f, decay.toReal(v[decay.id]), 1e-3f)
    val level = p["snare.level"]!!
    assertEquals(level.toNorm(level.def), v[level.id], 1e-6f)
    assertEquals(1, warnings.size)
    assertTrue(warnings[0].contains("nope.param"))
  }

  @Test fun valuesAreClamped() {
    val f = DrumKitFile(name = "x", values = mapOf("kick.level" to 5f, "kick.tune" to -99f))
    val v = DrumKitCodec.toValues(f, p)
    assertEquals(1f, v[p["kick.level"]!!.id], 0f)
    assertEquals(0f, v[p["kick.tune"]!!.id], 0f)
  }

  @Test fun fromValuesToValuesRoundTrips() {
    val v = FloatArray(p.all.size) { (it % 7) / 6f }
    val snapped = FloatArray(v.size) { p.all[it].let { q -> q.toNorm(q.toReal(v[it])) } }
    val file = DrumKitCodec.fromValues("Meu kit", "Eletrônica", snapped, p)
    assertEquals(p.all.size, file.values.size)
    val back = DrumKitCodec.toValues(DrumKitCodec.decode(DrumKitCodec.encode(file)), p)
    for (i in v.indices) assertEquals(p.all[i].name, snapped[i], back[i], 2e-4f)
  }

  @Test fun decodeRejectsOtherFilesAndGarbage() {
    for (bad in listOf("nope", "{\"format\":\"other\",\"name\":\"a\"}", "{\"name\":\"a\",\"format\":\"volt-drumkit\",\"values\":[1]}")) {
      try { DrumKitCodec.decode(bad); fail("accepted: $bad") } catch (e: DrumKitError) { }
    }
    val ok = DrumKitCodec.decode("{\"format\":\"volt-drumkit\",\"version\":1,\"name\":\"a\",\"category\":\"b\",\"values\":{\"kick.tune\":2}}")
    assertEquals("a", ok.name); assertEquals(2f, ok.values["kick.tune"]!!, 0f)
  }

  private fun kit(name: String, cat: String = "Eletrônica") = DrumKitCodec.encode(DrumKitFile(name = name, category = cat))

  @Test fun libraryListsFactoryFirstThenUser() {
    val lib = DrumKitLibrary({ listOf("02-b" to kit("B"), "01-a" to kit("A"), "bad" to "garbage") }, File(tmp.root, "user"))
    // The source's order is kept; an unreadable file is skipped.
    assertEquals(listOf("factory:02-b", "factory:01-a"), lib.all().map { it.id })
    val r = lib.create(DrumKitFile(name = "Z kit"))
    assertTrue(r.id.startsWith("user:") && r.isUser)
    lib.create(DrumKitFile(name = "a kit"))
    assertEquals(listOf("B", "A", "a kit", "Z kit"), lib.all().map { it.name })
    assertEquals("A", lib.read("factory:01-a").name)
    assertEquals("Z kit", lib.read(r.id).name)
  }

  @Test fun overwriteAndDeleteOnlyTouchUserKits() {
    val lib = DrumKitLibrary({ listOf("01-a" to kit("A")) }, File(tmp.root, "user"))
    val r = lib.create(DrumKitFile(name = "mine"))
    lib.overwrite(r.id, DrumKitFile(name = "renamed", values = mapOf("kick.tune" to 3f)))
    assertEquals("renamed", lib.read(r.id).name)
    assertEquals(listOf("A", "renamed"), lib.all().map { it.name })
    try { lib.overwrite("factory:01-a", DrumKitFile(name = "x")); fail() } catch (e: IllegalArgumentException) { }
    try { lib.delete("factory:01-a"); fail() } catch (e: IllegalArgumentException) { }
    lib.delete(r.id)
    assertEquals(listOf("A"), lib.all().map { it.name })
    try { lib.read(r.id); fail() } catch (e: DrumKitError) { }
    assertFalse(File(tmp.root, "user/${r.id.removePrefix("user:")}.json").exists())
  }
}
