package com.criapix.volt.drums

import java.io.File
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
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
    DrumKitCodec.encode(DrumKitFile(name = name, category = "Eletrônica", values = v.toMap()))

  private fun library(vararg kits: Pair<String, String>) = DrumKitLibrary({ kits.toList() }, File(tmp.root, "kits"))
  private fun ritmos(vararg r: Pair<String, String>) = RitmoLibrary({ r.toList() }, File(tmp.root, "ritmos/user"))
  private fun session() = File(tmp.root, "drums-session.json")
  private val kits = arrayOf("01-a" to kitText("A", "kick.tune" to 5f), "02-b" to kitText("B", "kick.tune" to -5f))
  private val rks = arrayOf("rock-pop/rock" to sampleRitmoText("Rock"), "brasil/samba" to sampleRitmoText("Samba", kit = "02-b", p1 = "pandeiro", bpm = 100))

  private fun state(o: FakeDrumOut = out, lib: DrumKitLibrary = library(*kits), rl: RitmoLibrary = ritmos(*rks)) =
    DrumState(p, o, lib, session(), ritmoLibrary = rl, percussion = Percussion.parse(SAMPLE_PERCUSSAO))

  private fun loaded(o: FakeDrumOut = out): DrumState = state(o).also { it.restore(); o.styles.clear(); o.commands.clear() }
  private fun lastStyle(o: FakeDrumOut = out) = o.styles.last()
  private fun serialOf(ints: IntArray) = ints[3]
  private fun engine(playing: Boolean, step: Int = 0, phase: Int = 0, part: Int = Parts.A, serial: Int = 0, o: FakeDrumOut = out) {
    o.engine[0] = if (playing) 1 else 0; o.engine[1] = step; o.engine[2] = phase; o.engine[52] = part; o.engine[58] = serial
  }

  // ---- kit ----

  @Test fun setSendsToTheEngineSnapsAndMarksTheKitEdited() {
    val s = state()
    val tune = p["kick.tune"]!!
    s.set(tune.id, 0.75f)
    assertEquals(tune.id to 0.75f, out.params.last())
    assertEquals(12f, s.real(tune.id), 1e-3f)
    assertTrue(s.kitDirty.value)
    s.set(-1, 0.5f); s.set(9999, 0.5f)
    assertEquals(1, out.params.size)
  }

  @Test fun saveKitAsCreatesAUserKitWithTheCurrentValues() {
    val lib = library()
    val s = state(lib = lib)
    s.set(p["snare.tune"]!!.id, 1f)
    val ref = s.saveKitAs("Meu kit")
    assertTrue(ref.isUser)
    assertEquals(24f, lib.read(ref.id).values["snare.tune"]!!, 1e-3f)
  }

  // ---- startup ----

  @Test fun withoutASessionRockLoadsWithItsKitAndPercussion() {
    val s = state()
    s.restore()
    assertEquals("factory:rock-pop/rock", s.ritmoRef.value!!.id)
    assertEquals("factory:01-a", s.kit.value!!.id)
    assertEquals(90f, s.bpm.value, 0f)
    val surdo = p["perc1.level"]!!
    assertEquals(0.9f, s.real(surdo.id), 1e-3f)  // P1 = surdo
    assertEquals(1, out.kits.size)               // the kit and the percussion go in one load
    assertEquals(0.9f, surdo.toReal(out.kits[0][surdo.id]), 1e-3f)
    assertEquals(5f, s.real(p["kick.tune"]!!.id), 1e-3f)
    assertEquals(1, out.styles.size); assertFalse(out.styles[0].second)
    assertEquals(90f, out.bpms.last(), 0f)
    assertEquals(Parts.A, s.editPart.value)
  }

  @Test fun withoutRockTheFirstFactoryRhythmLoads() {
    val s = state(rl = ritmos("brasil/samba" to sampleRitmoText("Samba")))
    s.restore()
    assertEquals("Samba", s.ritmo.value!!.name)
  }

  @Test fun withoutAnyRhythmAScratchOneKeepsTheGridWorking() {
    val s = state(rl = ritmos())
    s.restore()
    assertNull(s.ritmoRef.value)
    assertTrue(s.ritmo.value!!.has(Parts.A))
    s.toggleStep(0, 3)
    assertEquals(2, out.styles.size)
  }

  // ---- edits ----

  @Test fun theGridEditsTheEditPartAndPostsTheStyleNow() {
    val s = loaded()
    s.setEditPart(Parts.B)
    s.toggleStep(0, 3)
    assertEquals(1, out.styles.size)
    val (ints, atBar) = lastStyle()
    assertFalse(atBar)
    assertArrayEquals(s.ritmo.value!!.toStyleInts(serialOf(ints)), ints)
    assertTrue(s.ritmo.value!!.part(Parts.B)!!.tracks[0].steps[3].on)
    assertFalse("part A untouched", s.ritmo.value!!.part(Parts.A)!!.tracks[0].steps[3].on)
    s.setStepOn(2, 5, true); s.setStepOn(2, 5, true)
    assertEquals(2, out.styles.size)
    s.setStep(2, 6, Step(on = true, velocity = 300, ratchet = 3, micro = -10, artic = 2))
    assertEquals(Step(on = true, velocity = 127, ratchet = 3, micro = -10, artic = 2), s.pattern.value.tracks[2].steps[6])
    s.setTrackLength(2, 12); assertEquals(12, s.pattern.value.tracks[2].length)
    s.setMute(2, true); s.setSolo(3, true)
    assertTrue(s.pattern.value.tracks[2].mute); assertTrue(s.pattern.value.tracks[3].solo)
    assertTrue(out.styles.all { !it.second })
  }

  @Test fun theSerialGrowsWithEveryPost() {
    val s = loaded()
    s.toggleStep(0, 1); s.toggleStep(0, 2)
    assertTrue(serialOf(out.styles[1].first) > serialOf(out.styles[0].first))
  }

  @Test fun editingAnEmptyPartCreatesItAndEmptyingItAgainEmptiesIt() {
    val s = loaded()
    s.setEditPart(Parts.FILL_BA)
    assertFalse(s.ritmo.value!!.has(Parts.FILL_BA))
    assertEquals(16, s.pattern.value.length)  // an empty bar
    s.toggleStep(5, 2)
    assertTrue(s.ritmo.value!!.has(Parts.FILL_BA))
    s.toggleStep(5, 2)
    assertFalse(s.ritmo.value!!.has(Parts.FILL_BA))
  }

  @Test fun theFirstEditOfAFactoryRhythmCreatesTheUserCopyAndSelectsIt() {
    val rl = ritmos(*rks)
    val s = state(rl = rl)
    s.restore()
    assertFalse(s.ritmoRef.value!!.isUser)
    s.toggleStep(0, 3)
    val ref = s.ritmoRef.value!!
    assertTrue(ref.isUser); assertEquals("Rock (meu)", ref.name); assertEquals("Rock (meu)", s.ritmo.value!!.name)
    assertEquals(RitmoCategories.MINE, ref.category)
    s.toggleStep(0, 4)
    assertEquals("a second edit does not copy again", 1, rl.all().count { it.isUser })
    assertEquals(1, rl.all().filter { !it.isUser }.count { it.name == "Rock" })
    assertFalse("the factory rhythm is untouched", rl.read("factory:rock-pop/rock").part(Parts.A)!!.tracks[0].steps[3].on)
    s.selectRitmo("factory:rock-pop/rock"); s.toggleStep(0, 3)
    assertEquals("Rock (meu 2)", s.ritmoRef.value!!.name)
  }

  @Test fun userEditsReachTheFileWhenLeavingTheRhythm() {
    val rl = ritmos(*rks)
    val s = state(rl = rl)
    s.restore()
    s.toggleStep(0, 3)
    val id = s.ritmoRef.value!!.id
    s.selectRitmo("factory:brasil/samba")
    assertTrue(rl.read(id).part(Parts.A)!!.tracks[0].steps[3].on)
  }

  @Test fun swingAndStepsPerBeatApplyToEveryPart() {
    val s = loaded()
    s.setSwing(60); s.setStepsPerBeat(3)
    val r = s.ritmo.value!!
    assertEquals(60, r.swing); assertEquals(3, r.stepsPerBeat)
    for (i in 0 until Parts.COUNT) r.part(i)?.let { assertEquals(60, it.swing); assertEquals(3, it.stepsPerBeat) }
  }

  @Test fun patternLengthDragsTheTracksThatFollowedTheBar() {
    val s = loaded()
    s.setTrackLength(1, 12)
    s.setPatternLength(8)
    assertEquals(8, s.pattern.value.length)
    assertEquals(8, s.pattern.value.tracks[0].length)
    assertEquals(12, s.pattern.value.tracks[1].length)
  }

  @Test fun clearPatternTurnsEverythingOffInTheEditPart() {
    val s = loaded()
    s.setSwing(60)
    s.clearPattern()
    assertTrue(s.pattern.value.tracks.none { t -> t.steps.any { it.on } })
    assertEquals(60, s.pattern.value.swing)
    assertTrue(s.ritmo.value!!.has(Parts.B))
  }

  // ---- switching rhythms ----

  @Test fun selectingWhileStoppedPostsNowAndWhilePlayingAtTheBarEnd() {
    val s = loaded()
    s.selectRitmo("factory:brasil/samba")
    assertFalse(lastStyle().second)
    assertEquals(100f, s.bpm.value, 0f)
    assertEquals("factory:02-b", s.kit.value!!.id)
    s.setPlaying(true)
    s.selectRitmo("factory:rock-pop/rock")
    assertTrue(lastStyle().second)
  }

  @Test fun editsStayBarEndPostsUntilTheEngineReportsTheQueuedSerial() {
    val s = loaded()
    s.setPlaying(true)
    engine(true, step = 5, serial = 1); s.poll()
    s.selectRitmo("factory:brasil/samba")
    val queued = serialOf(lastStyle().first)
    s.toggleStep(0, 1)
    assertTrue("an edit of the queued rhythm must stay a bar-end send", lastStyle().second)
    val queued2 = serialOf(lastStyle().first)
    assertTrue(queued2 > queued)
    engine(true, step = 9, serial = 1); s.poll()  // still the old rhythm
    s.toggleStep(0, 2)
    assertTrue(lastStyle().second)
    engine(true, step = 0, serial = serialOf(lastStyle().first)); s.poll()
    s.toggleStep(0, 3)
    assertFalse(lastStyle().second)
  }

  @Test fun stoppingClearsAQueuedSwitch() {
    val s = loaded()
    s.setPlaying(true)
    engine(true, 5, serial = 1); s.poll()
    s.selectRitmo("factory:brasil/samba")
    s.setPlaying(false)
    s.toggleStep(0, 1)
    assertFalse(lastStyle().second)
  }

  @Test fun theKitLockKeepsTheKitButStillLoadsThePercussion() {
    val s = loaded()
    s.setKitLock(true)
    val tune = p["kick.tune"]!!
    s.selectRitmo("factory:brasil/samba")
    assertEquals("kit stays", "factory:01-a", s.kit.value!!.id)
    assertEquals(5f, s.real(tune.id), 1e-3f)
    assertEquals(0.7f, s.real(p["perc1.level"]!!.id), 1e-3f)  // P1 = pandeiro
    assertEquals(1f, s.norm(p["perc1.era"]!!.id), 0f)
    s.setKitLock(false)
    s.selectRitmo("factory:brasil/samba")
    assertEquals(-5f, s.real(tune.id), 1e-3f)
  }

  @Test fun anUnknownRhythmReturnsFalse() {
    assertFalse(loaded().selectRitmo("factory:nope/x"))
  }

  @Test fun articLabelsComeFromThePercussionRecipe() {
    val s = state()
    s.restore(); s.selectRitmo("factory:brasil/samba")
    assertEquals(listOf("polegar", "tapa", "platinela", "abafado"), s.articLabels(DrumTracks.PERC_FIRST))
    assertNull(s.articLabels(0))
  }

  // ---- preview ----

  @Test fun previewPlaysPartAOfTheRhythmAndStopRestoresEverything() {
    val s = loaded()
    s.setBpm(120f)
    val before = s.snapshot()
    val rockStyle = s.ritmo.value!!
    s.previewRitmo("factory:brasil/samba")
    assertEquals(listOf(ArrCmd.A), out.commands)
    assertEquals(true, out.plays.last())
    assertEquals(100f, out.bpms.last(), 0f)
    assertEquals("the selection is untouched", "Rock", s.ritmo.value!!.name)
    s.toggleStep(0, 7)  // edits are ignored during a preview
    assertEquals(rockStyle, s.ritmo.value)
    s.stopPreview()
    assertEquals(false, out.plays.last())
    assertEquals(120f, out.bpms.last(), 0f)
    assertArrayEquals(before, s.snapshot(), 0f)
    assertEquals("Rock", s.ritmo.value!!.name)
    s.stopPreview()  // a second one does nothing
  }

  // ---- transport follows the engine ----

  @Test fun playingFollowsTheEngineAfterThePoll() {
    val s = loaded()
    engine(true); s.poll()  // SYNC started it
    assertTrue(s.playing.value)
    engine(false); s.poll()  // FINAL ended
    assertFalse(s.playing.value)
  }

  @Test fun aPlayRequestIsBelievedUntilTheEngineAgrees() {
    val s = loaded()
    s.setPlaying(true)
    engine(false); s.poll()
    assertTrue("the engine has not started yet", s.playing.value)
    engine(true); s.poll()
    engine(false); s.poll()
    assertFalse(s.playing.value)
  }

  @Test fun followMovesTheEditPartWithTheSoundingPart() {
    val s = loaded()
    engine(true, part = Parts.FILL_AB); s.poll()
    assertEquals(Parts.FILL_AB, s.editPart.value)
    s.setFollow(false)
    engine(true, part = Parts.B); s.poll()
    assertEquals(Parts.FILL_AB, s.editPart.value)
    s.setFollow(true); engine(false, part = -1); s.poll()
    assertEquals("a stopped engine does not move it", Parts.FILL_AB, s.editPart.value)
  }

  @Test fun commandsGoToTheEngine() {
    val s = loaded()
    s.command(ArrCmd.B); s.command(ArrCmd.FINAL)
    assertEquals(listOf(ArrCmd.B, ArrCmd.FINAL), out.commands)
  }

  @Test fun transportCallsTheEngine() {
    val s = loaded()
    s.setBpm(500f); assertEquals(240f, s.bpm.value, 0f); assertEquals(240f, out.bpms.last(), 0f)
    s.setBpm(10f); assertEquals(40f, s.bpm.value, 0f)
    s.setPlaying(true); assertTrue(s.playing.value); assertEquals(true, out.plays.last())
    s.setPlaying(false); assertFalse(s.playing.value)
    s.selectTrack(5); assertEquals(5, out.scopeTrack)
    s.selectTrack(40); assertEquals(15, out.scopeTrack)
  }

  // ---- pads and REC ----

  @Test fun padFiresTheVoiceWithArticZero() {
    val s = loaded()
    s.pad(2, 0.5f)
    assertEquals(listOf(2 to 0.5f), out.triggers)
    assertEquals(Triple(2, 0.5f, 0), out.articTriggers.last())
    s.pad(15, 1f); s.pad(16, 1f)
    assertEquals(2, out.triggers.size)
    assertTrue(out.styles.isEmpty())
  }

  @Test fun drumHitFiresWithItsArticAndNeverWrites() {
    val s = loaded()
    s.setRec(true); s.setPlaying(true)
    s.drumHit(12, 0.8f, 1); s.drumHit(99, 1f)
    assertEquals(listOf(Triple(12, 0.8f, 1)), out.articTriggers)
    assertTrue(out.styles.isEmpty())
  }

  @Test fun recWritesTheNearestStepOfThePartThatSounds() {
    val s = loaded()
    s.setFollow(false)
    s.setEditPart(Parts.A)
    s.setPlaying(true); s.setRec(true)
    engine(true, step = 5, phase = 200, part = Parts.B); s.poll()
    s.pad(2, 0.5f)
    val st = s.ritmo.value!!.part(Parts.B)!!.tracks[2].steps
    assertTrue(st[5].on); assertEquals(64, st[5].velocity)
    assertFalse("part A, being edited, is not written", s.ritmo.value!!.part(Parts.A)!!.tracks[2].steps[5].on)
    engine(true, step = 15, phase = 700, part = Parts.B); s.poll()
    s.pad(2, 1f)
    assertTrue(s.ritmo.value!!.part(Parts.B)!!.tracks[2].steps[0].on)  // wraps at 16
    s.pad(3, 0f)
    assertEquals(1, s.ritmo.value!!.part(Parts.B)!!.tracks[3].steps[0].velocity)
  }

  @Test fun recUsesTheTrackLengthForTheWrap() {
    val s = loaded()
    s.setEditPart(Parts.A); s.setTrackLength(4, 12)
    s.setPlaying(true); s.setRec(true)
    engine(true, step = 11, phase = 600, part = Parts.A); s.poll()
    s.pad(4, 0.8f)
    assertTrue(s.ritmo.value!!.part(Parts.A)!!.tracks[4].steps[0].on)
  }

  @Test fun recDoesNothingWhileTheEngineIsStopped() {
    val s = loaded()
    s.setPlaying(true); s.setRec(true)
    engine(false, step = -1); s.poll()
    out.styles.clear()
    s.pad(2, 0.5f)
    assertTrue(out.styles.isEmpty())
  }

  @Test fun recDoesNothingWhileARhythmSwitchIsQueued() {
    val s = loaded()
    s.setPlaying(true); s.setRec(true)
    engine(true, 3, serial = 1); s.poll()
    s.selectRitmo("factory:brasil/samba")
    val n = out.styles.size
    s.pad(2, 0.5f)
    assertEquals(n, out.styles.size)
  }

  @Test fun recMovesTheViewForwardByTheTimeSinceThePoll() {
    var now = 0L
    val s = DrumState(p, out, library(*kits), session(), clock = { now }, ritmoLibrary = ritmos(*rks))
    s.restore()
    s.setBpm(120f)  // 16th = 125 ms
    s.setPlaying(true); s.setRec(true)
    engine(true, step = 4, phase = 300, part = Parts.A); s.poll()
    now += 40_000_000L  // 0.3 + 0.32 = 0.62 of the step -> nearest is step 5
    s.pad(3, 0.5f)
    assertTrue(s.ritmo.value!!.part(Parts.A)!!.tracks[3].steps[5].on)
    assertFalse(s.ritmo.value!!.part(Parts.A)!!.tracks[3].steps[4].on)
  }

  // ---- queue full, poll ----

  @Test fun aFullQueueIsRetriedByTheNextPollKeepingTheBarEnd() {
    val s = loaded()
    s.setPlaying(true); engine(true, 2, serial = 1); s.poll()
    out.styles.clear()
    out.full = true
    s.selectRitmo("factory:brasil/samba")
    assertTrue(out.styles.isEmpty())
    s.poll()
    assertTrue(out.styles.isEmpty())
    out.full = false
    s.poll()
    assertEquals(1, out.styles.size)
    assertTrue("a queued bar-end switch stays one", out.styles[0].second)
    s.poll()
    assertEquals(1, out.styles.size)
  }

  @Test fun theRetryCarriesTheLatestValuesNotTheStaleOnes() {
    val s = state(); s.restore()
    out.full = true
    s.selectKit("factory:02-b")
    val tune = p["kick.tune"]!!
    s.set(tune.id, 1f)
    out.kits.clear(); out.full = false
    s.poll()
    assertEquals(1f, out.kits.single()[tune.id], 0f)
  }

  @Test fun pollPublishesTheEngineState() {
    val s = state()
    out.engine[0] = 1; out.engine[1] = 7; out.engine[2] = 250; out.engine[3] = 1200
    for (t in 0 until 16) { out.engine[4 + t] = t; out.engine[20 + t] = 100 + t; out.engine[36 + t] = t * 50 }
    out.engine[52] = Parts.FILL_AB; out.engine[53] = Parts.B; out.engine[54] = 1; out.engine[55] = Parts.A
    out.engine[56] = 3; out.engine[57] = Parts.B; out.engine[58] = 42
    val v = s.poll()
    assertTrue(v.playing); assertEquals(7, v.globalStep); assertEquals(0.25f, v.phase, 1e-6f)
    assertEquals(111, v.hits[11]); assertEquals(0.75f, v.levels[15], 1e-6f)
    assertEquals(Parts.FILL_AB, v.part); assertEquals(Parts.B, v.pending); assertEquals(42, v.serial)
    assertTrue(v.introArmed); assertTrue(v.syncArmed); assertEquals(Parts.B, v.fillTarget)
  }

  // ---- rhythm library through the state ----

  @Test fun importRenameExportDelete() {
    val s = loaded()
    val ref = s.importRitmo(sampleRitmoText("Meu groove")).getOrThrow()
    assertTrue(ref.isUser); assertTrue(s.ritmos().any { it.id == ref.id })
    val r = s.importRitmo("nome = x")
    assertTrue(r.isFailure); assertTrue(r.exceptionOrNull()!!.message!!.contains("falta"))
    val renamed = s.renameRitmo(ref.id, "Outro nome")!!
    assertEquals("Outro nome", renamed.name)
    assertNull(s.renameRitmo("factory:rock-pop/rock", "x"))
    assertTrue(s.exportRitmo(ref.id).contains("nome = Outro nome"))
    s.deleteRitmo(ref.id)
    assertFalse(s.ritmos().any { it.id == ref.id })
    s.deleteRitmo("factory:rock-pop/rock")
    assertTrue(s.ritmos().any { it.id == "factory:rock-pop/rock" })
  }

  @Test fun renamingTheLoadedRhythmUpdatesTheStateAndKeepsItsEdits() {
    val s = loaded()
    s.toggleStep(0, 3)
    val id = s.ritmoRef.value!!.id
    s.renameRitmo(id, "Novo")
    assertEquals("Novo", s.ritmoRef.value!!.name); assertEquals("Novo", s.ritmo.value!!.name)
    assertTrue(s.ritmo.value!!.part(Parts.A)!!.tracks[0].steps[3].on)
  }

  @Test fun deletingTheLoadedRhythmKeepsItLoadedAsUnsaved() {
    val s = loaded()
    s.toggleStep(0, 3)
    s.deleteRitmo(s.ritmoRef.value!!.id)
    assertNull(s.ritmoRef.value); assertNotNull(s.ritmo.value)
  }

  // ---- session ----

  @Test fun sessionIsSavedAndRestoredWithTheRhythmAndItsEdits() {
    val rl = ritmos(*rks)
    val a = state(rl = rl)
    a.restore()
    a.selectRitmo("factory:brasil/samba")
    a.set(p["snare.decay"]!!.id, 0.9f)
    a.toggleStep(3, 7)
    a.setEditPart(Parts.B); a.setFollow(false); a.setKitLock(true); a.setShowPerc(true)
    a.setBpm(133f)
    engine(false); a.poll()
    a.persist()
    assertTrue(session().exists())

    val o2 = FakeDrumOut()
    val b = state(o2, rl = rl)
    b.restore()
    assertEquals(a.ritmo.value, b.ritmo.value)
    assertEquals(a.ritmoRef.value, b.ritmoRef.value)
    assertEquals(133f, b.bpm.value, 0f)
    assertEquals(Parts.B, b.editPart.value)
    assertFalse(b.follow.value); assertTrue(b.kitLock.value); assertTrue(b.showPerc.value)
    assertEquals("factory:02-b", b.kit.value!!.id)
    for (i in p.all.indices) assertEquals(p.all[i].name, a.norm(i), b.norm(i), 2e-4f)
    assertEquals(1, o2.kits.size)
    assertEquals(133f, o2.bpms.last(), 0f)
    assertFalse(o2.styles.last().second)
    assertArrayEquals(b.ritmo.value!!.toStyleInts(serialOf(o2.styles.last().first)), o2.styles.last().first)
    // the unsaved edit survives through the session even when the file lacks it
    assertTrue(b.ritmo.value!!.part(Parts.A)!!.tracks[3].steps[7].on)
  }

  @Test fun theVariationIsRestoredWithACommand() {
    val a = loaded()
    out.engine[55] = Parts.B; a.poll()
    a.persist()
    val o2 = FakeDrumOut()
    state(o2).restore()
    assertEquals(listOf(ArrCmd.B), o2.commands)
  }

  @Test fun aBrokenSessionFileFallsBackToTheDefaults() {
    session().writeText("{ not json")
    val s = state()
    s.restore()
    assertEquals("factory:rock-pop/rock", s.ritmoRef.value!!.id)
  }

  @Test fun theSessionFileStaysSmall() {
    val s = loaded()
    s.toggleStep(0, 1)
    s.persist()
    assertTrue("session is ${session().length()} bytes", session().length() < 200_000)
  }
}
