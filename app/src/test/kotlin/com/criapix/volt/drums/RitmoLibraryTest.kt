package com.criapix.volt.drums

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class RitmoLibraryTest {
  @get:Rule val tmp = TemporaryFolder()
  private val factory = listOf(
    "latino-jazz/salsa" to sampleRitmoText("Salsa").replace("Rock e Pop", "Latino e Jazz"),
    "brasil/samba" to sampleRitmoText("Samba").replace("Rock e Pop", "Brasil"),
    "brasil/bossa" to sampleRitmoText("Bossa").replace("Rock e Pop", "Brasil"),
    "quebrado/x" to "lixo",
  )
  private fun lib() = RitmoLibrary({ factory }, File(tmp.root, "user"))

  @Test fun factoryRhythmsComeFirstByCategoryAndBrokenOnesAreSkipped() {
    val all = lib().all()
    assertEquals(listOf("factory:brasil/bossa", "factory:brasil/samba", "factory:latino-jazz/salsa"), all.map { it.id })
    assertEquals(listOf("Brasil", "Brasil", "Latino e Jazz"), all.map { it.category })
    assertEquals(90f, all[0].bpm, 0f); assertEquals("4/4", all[0].meter); assertTrue(all.none { it.isUser })
  }

  @Test fun createReadRoundTripsAUserRhythm() {
    val l = lib()
    val r = l.read("factory:brasil/samba")
    val ref = l.create(r.copy(name = "Meu"))
    assertTrue(ref.isUser); assertEquals(RitmoCategories.MINE, ref.category)
    assertEquals(r.copy(name = "Meu"), l.read(ref.id))
    assertEquals(ref, l.all().last())
    assertEquals("the file stays small", true, File(tmp.root, "user").listFiles()!!.single().length() < 100_000)
  }

  @Test fun namesAreMadeUnique() {
    val l = lib()
    val r = l.read("factory:brasil/samba")
    assertEquals("Samba (meu)", l.copyName("Samba"))
    l.create(r.copy(name = l.copyName("Samba")))
    assertEquals("Samba (meu 2)", l.copyName("Samba"))
    val dup = l.create(r.copy(name = "Samba (meu)"))
    assertEquals("Samba (meu) 2", dup.name)
    assertEquals("Livre", l.uniqueName("Livre"))
  }

  @Test fun renameDeleteAndTheFactoryIsProtected() {
    val l = lib()
    val ref = l.create(l.read("factory:brasil/samba").copy(name = "A"))
    assertEquals("B", l.rename(ref.id, "B")!!.name)
    assertEquals("B", l.read(ref.id).name)
    assertNull(l.rename("factory:brasil/samba", "x")); assertNull(l.rename(ref.id, "  "))
    l.delete(ref.id)
    assertTrue(l.all().none { it.isUser })
    try { l.delete("factory:brasil/samba"); fail() } catch (e: IllegalArgumentException) {}
    try { l.read("user:none"); fail() } catch (e: RitmoError) {}
  }

  @Test fun importAndExportUseTheTextNotation() {
    val l = lib()
    val ref = l.importText(sampleRitmoText("Importado"))
    assertEquals("Importado", ref.name); assertTrue(ref.isUser)
    val text = l.exportText(ref.id)
    assertEquals(l.read(ref.id), RitmoText.parse(text))
    assertTrue(l.exportText("factory:brasil/samba").contains("nome = Samba"))
    try { l.importText("nome = x"); fail() } catch (e: RitmoParseException) {}
    assertEquals(1, l.all().count { it.isUser })
  }

  @Test fun fileSafeIdsHaveNoSlash() {
    assertEquals("brasil-samba", RitmoLibrary.fileSafe("factory:brasil/samba"))
  }

  @Test fun anUnreadableUserFileIsIgnored() {
    File(tmp.root, "user").mkdirs()
    File(tmp.root, "user/bad.json").writeText("{")
    assertFalse(lib().all().any { it.isUser })
  }
}
