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

  // ---- accompaniment notation (acomp design 3) ----

  private val drum = "BUM  X...x...X...x..."

  @Test fun bassSymbolsMapToTheirSteps() {
    val r = RitmoText.parse(withPart("$drum\nBAI  1.357^v-g2469.8."))
    val s = r.harmony[Parts.A]!!.bass
    assertEquals(16, s.length)
    assertEquals(TStep(TStep.NOTE, 100, 1), s.steps[0])
    assertEquals(TStep(), s.steps[1])
    assertEquals(TStep(TStep.NOTE, 100, 3), s.steps[2])
    assertEquals(TStep(TStep.NOTE, 100, 5), s.steps[3])
    assertEquals(TStep(TStep.NOTE, 100, 7), s.steps[4])
    assertEquals(TStep(TStep.APPROACH_UP, 90, 0), s.steps[5])
    assertEquals(TStep(TStep.APPROACH_DOWN, 90, 0), s.steps[6])
    assertEquals(TStep(TStep.TIE, 100, 0), s.steps[7])
    assertEquals(TStep(TStep.NOTE, 45, 1), s.steps[8])  // ghost root
    assertEquals(TStep(TStep.NOTE, 100, 2), s.steps[9])
    assertEquals(TStep(TStep.NOTE, 100, 9), s.steps[12])
    assertEquals(TStep(TStep.NOTE, 100, 8), s.steps[14])
    assertTrue(r.harmony[Parts.B] == null)
  }

  @Test fun chordAndPadSymbolsMapToTheirSteps() {
    val r = RitmoText.parse(withPart("$drum\nACO  ..x.X.g.-.......\nPAD  w.......x.-.g..."))
    val a = r.harmony[Parts.A]!!
    assertEquals(TStep(TStep.NOTE, 100, 0), a.chord.steps[2])
    assertEquals(TStep(TStep.NOTE, 124, 0), a.chord.steps[4])
    assertEquals(TStep(TStep.NOTE, 45, 0), a.chord.steps[6])
    assertEquals(TStep(TStep.TIE, 100, 0), a.chord.steps[8])
    assertEquals(TStep(TStep.HOLD, 100, 0), a.pad.steps[0])
    assertEquals(TStep(TStep.NOTE, 100, 0), a.pad.steps[8])
    assertEquals(TStep(TStep.TIE, 100, 0), a.pad.steps[10])
    assertTrue(a.bass.isEmpty() && a.bass.length == 0)
  }

  @Test fun tonalLinesAreCheckedLikeDrumLines() {
    fails(withPart("$drum\nBAI  1...5..."), "tamanhos")
    fails(withPart("$drum\nBAI  1...5...1...5...\nBAI  1...5...1...5..."), "repetida")
    fails(withPart("$drum\nBAI  1...5...1...5..0"), "símbolos")   // there is no degree 0
    fails(withPart("$drum\nACO  w..............."), "símbolos")  // 'w' is for the pad
    fails(withPart("$drum\nACO  ..x...^........."), "símbolos")
    fails(withPart("$drum\nPAD  w...............\nPAD  w..............."), "repetida")
    fails(withPart("$drum\nBAI  1...5...1...5...1"), "tamanhos")
  }

  @Test fun theErrorsCarryTheLineNumberOfTheTonalLine() {
    try { RitmoText.parse(withPart("$drum\nACO  ..x...?.........")); fail() }
    catch (e: RitmoParseException) { assertTrue(e.message!!, e.message!!.startsWith("linha ")); assertTrue(e.line > 0) }
  }

  @Test fun aPartWithOnlyTonalLinesStillHasNoDrumStep() {
    fails(withPart("BUM  ................\nBAI  1...5...1...5..."), "nenhum passo ligado")
    fails(withPart("ACO  x...x...x...x..."), "nenhum passo ligado")
  }

  @Test fun anAllRestTonalLineIsTheSameAsNoLine() {
    val a = RitmoText.parse(withPart("$drum\nBAI  ................"))
    val b = RitmoText.parse(withPart(drum))
    assertEquals(b, a)
    assertTrue(a.harmony.all { it == null })
  }

  @Test fun theAccompanimentHeaderKeys() {
    val r = RitmoText.parse(withPart(drum, "BAIXO = 011-baixo-redondo\nACORDE = 071-piano-eletrico\nPAD = 050-cordas-suaves\ntroca = 1,3\nsetima = sim"))
    assertEquals(listOf("011-baixo-redondo", "071-piano-eletrico", "050-cordas-suaves"), r.presets)
    assertEquals(listOf(1, 3), r.changeBeats)
    assertEquals(0b101, r.changeMask())
    assertTrue(r.sevenths)
    val d = RitmoText.parse(withPart(drum))
    assertEquals(listOf<String?>(null, null, null), d.presets); assertEquals(emptyList<Int>(), d.changeBeats); assertFalse(d.sevenths)
    assertFalse(RitmoText.parse(withPart(drum, "setima = não")).sevenths)
    assertFalse(RitmoText.parse(withPart(drum, "setima = nao")).sevenths)
  }

  @Test fun theAccompanimentHeaderIsChecked() {
    fails(withPart(drum, "troca = 5"), "troca", "4 tempos")
    fails(withPart(drum, "troca = 0"), "troca")
    fails(withPart(drum, "troca = a,b"), "troca")
    fails(withPart(drum, "troca = 1,1"), "troca")
    fails(withPart(drum, "setima = talvez"), "setima")
    fails(withPart(drum, "BAIXO ="), "BAIXO")
    try { RitmoText.parse(withPart(drum, "PAD = nao-existe"), knownPresets = setOf("050-cordas-suaves")); fail() }
    catch (e: RitmoParseException) { assertTrue(e.message!!.contains("PAD")) }
    RitmoText.parse(withPart(drum, "PAD = 050-cordas-suaves"), knownPresets = setOf("050-cordas-suaves"))
  }

  @Test fun theChangeBeatsFitTheBar() {
    // A waltz bar of 12 steps at 4 steps a beat has 3 beats.
    val waltz = """
      nome = V
      categoria = Latino e Jazz
      bpm = 100
      compasso = 3/4
      passos = 12
      batida = 4
      kit = k
      troca = 3
      [A]
      BUM  X...x...x...
      [AA]
      BUM  X...x...x...
    """.trimIndent()
    assertEquals(listOf(3), RitmoText.parse(waltz).changeBeats)
    fails(waltz.replace("troca = 3", "troca = 4"), "3 tempos")
  }

  @Test fun formatWritesTheAccompanimentAndReadsBack() {
    val text = withPart(
      "$drum\nBAI  1...5.^.1...7.v-\nACO  ..x...x...x...X-\nPAD  w.......x...g...",
      "BAIXO = 011-baixo-redondo\nPAD = 050-cordas-suaves\ntroca = 1,3\nsetima = sim",
    )
    val r = RitmoText.parse(text)
    val out = RitmoText.format(r)
    assertTrue(out, out.contains("BAIXO = 011-baixo-redondo")); assertTrue(out.contains("troca = 1,3")); assertTrue(out.contains("setima = sim"))
    assertTrue(out.contains("BAI 1...5.^.1...7.v-")); assertTrue(out.contains("ACO ..x...x...x...X-")); assertTrue(out.contains("PAD w.......x...g..."))
    assertEquals(r, RitmoText.parse(out))
    assertFalse(out.contains("ACORDE"))
  }

  @Test fun formatWritesBarSeparatorsOnTonalLinesToo() {
    val r = RitmoText.parse(withPart("BUM  X...x...X...x...X...x...X...x...\nBAI  1...5...1...5...1...5...1...7..."))
    assertEquals(32, r.part(Parts.A)!!.length)
    val out = RitmoText.format(r)
    assertTrue(out, out.contains("BAI 1...5...1...5...|1...5...1...7..."))
    assertEquals(r, RitmoText.parse(out))
  }

  @Test fun theTonalSymbolHelpersRoundTrip() {
    for (layer in 0..2) for (c in TonalSymbols.ALLOWED[layer]) {
      val s = TonalSymbols.step(layer, c)!!
      assertEquals("layer $layer '$c'", c, TonalSymbols.symbol(layer, s))
    }
    assertEquals(null, TonalSymbols.step(1, 'w')); assertEquals(null, TonalSymbols.step(0, 'x'))
  }

  @Test fun theTapCycleWalksTheDocumentedSymbols() {
    fun walk(layer: Int): String {
      var s = TStep(); val sb = StringBuilder()
      repeat(TonalSymbols.CYCLE[layer].size) { s = TonalSymbols.next(layer, s); sb.append(TonalSymbols.symbol(layer, s)) }
      return sb.toString()
    }
    assertEquals("1357" + "8^-.", walk(0))
    assertEquals("xX-.", walk(1))
    assertEquals("wx-.", walk(2))
    assertEquals(TStep(), TonalSymbols.next(0, TStep(TStep.NOTE, 100, 4)))  // '4' is not in the cycle: back to a rest
  }
}
