package com.criapix.volt.midi

import com.criapix.volt.Params
import com.criapix.volt.drums.DrumSink
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class MidiDrumRoutingTest {
  private val synthLog = ArrayList<String>()
  private val drumLog = ArrayList<String>()
  private val synth = object : Synth {
    override fun noteOn(note: Int, velocity: Float) { synthLog += "on $note" }
    override fun noteOff(note: Int) { synthLog += "off $note" }
    override fun setParam(id: Int, normalized: Float) { synthLog += "param $id" }
    override fun pitchBend(value: Float) { synthLog += "bend" }
    override fun modWheel(value: Float) { synthLog += "wheel" }
    override fun sustain(on: Boolean) { synthLog += "sustain $on" }
    override fun allNotesOff() { synthLog += "panic" }
  }
  private val drums = object : DrumSink {
    override fun drumHit(track: Int, velocity: Float, artic: Int) { drumLog += "hit $track ${"%.2f".format(java.util.Locale.ROOT, velocity)}" }
  }
  private val params = Params.parse("filter.cutoff|20|20000|20000|exp\n")
  private val d = MidiDispatch(synth, params, drums = drums)
  private fun send(vararg b: Int) { val a = ByteArray(b.size) { b[it].toByte() }; d.message(a, a.size) }

  @Test fun theDefaultDrumChannelIsTen() = assertEquals(9, d.drumChannel)

  @Test fun channelTenNotesPlayTheDrumsAndNeverTheSynth() {
    send(0x99, 36, 127); send(0x99, 38, 64); send(0x89, 36, 0); send(0x99, 42, 0)
    assertEquals(listOf("hit 0 1.00", "hit 1 0.50"), drumLog)
    assertTrue(synthLog.isEmpty())
  }

  @Test fun aNoteOutsideTheMapIsIgnored() {
    send(0x99, 65, 100)
    assertTrue(drumLog.isEmpty()); assertTrue(synthLog.isEmpty())
  }

  @Test fun otherChannelsStillPlayTheSynthWithOmni() {
    send(0x90, 36, 100)
    assertEquals(listOf("on 36"), synthLog)
    assertTrue(drumLog.isEmpty())
  }

  @Test fun theDrumChannelWinsEvenWhenTheSynthIsFixedOnIt() {
    d.channel = 9
    send(0x99, 38, 100)
    assertEquals(1, drumLog.size); assertTrue(synthLog.isEmpty())
  }

  @Test fun theDrumChannelWorksWhenTheSynthListensToAnotherFixedChannel() {
    d.channel = 0
    send(0x99, 36, 100)   // drum channel: not filtered out by the synth channel
    send(0x90, 60, 100)   // synth channel
    send(0x93, 60, 100)   // neither
    assertEquals(listOf("hit 0 0.79"), drumLog)
    assertEquals(listOf("on 60"), synthLog)
  }

  @Test fun otherMessagesOnTheDrumChannelFollowTheNormalPath() {
    send(0xB9, 64, 127)   // sustain
    send(0xE9, 0, 64)     // pitch bend
    assertEquals(listOf("sustain true", "bend"), synthLog)
    assertTrue(drumLog.isEmpty())
  }

  @Test fun drumChannelMinusOneLeavesEverythingToTheSynth() {
    d.drumChannel = -1
    send(0x99, 36, 100); send(0x99, 36, 0)
    assertEquals(listOf("on 36", "off 36"), synthLog)
    assertTrue(drumLog.isEmpty())
  }

  @Test fun theDrumChannelCanBeMoved() {
    d.drumChannel = 2
    send(0x92, 38, 127); send(0x99, 38, 127)
    assertEquals(listOf("hit 1 1.00"), drumLog)
    assertEquals(listOf("on 38"), synthLog)
  }

  @Test fun withoutADrumSinkTheDrumChannelBehavesLikeAnyOther() {
    val plain = MidiDispatch(synth, params)
    val a = byteArrayOf(0x99.toByte(), 36, 100)
    plain.message(a, 3)
    assertEquals(listOf("on 36"), synthLog)
  }

  @Test fun aDrumHitLightsTheMidiActivityLight() {
    val before = d.activity.value
    send(0x99, 36, 100)
    assertEquals(before + 1, d.activity.value)
  }
}
