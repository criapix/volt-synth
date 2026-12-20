package com.criapix.volt.drums

import java.io.File
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class DrumStateTest {
  @get:Rule val tmp = TemporaryFolder()
  private val p = TestDrumParams.params
  private val out = FakeDrumOut()

  private fun kitText(name: String, vararg v: Pair<String, Float>) =
    DrumKitCodec.encode(DrumKitFile(name = name, category = "EletrÃ´nica", values = v.toMap()))

  private fun library(vararg kits: Pair<String, String>) = DrumKitLibrary({ kits.toList() }, File(tmp.root, "kits"))
  private fun session() = File(tmp.root, "drums-session.json")
  private fun state(lib: DrumKitLibrary = library(), o: FakeDrumOut = out) = DrumState(p, o, lib, session())

  private fun lastPattern(o: FakeDrumOut = out) = o.patterns.last()
  private fun stepOn(ints: IntArray, track: Int, step: Int) = ints[5 + track * 518 + 6 + step * 8] == 1

  @Test fun startsWithTheDefaultsAndTheDefaultBank() {
    val s = state()
    val id = p["kick.level"]!!.id
    assertEquals(p["kick.level"]!!.toNorm(0.8f), s.norm(id), 1e-6f)
    assertEquals(16, s.bank.value.size)
    assertEquals(0, s.patternIndex.value)
    assertEquals(DefaultBank.patterns()[0], s.pattern.value)
    assertFalse(s.playing.value); assertFalse(s.rec.value); assertFalse(s.kitDirty.value)
  }

  @Test fun setSendsToTheEngineSnapsAndMarksTheKitEdited() {
    val s = state()
    val tune = p["kick.tune"]!!
    s.set(tune.id, 0.75f)
    assertEquals(tune.id to 0.75f, out.params.last())
    assertEquals(12f, s.real(tune.id), 1e-3f)
    assertTrue(s.kitDirty.value)
    val model = p["kick.model"]!!
    s.set(model.id, 0.3f)  // 0..14 step: 4.2 -> 4 -> 4/14
    assertEquals(4f / 14f, out.params.last().second, 1e-6f)
    out.params.clear()
    s.set(-1, 0.5f); s.set(9999, 0.5f)
    assertTrue(out.params.isEmpty())
  }

  @Test fun selectKitLoadsItAllAtOnceIntoEngineAndScreen() {
    val s = state(library("01-a" to kitText("A", "kick.tune" to 5f)))
    assertTrue(s.selectKit("factory:01-a"))
    assertEquals(1, out.kits.size)
    val tune = p["kick.tune"]!!
    assertEquals(5f, tune.toReal(out.kits[0][tune.id]), 1e-3f)
    assertEquals(5f, s.real(tune.id), 1e-3f)
    assertEquals("A", s.kit.value!!.name)
    assertFalse(s.kitDirty.value)
    s.set(tune.id, 0f)
    assertTrue(s.kitDirty.value)
    assertFalse(s.selectKit("factory:missing"))
    assertEquals("A", s.kit.value!!.name)
  }

  @Test fun saveKitAsCreatesAUserKitWithTheCurrentValues() {
    val lib = library()
    val s = state(lib)
    val tune = p["snare.tune"]!!
    s.set(tune.id, 1f)
    val ref = s.saveKitAs("Meu kit")
    assertTrue(ref.isUser)
    assertEquals(ref, s.kit.value)
    assertFalse(s.kitDirty.value)
    assertEquals(24f, lib.read(ref.id).values["snare.tune"]!!, 1e-3f)
    s.set(tune.id, 0f)
    assertTrue(s.saveKit())
    assertEquals(-24f, lib.read(ref.id).values["snare.tune"]!!, 1e-3f)
  }

  @Test fun everyPatternEditCallsTheEngineWithTheWholePatternNow() {
    val s = state()
    out.patterns.clear()
    s.toggleStep(0, 3)
    assertEquals(1, out.patterns.size)
    assertFalse(lastPattern().second)
    assertTrue(stepOn(lastPattern().first, 0, 3))
    assertArrayEquals(s.pattern.value.toInts(), lastPattern().first)
    s.toggleStep(0, 3)
    assertFalse(stepOn(lastPattern().first, 0, 3))
    s.setStepOn(2, 5, true); s.setStepOn(2, 5, true)  // the second one changes nothing: not sent again
    assertEquals(3, out.patterns.size)
    s.setStep(2, 5, Step(on = true, velocity = 300, ratchet = 3, micro = -10))
    assertEquals(Step(on = true, velocity = 127, ratchet = 3, micro = -10), s.pattern.value.tracks[2].steps[5])
    s.setTrackLength(2, 12); assertEquals(12, s.pattern.value.tracks[2].length)
    s.setMute(2, true); assertTrue(s.pattern.value.tracks[2].mute)
    s.setSolo(3, true); assertTrue(s.pattern.value.tracks[3].solo)
    s.setSwing(62); assertEquals(62, s.pattern.value.swing)
    s.setStepsPerBeat(3); assertEquals(3, s.pattern.value.stepsPerBeat)
    assertTrue(out.patterns.all { !it.second })
    assertEquals(s.pattern.value, s.bank.value[0])
  }

  @Test fun patternLengthDragsTheTracksThatFollowedTheBar() {
    val s = state()
    s.setTrackLength(1, 12)
    s.setPatternLength(8)
    assertEquals(8, s.pattern.value.length)
    assertEquals(8, s.pattern.value.tracks[0].length)
    assertEquals(12, s.pattern.value.tracks[1].length)
  }

  @Test fun clearPatternTurnsEverythingOffButKeepsTheSettings() {
    val s = state()
    s.setSwing(60)
    s.setMute(0, true)
    s.clearPattern()
    assertTrue(s.pattern.value.tracks.none { t -> t.steps.any { it.on } })
    assertEquals(60, s.pattern.value.swing)
    assertTrue(s.pattern.value.tracks[0].mute)
  }

  @Test fun switchingPatternsUsesTheBarEndAndEditsGoToTheNewSlot() {
    val s = state()
    out.patterns.clear()
    s.selectPattern(4)
    assertEquals(4, s.patternIndex.value)
    assertTrue(lastPattern().second)
    assertArrayEquals(DefaultBank.patterns()[4].toInts(), lastPattern().first)
    s.toggleStep(0, 0)
    assertFalse(lastPattern().second)
    assertTrue(s.bank.value[4].tracks[0].steps[0].on)
    assertEquals(DefaultBank.patterns()[0], s.bank.value[0])
    s.selectPattern(99); assertEquals(15, s.patternIndex.value)
    s.selectPattern(-3); assertEquals(0, s.patternIndex.value)
  }

  @Test fun transportCallsTheEngine() {
    val s = state()
    s.setBpm(500f); assertEquals(240f, s.bpm.value, 0f); assertEquals(240f, out.bpms.last(), 0f)
    s.setBpm(10f); assertEquals(40f, s.bpm.value, 0f)
    s.setBpm(120f); assertEquals(120f, out.bpms.last(), 0f)
    s.setPlaying(true); assertTrue(s.playing.value); assertEquals(listOf(true), out.plays)
    s.setPlaying(false); assertFalse(s.playing.value)
    s.setRec(true); assertTrue(s.rec.value)
    s.selectTrack(5); assertEquals(5, s.selectedTrack.value); assertEquals(5, out.scopeTrack)
    s.selectTrack(40); assertEquals(15, out.scopeTrack)
  }

  @Test fun padFiresTheVoiceAndDoesNotRecordWithoutRec() {
    val s = state()
    out.patterns.clear()
    s.pad(2, 0.5f)
    assertEquals(listOf(2 to 0.5f), out.triggers)
    s.setPlaying(true); s.pad(2, 0.5f)
    assertTrue(out.patterns.isEmpty())
    s.setRec(true); s.setPlaying(false); s.pad(2, 0.5f)
    assertTrue(out.patterns.isEmpty())
  }

  private fun engineAt(step: Int, phase: Int, o: FakeDrumOut = out) {
    o.engine[0] = 1; o.engine[1] = step; o.engine[2] = phase
  }

  @Test fun recWritesTheNearestStepWithTheTouchVelocity() {
    val s = state()
    s.clearPattern()
    s.setPlaying(true); s.setRec(true)
    engineAt(5, 200); s.poll()
    s.pad(2, 0.5f)
    val st = s.pattern.value.tracks[2].steps
    assertTrue(st[5].on); assertEquals(64, st[5].velocity)  // 0.5 * 127 = 63.5 -> 64
    assertEquals(1, st.count { it.on })
    engineAt(15, 700); s.poll()
    s.pad(2, 1f)
    assertTrue(s.pattern.value.tracks[2].steps[0].on)  // wraps at 16
    assertEquals(127, s.pattern.value.tracks[2].steps[0].velocity)
    s.pad(3, 0f)  // velocity 0 still writes a step, at the minimum
    assertEquals(1, s.pattern.value.tracks[3].steps[0].velocity)
    assertTrue(stepOn(lastPattern().first, 2, 0))
    assertEquals(3, out.triggers.size)
  }

  @Test fun recUsesTheTrackLengthForTheWrap() {
    val s = state()
    s.clearPattern()
    s.setTrackLength(4, 12)
    s.setPlaying(true); s.setRec(true)
    engineAt(11, 600); s.poll()
    s.pad(4, 0.8f)
    assertTrue(s.pattern.value.tracks[4].steps[0].on)
  }

  @Test fun recDoesNothingWhileTheEngineIsStoppedEvenIfPlayingWasRequested() {
    val s = state()
    s.clearPattern()
    s.setPlaying(true); s.setRec(true)
    out.engine[0] = 0; out.engine[1] = -1; s.poll()
    s.pad(2, 0.5f)
    assertTrue(s.pattern.value.tracks[2].steps.none { it.on })
  }

  @Test fun drumHitOnlyFires() {
    val s = state()
    s.setRec(true); s.setPlaying(true)
    out.patterns.clear()
    s.drumHit(1, 0.8f); s.drumHit(99, 1f)
    assertEquals(listOf(1 to 0.8f), out.triggers)
    assertTrue(out.patterns.isEmpty())
  }

  @Test fun pollPublishesTheEngineState() {
    val s = state()
    out.engine[0] = 1; out.engine[1] = 7; out.engine[2] = 250; out.engine[3] = 1200
    for (t in 0 until 16) { out.engine[4 + t] = t; out.engine[20 + t] = 100 + t; out.engine[36 + t] = t * 50 }
    out.engine[52] = Parts.FILL_AB; out.engine[53] = Parts.B; out.engine[54] = 1; out.engine[55] = Parts.A
    out.engine[56] = 3; out.engine[57] = Parts.B; out.engine[58] = 42
    val v = s.poll()
    assertTrue(v.playing); assertEquals(7, v.globalStep); assertEquals(0.25f, v.phase, 1e-6f)
    assertEquals(3, v.steps[3]); assertEquals(15, v.steps[15]); assertEquals(111, v.hits[11]); assertEquals(115, v.hits[15])
    assertEquals(0.5f, v.levels[10], 1e-6f); assertEquals(0.75f, v.levels[15], 1e-6f)
    assertEquals(Parts.FILL_AB, v.part); assertEquals(Parts.B, v.pending); assertEquals(1, v.bar); assertEquals(Parts.A, v.variation)
    assertTrue(v.introArmed); assertTrue(v.syncArmed); assertEquals(Parts.B, v.fillTarget); assertEquals(42, v.serial)
    assertEquals(v, s.view.value.let { it })
  }

  @Test fun aFullQueueIsRetriedByTheNextPoll() {
    val s = state(library("01-a" to kitText("A", "kick.tune" to 5f)))
    out.full = true
    s.selectKit("factory:01-a")
    s.selectPattern(1)
    assertTrue(out.kits.isEmpty()); assertTrue(out.patterns.isEmpty())
    s.poll()
    assertTrue(out.kits.isEmpty())  // still full
    out.full = false
    s.poll()
    assertEquals(1, out.kits.size)
    assertEquals(1, out.patterns.size)
    assertTrue("a queued bar-end switch stays one", out.patterns[0].second)
    assertArrayEquals(DefaultBank.patterns()[1].toInts(), out.patterns[0].first)
    s.poll()
    assertEquals(1, out.kits.size); assertEquals(1, out.patterns.size)
  }

  @Test fun theRetryCarriesTheLatestValuesNotTheStaleOnes() {
    val s = state(library("01-a" to kitText("A")))
    out.full = true
    s.selectKit("factory:01-a")
    val tune = p["kick.tune"]!!
    s.set(tune.id, 1f)
    out.full = false
    s.poll()
    assertEquals(1f, out.kits.single()[tune.id], 0f)
  }

  @Test fun sessionIsSavedAndRestored() {
    val lib = library("01-a" to kitText("A", "kick.tune" to 5f))
    val a = state(lib)
    a.selectKit("factory:01-a")
    a.set(p["snare.decay"]!!.id, 0.9f)
    a.selectPattern(5)
    a.toggleStep(3, 7)
    a.setBpm(133f)
    a.persist()
    assertTrue(session().exists())

    val o2 = FakeDrumOut()
    val b = state(lib, o2)
    b.restore()
    assertEquals(a.bank.value, b.bank.value)
    assertEquals(5, b.patternIndex.value)
    assertEquals(133f, b.bpm.value, 0f)
    assertEquals("A", b.kit.value!!.name)
    assertTrue(b.kitDirty.value)
    for (i in p.all.indices) assertEquals(p.all[i].name, a.norm(i), b.norm(i), 2e-4f)
    assertEquals(1, o2.kits.size)
    assertEquals(133f, o2.bpms.last(), 0f)
    assertArrayEquals(b.pattern.value.toInts(), o2.patterns.last().first)
    assertFalse(o2.patterns.last().second)
  }

  @Test fun withoutASessionTheFirstFactoryKitAndTheDefaultBankLoad() {
    val s = state(library("01-a" to kitText("A", "kick.tune" to 5f), "02-b" to kitText("B")))
    s.restore()
    assertEquals("A", s.kit.value!!.name)
    assertEquals(DefaultBank.patterns(), s.bank.value)
    assertEquals(1, out.kits.size)
    assertEquals(1, out.patterns.size)
    assertEquals(100f, out.bpms.last(), 0f)
  }

  @Test fun withoutASessionOrKitsTheDefaultsStillReachTheEngine() {
    val s = state()
    s.restore()
    assertNull(s.kit.value)
    assertEquals(1, out.patterns.size)
    assertTrue(out.kits.isEmpty())
  }

  @Test fun aBrokenSessionFileFallsBackToTheDefaults() {
    session().writeText("{ not json")
    val s = state(library("01-a" to kitText("A")))
    s.restore()
    assertEquals("A", s.kit.value!!.name)
    assertEquals(DefaultBank.patterns(), s.bank.value)
  }

  @Test fun editsAfterSelectingWhilePlayingUpdateTheQueuedSwitchUntilTheEngineSwitches() {
    val s = state()
    s.setPlaying(true)
    out.engine[0] = 1; out.engine[1] = 5; s.poll()
    s.selectPattern(3)
    assertTrue(lastPattern().second)
    s.toggleStep(0, 1)
    assertTrue("an edit of the queued pattern must stay a bar-end send", lastPattern().second)
    out.engine[1] = 9; s.poll()  // still the old pattern's bar
    s.toggleStep(0, 2)
    assertTrue(lastPattern().second)
    out.engine[1] = 0; s.poll()  // the engine restarted its count: it switched
    s.toggleStep(0, 3)
    assertFalse(lastPattern().second)
  }

  @Test fun stoppingClearsAQueuedSwitch() {
    val s = state()
    s.setPlaying(true)
    out.engine[0] = 1; out.engine[1] = 5; s.poll()
    s.selectPattern(2)
    s.setPlaying(false)
    s.toggleStep(0, 1)
    assertFalse(lastPattern().second)
  }

  @Test fun recMovesTheViewForwardByTheTimeSinceThePoll() {
    var now = 0L
    val s = DrumState(p, out, library(), session(), clock = { now })
    s.setBpm(120f)  // 16th = 125 ms
    s.setPlaying(true); s.setRec(true)
    out.engine[0] = 1; out.engine[1] = 4; out.engine[2] = 300  // step 4, 30 % in
    s.poll()
    now += 40_000_000L  // 40 ms later: 0.3 + 0.32 = 0.62 of the step -> nearest is step 5
    s.pad(2, 0.5f)
    assertTrue(stepOn(lastPattern().first, 2, 5))
    assertFalse(stepOn(lastPattern().first, 2, 4))
  }
}
