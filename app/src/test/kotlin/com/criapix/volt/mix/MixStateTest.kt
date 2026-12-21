package com.criapix.volt.mix

import com.criapix.volt.accomp.AccompState
import com.criapix.volt.accomp.FakeAccompOut
import com.criapix.volt.accomp.FakeLayerPresets
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class FakeMixOut : MixOut {
  val sent = ArrayList<Pair<Int, Float>>()
  var full = false
  val engine = IntArray(MixBus.COUNT)
  override fun level(bus: Int, gain: Float): Boolean { if (full) return false; sent += bus to gain; return true }
  override fun state(out: IntArray) { engine.copyInto(out) }
  fun last(bus: Int) = sent.last { it.first == bus }.second
}

class MixStateTest {
  @get:Rule val tmp = TemporaryFolder()
  private val out = FakeMixOut()
  private val file get() = File(tmp.root, "mix-session.json")
  private fun state() = MixState(out, file)

  // ---- the fader law ----

  @Test fun theBottomOfTheFaderIsOffAndTheTopIsPlusSix() {
    assertTrue(MixScale.isOff(MixScale.posToDb(0f)))
    assertEquals(6f, MixScale.posToDb(1f), 0f)
    assertEquals(0f, MixScale.posToDb(MixScale.UNITY_POS), 0f)
    assertEquals(-40f, MixScale.posToDb(MixScale.OFF_BELOW), 0f)
  }

  @Test fun positionAndDbRoundTrip() {
    for (db in listOf(-40f, -30f, -12f, -6f, -0.5f, 0f, 0.5f, 3f, 6f)) {
      assertEquals(db, MixScale.posToDb(MixScale.dbToPos(db)), 0f)
    }
    assertEquals(0f, MixScale.dbToPos(MixScale.OFF_DB), 0f)
  }

  @Test fun theLawIsMonotonic() {
    var prev = Float.NEGATIVE_INFINITY
    for (i in 0..200) {
      val db = MixScale.posToDb(i / 200f)
      assertTrue(db >= prev)
      prev = db
    }
  }

  @Test fun dbFormatting() {
    assertEquals("0 dB", MixScale.format(0f))
    assertEquals("−12 dB", MixScale.format(-12f))
    assertEquals("+3 dB", MixScale.format(3f))
    assertEquals("−6,5 dB", MixScale.format(-6.5f))
    assertEquals("+0,5 dB", MixScale.format(0.5f))
    assertEquals("−∞", MixScale.format(MixScale.OFF_DB))
  }

  @Test fun gains() {
    assertEquals(1f, MixScale.gain(0f), 1e-6f)
    assertEquals(1.995f, MixScale.gain(6f), 0.001f)
    assertEquals(0.5012f, MixScale.gain(-6f), 0.001f)
    assertEquals(0f, MixScale.gain(MixScale.OFF_DB), 0f)
  }

  // ---- the state ----

  @Test fun defaultsAreUnityAndTheyReachTheEngineOnRestore() {
    val s = state()
    s.restore()
    for (b in 0 until MixBus.COUNT) { assertEquals(0f, s.buses.value[b].db, 0f); assertEquals(1f, out.last(b), 1e-6f) }
  }

  @Test fun gainsSent() {
    val s = state()
    s.setDb(MixBus.SYNTH, 6f)
    assertEquals(1.995f, out.last(MixBus.SYNTH), 0.001f)
    s.setDb(MixBus.DRUMS, -6f)
    assertEquals(0.501f, out.last(MixBus.DRUMS), 0.001f)
    s.setMute(MixBus.DRUMS, true)
    assertEquals(0f, out.last(MixBus.DRUMS), 0f)
    s.setMute(MixBus.DRUMS, false)
    assertEquals(0.501f, out.last(MixBus.DRUMS), 0.001f)
    s.setPosition(MixBus.ACCOMP, 0f)  // off
    assertEquals(0f, out.last(MixBus.ACCOMP), 0f)
    assertEquals("−∞", MixScale.format(s.buses.value[MixBus.ACCOMP].db))
    s.setPosition(MixBus.ACCOMP, MixScale.UNITY_POS)
    assertEquals(1f, out.last(MixBus.ACCOMP), 1e-6f)
  }

  @Test fun resetGoesBackToZeroDbAndKeepsTheMute() {
    val s = state()
    s.setDb(MixBus.SYNTH, -20f); s.setMute(MixBus.SYNTH, true)
    s.reset(MixBus.SYNTH)
    assertEquals(0f, s.buses.value[MixBus.SYNTH].db, 0f)
    assertTrue(s.buses.value[MixBus.SYNTH].muted)
  }

  @Test fun aRefusedGainIsRetriedByPollWithTheLatestValue() {
    val s = state()
    out.full = true
    s.setDb(MixBus.DRUMS, -10f)
    s.setDb(MixBus.DRUMS, -4f)
    assertTrue(out.sent.isEmpty())
    s.poll()
    assertTrue("still full: nothing sent", out.sent.isEmpty())
    out.full = false
    s.poll()
    assertEquals(listOf(MixBus.DRUMS), out.sent.map { it.first })
    assertEquals(MixScale.gain(-4f), out.last(MixBus.DRUMS), 1e-6f)
    s.poll()
    assertEquals("sent once", 1, out.sent.size)
  }

  @Test fun pollReadsThePeaks() {
    val s = state()
    out.engine[0] = 500; out.engine[1] = 1000; out.engine[2] = 2500
    s.poll()
    assertEquals(listOf(0.5f, 1f, 2.5f), s.peaks.value)
  }

  @Test fun theMeterScaleFollowsTheFader() {
    assertEquals(MixScale.UNITY_POS, MixScale.peakToPos(1f), 1e-4f)
    assertEquals(0f, MixScale.peakToPos(0f), 0f)
    assertTrue(MixScale.peakToPos(2f) > MixScale.UNITY_POS)
  }

  // ---- persistence ----

  @Test fun sessionRoundTrip() {
    val s = state()
    s.setDb(MixBus.SYNTH, -7.5f); s.setMute(MixBus.DRUMS, true); s.setPosition(MixBus.ACCOMP, 0f)
    s.persist()
    out.sent.clear()
    val r = state()
    r.restore()
    assertEquals(-7.5f, r.buses.value[MixBus.SYNTH].db, 0f)
    assertTrue(r.buses.value[MixBus.DRUMS].muted)
    assertTrue(MixScale.isOff(r.buses.value[MixBus.ACCOMP].db))
  }

  @Test fun restoreResendsEveryLevel() {
    val s = state()
    s.setDb(MixBus.SYNTH, -6f); s.setMute(MixBus.DRUMS, true); s.setDb(MixBus.ACCOMP, 3f)
    s.persist()
    out.sent.clear()
    state().restore()
    assertEquals(MixScale.gain(-6f), out.last(MixBus.SYNTH), 1e-6f)
    assertEquals(0f, out.last(MixBus.DRUMS), 0f)
    assertEquals(MixScale.gain(3f), out.last(MixBus.ACCOMP), 1e-6f)
    assertEquals(3, out.sent.size)
  }

  @Test fun aCorruptOrMissingFileGivesDefaults() {
    val missing = state(); missing.restore()
    assertEquals(MixBusState(), missing.buses.value[0])
    file.writeText("{ not json")
    val logs = ArrayList<String>()
    val s = MixState(out, file) { logs += it }
    s.restore()
    for (b in 0 until MixBus.COUNT) assertEquals(MixBusState(), s.buses.value[b])
    assertTrue(logs.isNotEmpty())
  }

  @Test fun outOfRangeValuesInTheFileAreClamped() {
    file.writeText("""{"buses":[{"db":99,"muted":false},{"db":-300,"muted":true}],"extra":1}""")
    val s = state(); s.restore()
    assertEquals(6f, s.buses.value[0].db, 0f)
    assertTrue(MixScale.isOff(s.buses.value[1].db))
    assertEquals(MixBusState(), s.buses.value[2])
  }

  // ---- MIDI routing ----

  private val acc = FakeAccompOut()
  private fun accomp() = AccompState(acc, FakeLayerPresets("a"), File(tmp.root, "acc.json"))

  @Test fun midiRoutesMixNamesToTheRightBus() {
    val s = state(); val a = accomp()
    assertTrue(MixTargets.apply("mix.synth", 0f, s, a))
    assertTrue(MixScale.isOff(s.buses.value[MixBus.SYNTH].db))
    assertTrue(MixTargets.apply("mix.drums", 1f, s, a))
    assertEquals(6f, s.buses.value[MixBus.DRUMS].db, 0f)
    assertTrue(MixTargets.apply("mix.accomp", 127 / 127f * MixScale.UNITY_POS, s, a))
    assertEquals(0f, s.buses.value[MixBus.ACCOMP].db, 0f)
    assertEquals(MixScale.gain(6f), out.last(MixBus.DRUMS), 1e-6f)
  }

  @Test fun midiRoutesLayerNamesToTheAccompanimentLevels() {
    val s = state(); val a = accomp()
    assertTrue(MixTargets.apply("mix.bass", 0.25f, s, a))
    assertTrue(MixTargets.apply("mix.chord", 0.5f, s, a))
    assertTrue(MixTargets.apply("mix.pad", 1f, s, a))
    assertEquals(listOf(0.25f, 0.5f, 1f), a.layers.value.map { it.level })
    assertTrue("the mix buses are untouched", out.sent.isEmpty())
  }

  @Test fun anUnknownMixNameIsNotHandled() {
    assertTrue(!MixTargets.apply("mix.nope", 0.5f, state(), accomp()))
    assertEquals("Volume BATERIA · MIXER", MixTargets.label("mix.drums"))
    assertEquals("Volume ACORDE · MIXER", MixTargets.label("mix.chord"))
    assertEquals(null, MixTargets.label("filter.cutoff"))
  }
}
