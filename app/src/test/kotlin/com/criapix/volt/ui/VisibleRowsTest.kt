package com.criapix.volt.ui

import com.criapix.volt.drums.Pattern
import com.criapix.volt.drums.Step
import com.criapix.volt.drums.Track
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class VisibleRowsTest {
  private fun track(voice: Int, vararg on: Int, length: Int = 16) =
    Track(voice, length = length, steps = List(Pattern.MAX_STEPS) { Step(on = it in on) })

  @Test fun allRowsWhenTheyFit() {
    val r = DrumUi.visibleRows(0, 10, setOf(1), selected = 0, pinned = emptySet(), fit = 10)
    assertEquals((0..9).toList(), r.tracks)
    assertFalse(r.add)
  }

  @Test fun onlyRowsWithNotesWhenTheyDoNotFit() {
    val r = DrumUi.visibleRows(0, 10, setOf(6, 0, 1), selected = 0, pinned = emptySet(), fit = 8)
    assertEquals(listOf(0, 1, 6), r.tracks)
    assertTrue(r.add)
  }

  @Test fun selectedAndPinnedTracksStay() {
    val r = DrumUi.visibleRows(0, 10, setOf(0), selected = 4, pinned = setOf(8), fit = 6)
    assertEquals(listOf(0, 4, 8), r.tracks)
  }

  @Test fun emptyPatternShowsTheFirstTrack() {
    val r = DrumUi.visibleRows(10, 6, emptySet(), selected = 2, pinned = emptySet(), fit = 4)  // selected is a drum, out of range
    assertEquals(listOf(10), r.tracks)
    assertTrue(r.add)
  }

  @Test fun neverMoreThanFitMinusOneAndSelectedFirst() {
    val r = DrumUi.visibleRows(0, 10, (0..9).toSet(), selected = 9, pinned = emptySet(), fit = 5)
    assertEquals(4, r.tracks.size)
    assertTrue(9 in r.tracks)
    assertEquals(listOf(0, 1, 2, 9), r.tracks)
  }

  @Test fun tinyAreaStillShowsOneRow() {
    assertEquals(1, DrumUi.rowsThatFit(10f))
    assertEquals(8, DrumUi.rowsThatFit(180f))
    val r = DrumUi.visibleRows(0, 10, setOf(3, 5), selected = 5, pinned = emptySet(), fit = 1)
    assertEquals(listOf(5), r.tracks)
  }

  @Test fun notesAreCountedInsideEachTrackLength() {
    val p = Pattern(length = 16, tracks = listOf(track(0, 0, 4), track(1, 12, length = 8), track(2), track(11, 3)))
    assertEquals(setOf(0), DrumUi.tracksWithNotes(p, 0, 10))
    assertEquals(setOf(11), DrumUi.tracksWithNotes(p, 10, 6))
  }

  @Test fun hiddenTracksForThePlusRow() {
    assertEquals(listOf(11, 12, 14, 15), DrumUi.hiddenTracks(10, 6, listOf(10, 13)))
  }

  @Test fun trackAtMapsYThroughTheShownList() {
    val shown = listOf(0, 4, 8)
    assertEquals(0, DrumUi.trackAt(0f, 25f, shown))
    assertEquals(4, DrumUi.trackAt(25f, 25f, shown))
    assertEquals(8, DrumUi.trackAt(74f, 25f, shown))
    assertNull(DrumUi.trackAt(75f, 25f, shown))   // below the last row (the "+ trilha" row is not a track)
    assertNull(DrumUi.trackAt(-1f, 25f, shown))
    assertNull(DrumUi.trackAt(10f, 25f, emptyList()))
  }

  @Test fun barLayoutTightensOnThePhone() {
    val phone = DrumUi.barLayout(800, tablet = false)
    assertEquals("⚙", phone.ajustar)
    assertEquals(54, phone.swingDp); assertEquals(54, phone.passosDp); assertEquals(42, phone.recDp); assertEquals(4, phone.gapDp)
    val tablet = DrumUi.barLayout(1280, tablet = true)
    assertEquals("AJUSTAR KIT", tablet.ajustar)
    assertEquals(62, tablet.swingDp); assertEquals(58, tablet.passosDp); assertEquals(46, tablet.recDp); assertEquals(6, tablet.gapDp)
  }
}
