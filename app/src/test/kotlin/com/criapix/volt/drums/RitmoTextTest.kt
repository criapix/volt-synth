package com.criapix.volt.drums

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test

class RitmoTextTest {
  private fun fails(text: String, vararg words: String) {
    try { RitmoText.parse(text); fail("should not parse") }
    catch (e: RitmoParseException) { for (w in words) assertTrue("'${e.message}' lacks '$w'", e.message!!.contains(w)) }
  }

  private fun withPart(body: String, head: String = "") = """
    nome = X
    categoria = Brasil
    bpm = 100
    compasso = 4/4
    passos = 16
    kit = 06-rock
    $head
    [A]
    $body
    [AA]
    BUM  X...............
  """.trimIndent()

  @Test fun theReferenceRhythmParses() {
    val r = RitmoText.parse(File("src/main/assets/ritmos/rock-pop/rock.txt").readText())
    assertEquals("Rock", r.name); assertEquals("Rock e Pop", r.category); assertEquals(100f, r.bpm, 0f)
    assertEquals("4/4", r.meter); assertEquals(16, r.barSteps); assertEquals("06-rock", r.kitId)
    for (p in 0 until Parts.COUNT) assertTrue("part $p", r.has(p))
    assertEquals(32, r.part(Parts.INTRO)!!.length); assertEquals(32, r.part(Parts.A)!!.length)
    for (f in Parts.FILL_AA..Parts.FILL_BB) assertEquals(16, r.part(f)!!.length)
    val a = r.part(Parts.A)!!
    assertEquals(16, a.tracks.size)
    assertTrue(a.tracks.all { it.length == 32 })  // track length = part length, also for tracks absent from the part
    assertEquals(Step(on = true, velocity = 124, accent = true), a.tracks[0].steps[0])
    assertEquals(Step(on = true, velocity = 100), a.tracks[0].steps[6])
    assertFalse(a.tracks[2].steps.any { it.on })
  }

  @Test fun everySymbolMapsToItsStep() {
    fails(withPart("BUM  .xXgf234mMsStT..."), "múltiplo")
    val ok = RitmoText.parse(withPart("BUM  .xXgf234mMsStT.."))
    val s = ok.part(Parts.A)!!.tracks[0].steps
    assertFalse(s[0].on)
    assertEquals(Step(on = true, velocity = 100), s[1])
    assertEquals(Step(on = true, velocity = 124, accent = true), s[2])
    assertEquals(Step(on = true, velocity = 45), s[3])
    assertEquals(Step(on = true, velocity = 100, flam = true), s[4])
    assertEquals(Step(on = true, velocity = 96, ratchet = 2), s[5])
    assertEquals(3, s[6].ratchet); assertEquals(4, s[7].ratchet); assertEquals(96, s[7].velocity)
    assertEquals(Step(on = true, velocity = 100, artic = 1), s[8])
    assertEquals(Step(on = true, velocity = 124, accent = true, artic = 1), s[9])
    assertEquals(Step(on = true, velocity = 100, artic = 2), s[10])
    assertEquals(Step(on = true, velocity = 124, accent = true, artic = 2), s[11])
    assertEquals(Step(on = true, velocity = 100, artic = 3), s[12])
    assertEquals(Step(on = true, velocity = 124, accent = true, artic = 3), s[13])
  }

  @Test fun palmasIsADrumTrackAndNeedsNoDeclaration() {
    val r = RitmoText.parse(withPart("PLM  ....x.......x...\nBUM  X..............."))
    assertTrue(r.part(Parts.A)!!.tracks[2].steps[4].on)
  }

  @Test fun aPercussionTrackNeedsItsDeclaration() {
    fails(withPart("P1   x..............."), "P1", "declarado")
    val r = RitmoText.parse(withPart("P1   x...............", "P1 = surdo"))
    assertEquals(listOf("surdo", null, null, null, null, null), r.perc)
    assertTrue(r.part(Parts.A)!!.tracks[10].steps[0].on)
  }

  @Test fun theHeaderIsChecked() {
    fails(withPart("BUM  X...............", "P2 = banjo"), "P2", "percussão")
    fails(withPart("BUM  X...............", "bpm = 300"), "bpm")
    fails(withPart("BUM  X...............", "batida = 5"), "batida")
    fails(withPart("BUM  X...............", "swing = 80"), "swing")
    fails(withPart("BUM  X...............", "cor = azul"), "chave desconhecida")
    fails("nome = X\n[A]\nBUM X...", "falta")
    try { RitmoText.parse(withPart("BUM  X..............."), knownKits = setOf("01-a")); fail() } catch (e: RitmoParseException) { assertTrue(e.message!!.contains("kit")) }
  }

  @Test fun partsAndRowsAreChecked() {
    fails(withPart("BUM  X...............\nBUM  X..............."), "repetida")
    fails(withPart("XYZ  X..............."), "trilha desconhecida")
    fails(withPart("BUM  X...?..........."), "símbolos")
    fails(withPart("BUM  X...............\nCX   ....x..."), "tamanhos")
    fails(withPart("BUM  ................"), "nenhum passo")
    fails(withPart("BUM  X...............\n[Z]"), "parte desconhecida")
    fails(withPart("BUM  X...............\n[A]"), "repetida")
    fails(withPart("BUM  X...............").replace("[AA]\nBUM  X...............", "[AA]\nBUM  X...............X..............."), "1 compasso")
    fails("nome = X\ncategoria = a\nbpm = 90\ncompasso = 4/4\npassos = 16\nkit = k\n[A]\nBUM  X...............", "virada")
    fails(withPart("BUM  X...............").replace("[A]", "[B]"), "[A]")
  }

  @Test fun errorsCarryTheLineNumber() {
    try { RitmoText.parse("nome = X\n\n# c\nlixo"); fail() } catch (e: RitmoParseException) { assertEquals(4, e.line); assertTrue(e.message!!.startsWith("linha 4:")) }
  }

  @Test fun commentsSpacesAndBarsAreIgnored() {
    val r = RitmoText.parse(withPart("BUM  X... .... | X... ....   # um comentário"))
    assertEquals(16, r.part(Parts.A)!!.length)
    assertTrue(r.part(Parts.A)!!.tracks[0].steps[8].on)
  }

  @Test fun formatReadsBackToTheSameRhythm() {
    val r = RitmoText.parse(File("src/main/assets/ritmos/rock-pop/rock.txt").readText())
    val again = RitmoText.parse(RitmoText.format(r))
    assertEquals(r, again)
    val s = RitmoText.parse(sampleRitmoText())
    assertEquals(s, RitmoText.parse(RitmoText.format(s)))
  }

  @Test fun formatWritesTheHeaderAndSymbols() {
    val t = RitmoText.format(RitmoText.parse(sampleRitmoText("Um", p1 = "surdo")))
    assertTrue(t.contains("nome = Um")); assertTrue(t.contains("P1 = surdo")); assertTrue(t.contains("[FINAL]"))
    assertNotNull(RitmoText.parse(t))
  }
}
