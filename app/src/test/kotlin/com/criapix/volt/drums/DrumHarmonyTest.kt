package com.criapix.volt.drums

import java.io.File
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** The HARMONIA grid's editing API of [DrumState] (harmony, setTonalStep, cycleTonalStep, setTonalLength, clearTonal) and the session round trip. */
class DrumHarmonyTest {
  @get:Rule val tmp = TemporaryFolder()
  private val p = TestDrumParams.params
  private val out = FakeDrumOut()

  private fun kitText(name: String) = DrumKitCodec.encode(DrumKitFile(name = name, category = "Eletrônica", values = emptyMap()))
  private fun session() = File(tmp.root, "drums-session.json")
  private val rks = arrayOf("rock-pop/rock" to sampleRitmoText("Rock"), "brasil/samba" to sampleRitmoText("Samba", kit = "02-b", p1 = "pandeiro"))

  private fun state(o: FakeDrumOut = out, rl: RitmoLibrary = RitmoLibrary({ rks.toList() }, File(tmp.root, "ritmos/user"))) =
    DrumState(
      p, o, DrumKitLibrary({ listOf("01-a" to kitText("A"), "02-b" to kitText("B")) }, File(tmp.root, "kits")), session(),
      ritmoLibrary = rl, percussion = Percussion.parse(SAMPLE_PERCUSSAO),
    )

  private fun loaded(o: FakeDrumOut = out) = state(o).also { it.restore(); o.styles.clear() }

  /** The tonal ints of part [part] in a style posted to the engine: 3 tracks of 193 ints, or null when t = 0. */
  private fun tonalInts(style: IntArray, part: Int): IntArray? {
    var i = 6
    for (q in 0 until Parts.COUNT) {
      i += 1 + style[i]
      val t = style[i++]
      if (q == part) return if (t == 0) null else style.copyOfRange(i, i + t)
      i += t
    }
    return null
  }

  @Test fun everyLayerShowsATrackAsLongAsThePart() {
    val s = loaded()
    val h = s.harmony.value
    assertEquals(listOf(16, 16, 16), h.layers.map { it.length })
    assertTrue(h.isEmpty())
    s.setEditPart(Parts.FILL_AB)
    assertEquals(16, s.harmony.value.bass.length)
  }

  @Test fun theFirstEditOfAFactoryRhythmCopiesItAndKeepsTheFactoryOne() {
    val rl = RitmoLibrary({ rks.toList() }, File(tmp.root, "ritmos/user"))
    val s = state(rl = rl)
    s.restore()
    assertFalse(s.ritmoRef.value!!.isUser)
    s.setTonalStep(Layers0.BASS, 0, TStep(TStep.NOTE, 100, 1))
    assertTrue(s.ritmoRef.value!!.isUser)
    assertEquals("Rock (meu)", s.ritmo.value!!.name)
    assertTrue(rl.read("factory:rock-pop/rock").harmony.all { it == null })
    s.setTonalStep(Layers0.BASS, 4, TStep(TStep.NOTE, 100, 5))
    assertEquals("a second edit does not copy again", 1, rl.all().count { it.isUser })
  }

  @Test fun anEditChangesTheShownHarmonyAndPostsTheStyle() {
    val s = loaded()
    s.setTonalStep(Layers0.BASS, 0, TStep(TStep.NOTE, 100, 1))
    s.setTonalStep(Layers0.PAD, 2, TStep(TStep.HOLD))
    val h = s.harmony.value
    assertEquals(TStep(TStep.NOTE, 100, 1), h.bass.steps[0])
    assertEquals(16, h.bass.length)
    assertEquals(TStep.HOLD, h.pad.steps[2].kind)
    assertTrue(h.chord.isEmpty())
    assertEquals(s.ritmo.value!!.harmony[Parts.A], Harmony(h.bass, TonalTrack(), h.pad))  // the untouched layer stays stored as empty
    val ints = tonalInts(out.styles.last().first, Parts.A)!!
    assertEquals(3 * 193, ints.size)
    assertEquals(16, ints[0]); assertEquals(1, ints[1]); assertEquals(100, ints[2]); assertEquals(1, ints[3])
    assertEquals(0, ints[193])         // chord: length 0
    assertEquals(16, ints[2 * 193])    // pad
    assertNull(tonalInts(out.styles.last().first, Parts.B))
  }

  @Test fun theValuesAreClamped() {
    val s = loaded()
    s.setTonalStep(0, 3, TStep(kind = 99, velocity = 999, degree = 77))
    s.setTonalStep(0, 64, TStep(TStep.NOTE)); s.setTonalStep(0, -1, TStep(TStep.NOTE)); s.setTonalStep(3, 0, TStep(TStep.NOTE))
    val st = s.harmony.value.bass.steps[3]
    assertEquals(TStep.APPROACH_DOWN, st.kind); assertEquals(127, st.velocity); assertEquals(9, st.degree)
    assertEquals(1, s.ritmo.value!!.harmony[Parts.A]!!.bass.steps.count { it.kind != TStep.REST })
  }

  @Test fun cyclingWalksTheSymbolsOfTheLayer() {
    val s = loaded()
    fun sym(layer: Int, step: Int) = TonalSymbols.symbol(layer, s.harmony.value.layer(layer).steps[step])
    val bass = StringBuilder(); repeat(8) { s.cycleTonalStep(0, 2); bass.append(sym(0, 2)) }
    assertEquals("1357" + "8^-.", bass.toString())
    val chord = StringBuilder(); repeat(4) { s.cycleTonalStep(1, 5); chord.append(sym(1, 5)) }
    assertEquals("xX-.", chord.toString())
    val pad = StringBuilder(); repeat(4) { s.cycleTonalStep(2, 0); pad.append(sym(2, 0)) }
    assertEquals("wx-.", pad.toString())
    s.cycleTonalStep(5, 0); s.cycleTonalStep(0, 99)  // out of range: ignored
  }

  @Test fun aNoOpEditDoesNotCopyTheFactoryRhythmOrPostTheStyle() {
    val s = loaded()
    s.setTonalStep(0, 0, TStep())
    s.clearTonal(1)
    assertFalse(s.ritmoRef.value!!.isUser)
    assertTrue(out.styles.isEmpty())
  }

  @Test fun theTrackLengthIsEditable() {
    val s = loaded()
    s.setTonalStep(0, 0, TStep(TStep.NOTE, 100, 1))
    s.setTonalLength(0, 8)
    assertEquals(8, s.harmony.value.bass.length)
    assertEquals(8, tonalInts(out.styles.last().first, Parts.A)!![0])
    s.setTonalLength(0, 0); assertEquals(1, s.harmony.value.bass.length)
    s.setTonalLength(0, 500); assertEquals(64, s.harmony.value.bass.length)
    // a layer with no track yet: setting its length starts one of that length
    s.setTonalLength(1, 4)
    assertEquals(4, s.harmony.value.chord.length)
  }

  @Test fun clearTonalSilencesTheLayerOnlyInTheEditPart() {
    val s = loaded()
    s.setTonalStep(0, 0, TStep(TStep.NOTE, 100, 1))
    s.setEditPart(Parts.B)
    s.setTonalStep(0, 1, TStep(TStep.NOTE, 100, 3))
    s.clearTonal(0)
    assertTrue(s.harmony.value.bass.isEmpty())
    assertEquals(16, s.harmony.value.bass.length)  // shown at the part's length again
    assertNull(s.ritmo.value!!.harmony[Parts.B])
    s.setEditPart(Parts.A)
    assertEquals(TStep.NOTE, s.harmony.value.bass.steps[0].kind)
  }

  @Test fun eachPartHasItsOwnHarmony() {
    val s = loaded()
    s.setTonalStep(1, 0, TStep(TStep.NOTE, 100, 0))
    s.setEditPart(Parts.FINAL)
    assertTrue(s.harmony.value.isEmpty())
    s.setTonalStep(0, 0, TStep(TStep.NOTE, 100, 1))
    s.setEditPart(Parts.A)
    assertTrue(s.harmony.value.bass.isEmpty())
    assertEquals(TStep.NOTE, s.harmony.value.chord.steps[0].kind)
  }

  @Test fun editsWaitForAFreeEngineQueueAndKeepTheBarEndRule() {
    val s = loaded()
    out.full = true
    s.setTonalStep(0, 0, TStep(TStep.NOTE, 100, 1))
    assertTrue(out.styles.isEmpty())
    out.full = false
    s.poll()
    assertEquals(1, out.styles.size)
    assertTrue(tonalInts(out.styles.last().first, Parts.A) != null)
  }

  @Test fun theHarmonyAndTheAccompanimentFieldsSurviveTheSession() {
    val rl = RitmoLibrary({ rks.toList() }, File(tmp.root, "ritmos/user"))
    val text = sampleRitmoText("Com harmonia").lines().toMutableList().also { l ->
      val at = l.indexOf("[A]")
      l.add(at + 1, "BAI  1...5...1...7...")
      l.add(at, "troca = 1,3"); l.add(at, "setima = sim"); l.add(at, "BAIXO = 011-baixo-redondo"); l.add(at, "PAD = 050-cordas-suaves")
    }.joinToString("\n")
    val full = RitmoText.parse(text)
    assertEquals(listOf("011-baixo-redondo", null, "050-cordas-suaves"), full.presets)
    // a user rhythm file (JSON) keeps the new fields
    val ref = rl.create(full)
    assertEquals(full.copy(name = ref.name), rl.read(ref.id))
    // and so does the session
    val a = state(rl = rl)
    a.restore(); a.selectRitmo(ref.id)
    a.setTonalStep(2, 0, TStep(TStep.HOLD))
    a.persist()
    val b = state(FakeDrumOut(), rl)
    b.restore()
    assertEquals(a.ritmo.value, b.ritmo.value)
    assertEquals(listOf(1, 3), b.ritmo.value!!.changeBeats)
    assertTrue(b.ritmo.value!!.sevenths)
    assertEquals(a.harmony.value, b.harmony.value)
    assertEquals(TStep.HOLD, b.harmony.value.pad.steps[0].kind)
  }

  @Test fun aSessionWithoutTheNewFieldsLoadsWithEmptyHarmony() {
    val a = loaded()
    a.persist()
    val text = session().readText()
    assertFalse("a rhythm with no tonal data writes none", text.contains("\"harmony\""))
    val b = state(FakeDrumOut())
    b.restore()
    val r = b.ritmo.value!!
    assertEquals(List<Harmony?>(Parts.COUNT) { null }, r.harmony)
    assertEquals(List<String?>(3) { null }, r.presets)
    assertEquals(emptyList<Int>(), r.changeBeats); assertFalse(r.sevenths)
  }

  @Test fun aSessionFromBeforeTheAccompanimentTakesTheFactoryHarmony() {
    val a = loaded(); a.persist()  // the 1.3.0 session: Rock without tonal data
    val withHarmony = rks.map { (id, t) ->
      id to if (id != "rock-pop/rock") t else t.lines().toMutableList().also { l ->
        val at = l.indexOf("[A]"); l.add(at + 1, "BAI  1...5...1...5..."); l.add(at, "BAIXO = 011-baixo-redondo")
      }.joinToString("\n")
    }
    val b = state(FakeDrumOut(), RitmoLibrary({ withHarmony }, File(tmp.root, "ritmos/user")))
    b.restore()
    assertEquals(TStep.NOTE, b.ritmo.value!!.harmonyOf(Parts.A)!!.bass.steps[0].kind)
    assertEquals("011-baixo-redondo", b.ritmo.value!!.presets[0])
  }

  @Test fun aSessionWithShortTonalListsIsPadded() {
    val a = loaded()
    a.setTonalStep(0, 0, TStep(TStep.NOTE, 100, 1))
    a.persist()
    // a writer that kept the harmony list shorter than eight parts and wrote no presets
    val root = Json.parseToJsonElement(session().readText()).jsonObject
    val ritmo = root.getValue("ritmo").jsonObject
    val cut = ritmo.toMutableMap().also { it["harmony"] = JsonArray(ritmo.getValue("harmony").jsonArray.take(2)); it.remove("presets") }
    session().writeText(JsonObject(root.toMutableMap().also { it["ritmo"] = JsonObject(cut) }).toString())
    val b = state(FakeDrumOut())
    b.restore()
    assertEquals(3, b.ritmo.value!!.presets.size)
    assertEquals(Parts.COUNT, b.ritmo.value!!.harmony.size)
    assertEquals(TStep.NOTE, b.harmony.value.bass.steps[0].kind)
  }

  @Test fun restoringASessionNotifiesTheAccompanimentWithChosenFalse() {
    val a = loaded(); a.persist()
    val calls = ArrayList<Boolean>()
    val b = state(FakeDrumOut())
    b.onRitmoLoaded = { _, chosen -> calls += chosen }
    b.restore()
    assertEquals(listOf(false), calls)
    val c = state(FakeDrumOut()); session().delete()
    c.onRitmoLoaded = { _, chosen -> calls += chosen }
    c.restore()
    assertEquals(listOf(false, true), calls)
    c.selectRitmo("factory:brasil/samba")
    assertEquals(listOf(false, true, true), calls)
  }
}

/** Layer indices, to keep the test readable ([com.criapix.volt.accomp.Layers] has the same numbers). */
private object Layers0 { const val BASS = 0; const val CHORD = 1; const val PAD = 2 }
