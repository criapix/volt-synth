package com.criapix.volt.drums

import org.junit.Assert.assertEquals
import org.junit.Test

class QuantizeTest {
  @Test fun earlyPhaseStaysOnTheCurrentStep() = assertEquals(5, quantize(5, 0.2f, 16))
  @Test fun halfPhaseRoundsUp() = assertEquals(6, quantize(5, 0.5f, 16))
  @Test fun latePhaseRoundsUp() = assertEquals(6, quantize(5, 0.99f, 16))
  @Test fun wrapsAtTheTrackLength() {
    assertEquals(0, quantize(15, 0.7f, 16))
    assertEquals(0, quantize(11, 0.5f, 12))
    assertEquals(3, quantize(35, 0.1f, 16))  // global step counts past the bar
    assertEquals(4, quantize(19, 0.5f, 16))
  }
  @Test fun aTrackOfLengthOneIsAlwaysStepZero() = assertEquals(0, quantize(9, 0.9f, 1))
  @Test fun negativeGlobalStepStaysInRange() = assertEquals(15, quantize(-1, 0f, 16))
}
