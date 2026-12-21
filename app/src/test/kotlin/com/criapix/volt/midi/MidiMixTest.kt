package com.criapix.volt.midi

import com.criapix.volt.TestParams
import com.criapix.volt.state.SynthState
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** A learned CC on a "mix.*" Target.Param reaches the mixer callback (CC / 127) and never a synth parameter. */
class MidiMixTest {
  private class Rec : Synth {
    val params = ArrayList<Int>()
    override fun noteOn(note: Int, velocity: Float) {}
    override fun noteOff(note: Int) {}
    override fun setParam(id: Int, normalized: Float) { params += id }
    override fun pitchBend(value: Float) {}
    override fun modWheel(value: Float) {}
    override fun sustain(on: Boolean) {}
    override fun allNotesOff() {}
  }
  private val rec = Rec()
  private val learn = MidiLearn()
  private val mixes = ArrayList<Pair<String, Float>>()
  private val d = MidiDispatch(synth = SynthState(TestParams.params, rec), params = TestParams.params, learn = learn, onMix = { n, v -> mixes += n to v })
  private fun send(vararg b: Int) { val a = ByteArray(b.size) { b[it].toByte() }; d.message(a, a.size) }

  @Test fun learnedCcsDriveTheMixerFaders() {
    val names = listOf("mix.synth", "mix.drums", "mix.accomp", "mix.bass", "mix.chord", "mix.pad")
    names.forEachIndexed { i, n -> learn.setActive(true); learn.arm(Target.Param(n)); send(0xB0, 50 + i, 0); learn.setActive(false) }
    assertTrue("learning does not move a fader", mixes.isEmpty())
    names.forEachIndexed { i, _ -> send(0xB0, 50 + i, 127) }
    send(0xB0, 51, 0)
    assertEquals(names.map { it to 1f } + ("mix.drums" to 0f), mixes)
    assertTrue(rec.params.isEmpty())
  }

  @Test fun theMidpointIsHalfWay() {
    learn.setActive(true); learn.arm(Target.Param("mix.pad")); send(0xB0, 40, 0); learn.setActive(false)
    send(0xB0, 40, 64)
    assertEquals(64 / 127f, mixes.single().second, 1e-6f)
  }
}
