package com.criapix.volt.accomp

import com.criapix.volt.drums.Ritmo
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class FakeAccompOut : AccompOut {
  data class Cmd(val cmd: Int, val layer: Int, val value: Float)
  val cmds = ArrayList<Cmd>()
  val patches = ArrayList<Pair<Int, FloatArray>>()
  var full = false
  val engine = IntArray(AccompView.STATE_INTS)
  override fun cmd(cmd: Int, layer: Int, value: Float) { cmds += Cmd(cmd, layer, value) }
  override fun layerPatch(layer: Int, values: FloatArray): Boolean { if (full) return false; patches += layer to values.copyOf(); return true }
  override fun state(out: IntArray) { engine.copyInto(out) }
  fun clear() { cmds.clear(); patches.clear() }
  fun patchLayers() = patches.map { it.first }
}

/** A fake bank: stems "a".."e" resolve to ids "factory:<stem>"; the first float of each patch identifies it. */
class FakeLayerPresets(vararg stems: String, private val heavyIds: Set<String> = emptySet()) : LayerPresets {
  private val stems = stems.toList()
  override fun all() = stems.map { LayerPresetRef("factory:$it", "Nome $it", "Cat") }
  override fun resolve(id: String): String? = listOf(id, "factory:$id").firstOrNull { c -> all().any { it.id == c } }
  override fun values(id: String): FloatArray? = resolve(id)?.let { floatArrayOf(stems.indexOf(it.removePrefix("factory:")).toFloat(), 0.5f) }
  override fun heavy(id: String) = resolve(id) in heavyIds
}

class AccompStateTest {
  @get:Rule val tmp = TemporaryFolder()
  private val out = FakeAccompOut()
  private val file get() = File(tmp.root, "accomp-session.json")
  private val bank = FakeLayerPresets("bass1", "bass2", "chord1", "pad1", "pad2", heavyIds = setOf("factory:pad2"))
  private val logs = ArrayList<String>()

  private fun state() = AccompState(out, bank, file) { logs += it }
  private fun ritmo(vararg p: String?) = Ritmo(name = "R", category = "Brasil", presets = listOf(p.getOrNull(0), p.getOrNull(1), p.getOrNull(2)))
  private fun marker(layer: Int) = out.patches.last { it.first == layer }.second[0].toInt()
  private fun idx(stem: String) = listOf("bass1", "bass2", "chord1", "pad1", "pad2").indexOf(stem)

  // ---- presets ----

  @Test fun aChosenRhythmAppliesItsPresetsToTheLayers() {
    val s = state()
    s.onRitmo(ritmo("bass1", "chord1", "pad1"), chosen = true)
    assertEquals(listOf(0, 1, 2), out.patchLayers())
    assertEquals(idx("bass1"), out.patches[0].second[0].toInt())
    assertEquals(idx("chord1"), out.patches[1].second[0].toInt())
    assertEquals(idx("pad1"), out.patches[2].second[0].toInt())
    assertEquals("factory:bass1", s.layers.value[0].presetId)
    assertEquals("Nome bass1", s.layers.value[0].presetName)
    assertEquals("Nome pad1", s.layers.value[2].presetName)
  }

  @Test fun aNullPresetKeepsTheLayersSound() {
    val s = state()
    s.onRitmo(ritmo("bass1", "chord1", "pad1"), chosen = true)
    out.clear()
    s.onRitmo(ritmo(null, "chord1", null), chosen = true)
    assertEquals(listOf(1), out.patchLayers())
    assertEquals("factory:bass1", s.layers.value[0].presetId)
    assertEquals("factory:pad1", s.layers.value[2].presetId)
  }

  @Test fun theTimbreLockKeepsTheSoundsWhenARhythmIsChosen() {
    val s = state()
    s.onRitmo(ritmo("bass1", "chord1", "pad1"), chosen = true)
    s.setTimbreLock(true)
    out.clear()
    s.onRitmo(ritmo("bass2", "chord1", "pad2"), chosen = true)
    assertTrue(out.patches.isEmpty())
    assertEquals("factory:bass1", s.layers.value[0].presetId)
    s.setTimbreLock(false)
    s.onRitmo(ritmo("bass2", null, "pad2"), chosen = true)
    assertEquals("factory:bass2", s.layers.value[0].presetId)
    assertEquals("factory:pad2", s.layers.value[2].presetId)
  }

  @Test fun aRestoredRhythmOnlyFillsLayersWithNoSound() {
    val s = state()
    s.onRitmo(ritmo("bass1", null, null), chosen = false)   // an empty layer takes it
    assertEquals("factory:bass1", s.layers.value[0].presetId)
    out.clear()
    s.onRitmo(ritmo("bass2", "chord1", null), chosen = false)  // bass already has a sound: untouched
    assertEquals("factory:bass1", s.layers.value[0].presetId)
    assertEquals(listOf(1), out.patchLayers())
  }

  @Test fun setLayerPresetResolvesStemsAndRejectsUnknownOnes() {
    val s = state()
    s.setLayerPreset(Layers.PAD, "pad2")
    assertEquals("factory:pad2", s.layers.value[Layers.PAD].presetId)
    assertEquals(idx("pad2"), marker(Layers.PAD))
    out.clear()
    s.setLayerPreset(Layers.PAD, "nao-existe")
    assertTrue(out.patches.isEmpty())
    assertEquals("factory:pad2", s.layers.value[Layers.PAD].presetId)
    assertTrue(logs.any { it.contains("nao-existe") })
    s.setLayerPreset(7, "pad1"); s.setLayerPreset(-1, "pad1")
    assertTrue(out.patches.isEmpty())
  }

  @Test fun aFullEngineQueueIsRetriedOnThePoll() {
    val s = state()
    out.full = true
    s.setLayerPreset(Layers.BASS, "bass2")
    assertTrue(out.patches.isEmpty())
    s.poll()
    assertTrue("still full", out.patches.isEmpty())
    out.full = false
    s.poll()
    assertEquals(listOf(Layers.BASS), out.patchLayers())
    assertEquals(idx("bass2"), marker(Layers.BASS))
    s.poll()
    assertEquals("sent once", 1, out.patches.size)
  }

  @Test fun aNewPresetReplacesAPendingOne() {
    val s = state()
    out.full = true
    s.setLayerPreset(Layers.BASS, "bass1")
    s.setLayerPreset(Layers.BASS, "bass2")
    out.full = false
    s.poll()
    assertEquals(1, out.patches.size)
    assertEquals(idx("bass2"), marker(Layers.BASS))
  }

  @Test fun heavyPresetsAreMarked() {
    val s = state()
    assertTrue(s.isHeavy("pad2")); assertFalse(s.isHeavy("pad1"))
    assertEquals(5, s.presetList().size)
  }

  // ---- mix ----

  @Test fun levelMuteAndOctaveSendLayerCommands() {
    val s = state()
    s.setLevel(Layers.CHORD, 0.5f); s.setMute(Layers.PAD, true); s.setOctave(Layers.BASS, -1)
    assertEquals(
      listOf(
        FakeAccompOut.Cmd(AccCmd.LAYER_LEVEL, 1, 0.5f), FakeAccompOut.Cmd(AccCmd.LAYER_MUTE, 2, 1f), FakeAccompOut.Cmd(AccCmd.LAYER_OCTAVE, 0, -1f),
      ),
      out.cmds,
    )
    assertEquals(0.5f, s.layers.value[1].level, 0f); assertTrue(s.layers.value[2].muted); assertEquals(-1, s.layers.value[0].octave)
    s.setLevel(0, 3f); s.setOctave(0, 5)
    assertEquals(1f, s.layers.value[0].level, 0f); assertEquals(1, s.layers.value[0].octave)
    assertEquals(FakeAccompOut.Cmd(AccCmd.LAYER_OCTAVE, 0, 1f), out.cmds.last())
  }

  // ---- mode, split, memory, key ----

  @Test fun cycleModeWalksManualAutoSplit() {
    val s = state()
    val seen = ArrayList<Int>()
    repeat(4) { s.cycleMode(); seen += s.mode.value }
    assertEquals(listOf(AccMode.AUTO, AccMode.SPLIT, AccMode.MANUAL, AccMode.AUTO), seen)
    assertEquals(listOf(1f, 2f, 0f, 1f), out.cmds.filter { it.cmd == AccCmd.MODE }.map { it.value })
  }

  @Test fun toggleKeyLockLocksTheDetectedKeyAndUnlocks() {
    val s = state()
    out.engine[2] = 7  // G major detected
    s.poll()
    s.toggleKeyLock()
    assertEquals(7, s.lockedKey.value)
    assertEquals(FakeAccompOut.Cmd(AccCmd.KEY, 0, 7f), out.cmds.last())
    s.toggleKeyLock()
    assertEquals(-1, s.lockedKey.value)
    assertEquals(FakeAccompOut.Cmd(AccCmd.KEY, 0, -1f), out.cmds.last())
  }

  @Test fun splitMemoryAndLearnSendTheirCommands() {
    val s = state()
    s.setSplit(60); s.toggleMemory(); s.learnSplit()
    assertEquals(
      listOf(FakeAccompOut.Cmd(AccCmd.SPLIT, 0, 60f), FakeAccompOut.Cmd(AccCmd.MEMORY, 0, 0f), FakeAccompOut.Cmd(AccCmd.LEARN_SPLIT, 0, 0f)),
      out.cmds,
    )
    assertFalse(s.memory.value)
  }

  @Test fun pollPublishesTheEngineView() {
    val s = state()
    out.engine[0] = 9; out.engine[1] = 3; out.engine[3] = 1 or 4; out.engine[4] = 2; out.engine[5] = 54; out.engine[6] = 500
    s.poll()
    assertEquals("Am7", s.view.value.chord)
    assertTrue(s.view.value.keyLocked); assertTrue(s.view.value.memory)
    assertEquals(0.5f, s.view.value.levels[0], 0f)
  }

  // ---- session ----

  @Test fun theSessionRoundTrips() {
    val a = state()
    a.setLayerPreset(0, "bass2"); a.setLayerPreset(1, "chord1"); a.setLayerPreset(2, "pad2")
    a.setMode(AccMode.SPLIT); a.setSplit(48); a.setMemory(false); a.setKey(14)
    a.setLevel(1, 0.3f); a.setMute(2, true); a.setOctave(0, 1); a.setTimbreLock(true)
    a.persist()
    assertTrue(file.exists())

    val b = state()
    b.restore()
    assertEquals(AccMode.SPLIT, b.mode.value); assertEquals(48, b.split.value); assertFalse(b.memory.value)
    assertEquals(14, b.lockedKey.value); assertTrue(b.timbreLock.value)
    assertEquals(a.layers.value, b.layers.value)
  }

  @Test fun restoreSendsEverythingToTheEngine() {
    val a = state()
    a.setLayerPreset(0, "bass2"); a.setMode(AccMode.AUTO); a.setLevel(0, 0.4f); a.setOctave(2, -1)
    a.persist()
    out.clear()
    state().restore()
    assertTrue(out.cmds.contains(FakeAccompOut.Cmd(AccCmd.MODE, 0, 1f)))
    assertTrue(out.cmds.contains(FakeAccompOut.Cmd(AccCmd.LAYER_LEVEL, 0, 0.4f)))
    assertTrue(out.cmds.contains(FakeAccompOut.Cmd(AccCmd.LAYER_OCTAVE, 2, -1f)))
    assertTrue(out.cmds.contains(FakeAccompOut.Cmd(AccCmd.SPLIT, 0, 54f)))
    assertEquals(idx("bass2"), marker(0))
  }

  @Test fun aSessionOverridesWhatTheFirstRhythmBrought() {
    val a = state()
    a.setLayerPreset(0, "bass2"); a.persist()
    // drums.restore() runs first and calls onRitmo(chosen = true or false), then accomp.restore()
    val b = state()
    b.onRitmo(ritmo("bass1", "chord1", "pad1"), chosen = true)
    b.restore()
    assertEquals("factory:bass2", b.layers.value[0].presetId)   // from the session
    assertEquals("factory:chord1", b.layers.value[1].presetId)  // the session had none: the rhythm's stands
    assertEquals(idx("bass2"), marker(0))
  }

  @Test fun withoutASessionTheFirstRhythmsPresetsAndTheDefaultsStand() {
    val s = state()
    s.onRitmo(ritmo("bass2", "chord1", "pad2"), chosen = true)
    s.restore()
    assertEquals(AccMode.MANUAL, s.mode.value); assertEquals(54, s.split.value); assertTrue(s.memory.value)
    assertEquals(-1, s.lockedKey.value); assertFalse(s.timbreLock.value)
    assertEquals(listOf("factory:bass2", "factory:chord1", "factory:pad2"), s.layers.value.map { it.presetId })
    assertEquals(idx("pad2"), marker(2))
  }

  @Test fun anUnreadableSessionFallsBackToTheDefaults() {
    file.writeText("{ not json")
    val s = state()
    s.restore()
    assertEquals(AccMode.MANUAL, s.mode.value)
    assertTrue(logs.any { it.contains("sessão") })
  }

  @Test fun aSessionNamingAMissingPresetKeepsTheLayersSound() {
    file.writeText("""{"mode":1,"layers":[{"presetId":"factory:gone","level":0.2}],"futuro":1}""")
    val s = state()
    s.onRitmo(ritmo("bass1", null, null), chosen = true)
    s.restore()
    assertEquals(AccMode.AUTO, s.mode.value)
    assertEquals("factory:bass1", s.layers.value[0].presetId)
    assertEquals(0.2f, s.layers.value[0].level, 0f)
  }

  @Test fun reapplySendsEveryThingAgain() {
    val s = state()
    s.setLayerPreset(1, "chord1"); s.setMode(AccMode.SPLIT); s.setMute(0, true)
    out.clear()
    s.reapply()
    assertEquals(listOf(1), out.patchLayers())
    assertTrue(out.cmds.contains(FakeAccompOut.Cmd(AccCmd.MODE, 0, 2f)))
    assertTrue(out.cmds.contains(FakeAccompOut.Cmd(AccCmd.LAYER_MUTE, 0, 1f)))
    assertEquals(3, out.cmds.count { it.cmd == AccCmd.LAYER_LEVEL })
  }

  @Test fun noSessionFileMeansNothingIsWrittenUntilPersist() {
    val s = state()
    s.restore()
    assertFalse(file.exists())
    s.persist()
    assertTrue(file.exists())
  }
}
