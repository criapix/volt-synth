package com.criapix.volt.midi

import com.criapix.volt.TestParams
import com.criapix.volt.state.SynthState
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** The arranger actions (and ▶/■) as MIDI Learn targets: a note, or a CC above 63, fires them. */
class MidiArrangerTest {
  private class Rec : Synth {
    val notes = ArrayList<Int>()
    override fun noteOn(note: Int, velocity: Float) { notes += note }
    override fun noteOff(note: Int) {}
    override fun setParam(id: Int, normalized: Float) {}
    override fun pitchBend(value: Float) {}
    override fun modWheel(value: Float) {}
    override fun sustain(on: Boolean) {}
    override fun allNotesOff() {}
  }
  private val rec = Rec()
  private val learn = MidiLearn()
  private val actions = ArrayList<MidiAction>()
  private var now = 0L
  private val d = MidiDispatch(synth = SynthState(TestParams.params, rec), params = TestParams.params, learn = learn, onAction = { actions += it }, clock = { now })
  private fun send(vararg b: Int) { val a = ByteArray(b.size) { b[it].toByte() }; d.message(a, a.size) }

  private val all = listOf(MidiAction.ARR_INTRO, MidiAction.ARR_A, MidiAction.ARR_B, MidiAction.ARR_FILL, MidiAction.ARR_FINAL, MidiAction.ARR_SYNC, MidiAction.DRUM_PLAY, MidiAction.DRUM_STOP)

  @Test fun aLearnedNoteFiresEachNewActionAndDoesNotPlay() {
    all.forEachIndexed { i, a ->
      learn.setActive(true); learn.arm(Target.Action(a)); send(0x90, 40 + i, 100); learn.setActive(false)
    }
    assertTrue(actions.isEmpty())
    all.forEachIndexed { i, _ -> send(0x90, 40 + i, 100); send(0x80, 40 + i, 0) }
    assertEquals(all, actions)
    assertTrue(rec.notes.isEmpty())
  }

  @Test fun aLearnedCcAbove63FiresOncePerPress() {
    all.forEachIndexed { i, a ->
      learn.setActive(true); learn.arm(Target.Action(a)); send(0xB0, 20 + i, 0); learn.setActive(false)
    }
    send(0xB0, 20, 127); send(0xB0, 20, 100)   // still pressed: one fire
    send(0xB0, 20, 30); send(0xB0, 20, 64)     // released below 64, pressed again at 64
    send(0xB0, 21, 63)                         // below the threshold: nothing
    send(0xB0, 27, 127)
    assertEquals(listOf(MidiAction.ARR_INTRO, MidiAction.ARR_INTRO, MidiAction.DRUM_STOP), actions)
  }

  @Test fun theActionKeysAreStableAndSurviveStorage() {
    val keys = all.map { it.key }
    assertEquals(listOf("arr.intro", "arr.a", "arr.b", "arr.fill", "arr.final", "arr.sync", "drum.play", "drum.stop"), keys)
    val m = MidiMap()
    all.forEachIndexed { i, a -> m.bind(Source.Note(0, 40 + i), Target.Action(a)) }
    val back = MidiMap.decode(m.encode())
    all.forEachIndexed { i, a -> assertEquals(Target.Action(a), back[Source.Note(0, 40 + i)]!!.target) }
  }
}
