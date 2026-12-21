package com.criapix.volt.drums

import java.io.File
import kotlinx.serialization.json.Json
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** One-time migration of a 1.2.0 session's pattern bank into user rhythms "Padrão NN" (arranger design 9). */
class MigrationTest {
  @get:Rule val tmp = TemporaryFolder()
  private val p = TestDrumParams.params
  private val json = Json
  private val kit = DrumKitCodec.encode(DrumKitFile(name = "A", category = "x", values = mapOf("kick.tune" to 5f)))

  private fun lib() = RitmoLibrary({ listOf("rock-pop/rock" to sampleRitmoText("Rock")) }, File(tmp.root, "ritmos/user"))
  private fun kits() = DrumKitLibrary({ listOf("01-a" to kit) }, File(tmp.root, "kits"))
  private fun session() = File(tmp.root, "drums-session.json")
  private fun state(o: FakeDrumOut, rl: RitmoLibrary = lib()) = DrumState(p, o, kits(), session(), ritmoLibrary = rl, percussion = Percussion.parse(SAMPLE_PERCUSSAO))

  /** What 1.2.0 wrote: 12 tracks per pattern (voices 0..11). */
  private fun old(pat: Pattern) = pat.copy(tracks = pat.tracks.take(12))
  private fun on(pat: Pattern, track: Int, step: Int) = pat.copy(tracks = pat.tracks.map { t ->
    if (t.voice == track) t.copy(steps = t.steps.mapIndexed { i, s -> if (i == step) s.copy(on = true) else s }) else t
  })

  private fun writeOld(bank: List<Pattern>, index: Int, bpm: Float = 111f) {
    val patterns = bank.joinToString(",") { json.encodeToString(Pattern.serializer(), it) }
    session().writeText("""{"kitId":"factory:01-a","kitDirty":false,"kit":$kit,"bank":[$patterns],"patternIndex":$index,"bpm":$bpm}""")
  }

  private val defaults = DefaultBank.patterns()

  @Test fun onlyEditedNonEmptyPatternsBecomeRhythms() {
    val edited1 = on(defaults[1], 0, 3)                       // a factory slot the user changed
    val mine = on(Pattern.empty().copy(length = 12, stepsPerBeat = 3, swing = 50, tracks = Pattern.empty().tracks.map { it.copy(length = 12) }), 1, 4)  // an empty slot the user wrote
    val bank = defaults.mapIndexed { i, pat -> when (i) { 1 -> edited1; 5 -> mine; else -> pat } }.map(::old)
    writeOld(bank, index = 5)
    val o = FakeDrumOut()
    val rl = lib()
    state(o, rl).restore()
    val users = rl.all().filter { it.isUser }
    assertEquals(listOf("Padrão 02", "Padrão 06"), users.map { it.name })
    val r = rl.read(users[1].id)
    assertEquals(12, r.barSteps); assertEquals(3, r.stepsPerBeat); assertEquals("4/4", r.meter)
    assertEquals(111f, r.bpm, 0f); assertEquals("factory:01-a", r.kitId)
    assertEquals(List(6) { null }, r.perc)
    assertEquals(listOf(Parts.A), (0 until Parts.COUNT).filter { r.parts[it] != null })
    assertTrue(r.part(Parts.A)!!.tracks[1].steps[4].on)
    assertEquals(16, r.part(Parts.A)!!.tracks.size)
    val r2 = rl.read(users[0].id)
    assertEquals(16, r2.barSteps); assertEquals("4/4", r2.meter); assertTrue(r2.part(Parts.A)!!.tracks[0].steps[3].on)
  }

  @Test fun theSelectedMigratedPatternLoadsAndTheKitAndBpmStand() {
    writeOld(defaults.mapIndexed { i, pat -> if (i == 1) on(pat, 0, 3) else pat }.map(::old), index = 1)
    val o = FakeDrumOut()
    val s = state(o)
    s.restore()
    assertEquals("Padrão 02", s.ritmo.value!!.name); assertEquals("Padrão 02", s.ritmoRef.value!!.name)
    assertEquals(111f, s.bpm.value, 0f)
    assertEquals(5f, s.real(p["kick.tune"]!!.id), 1e-3f)
    assertEquals(1, o.kits.size)
    assertEquals(111f, o.bpms.last(), 0f)
  }

  @Test fun anUntouchedBankMigratesNothingAndLoadsRock() {
    writeOld(defaults.map(::old), index = 2)
    val rl = lib()
    val s = state(FakeDrumOut(), rl)
    s.restore()
    assertTrue(rl.all().none { it.isUser })
    assertEquals("Rock", s.ritmo.value!!.name)
    assertEquals(111f, s.bpm.value, 0f)
  }

  @Test fun itRunsOnceTheSessionIsMarked() {
    writeOld(defaults.mapIndexed { i, pat -> if (i == 1) on(pat, 0, 3) else pat }.map(::old), index = 1)
    val rl = lib()
    state(FakeDrumOut(), rl).restore()
    assertEquals(1, rl.all().count { it.isUser })
    // the session was rewritten in the new format right away: no bank, migrated
    val text = session().readText()
    assertTrue(text.contains("\"migrated\":true")); assertFalse(text.contains("\"bank\":[{"))
    state(FakeDrumOut(), rl).restore()
    state(FakeDrumOut(), rl).restore()
    assertEquals(1, rl.all().count { it.isUser })
  }

  @Test fun aNewSessionWithoutABankNeverMigrates() {
    val o = FakeDrumOut()
    val rl = lib()
    val a = state(o, rl); a.restore(); a.persist()
    state(FakeDrumOut(), rl).restore()
    assertTrue(rl.all().none { it.isUser })
  }
}
