package com.criapix.volt.ui

import com.criapix.volt.mix.MixBus
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class MixUiTest {
  @Test fun x_maps_to_position_with_the_thumb_padding() {
    assertEquals(0f, MixUi.posAt(0f, 200f, 10f), 0f)       // before the groove: clamped
    assertEquals(0f, MixUi.posAt(10f, 200f, 10f), 0f)
    assertEquals(0.5f, MixUi.posAt(100f, 200f, 10f), 0.001f)
    assertEquals(1f, MixUi.posAt(190f, 200f, 10f), 0f)
    assertEquals(1f, MixUi.posAt(500f, 200f, 10f), 0f)
  }

  @Test fun x_math_survives_a_degenerate_width() {
    assertEquals(0f, MixUi.posAt(5f, 0f, 10f), 0f)
  }

  @Test fun position_to_x_is_the_inverse() {
    for (p in listOf(0f, 0.25f, 0.78f, 1f)) {
      val x = MixUi.xOf(p, 300f, 9f)
      assertEquals(p, MixUi.posAt(x, 300f, 9f), 0.001f)
    }
  }

  @Test fun rows_are_buses_then_a_divider_then_layers() {
    val full = MixUi.rows(true)
    assertEquals(
      listOf(MixUi.Row.Bus(MixBus.SYNTH), MixUi.Row.Bus(MixBus.DRUMS), MixUi.Row.Bus(MixBus.ACCOMP), MixUi.Row.Divider, MixUi.Row.Layer(0), MixUi.Row.Layer(1), MixUi.Row.Layer(2)),
      full,
    )
    val bare = MixUi.rows(false)
    assertEquals(3, bare.size)
    assertTrue(bare.all { it is MixUi.Row.Bus })
  }

  @Test fun strip_height_grows_on_a_tablet_and_stays_touchable() {
    assertTrue(MixUi.stripDp(false) in 34f..40f)
    assertTrue(MixUi.stripDp(true) >= MixUi.stripDp(false))
  }

  @Test fun layers_reset_to_80_percent() {
    assertEquals(0.8f, MixUi.LAYER_RESET, 0f)
  }
}
