package com.criapix.volt.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChange
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.Curve
import com.criapix.volt.drums.DrumState
import com.criapix.volt.midi.MidiAction
import com.criapix.volt.midi.Target
import kotlin.math.abs

/** A small button of the BATERIA screen. */
@Composable
fun DrumButton(
  text: String, modifier: Modifier = Modifier, fill: Color = VoltColors.raised, color: Color = VoltColors.text,
  width: Dp? = null, height: Dp = 36.dp, onClick: () -> Unit,
) {
  Box(
    modifier.height(height).let { if (width != null) it.width(width) else it }
      .background(fill, RoundedCornerShape(8.dp)).clickable(onClick = onClick).padding(horizontal = 9.dp),
    contentAlignment = Alignment.Center,
  ) { Text(text, fontSize = 11.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.4.sp, color = color, maxLines = 1, softWrap = false) }
}

/**
 * A readout you drag sideways to change (BPM, swing) and tap for something else. [start] reads the value when the
 * finger lands; [dpPerUnit] dp of travel move one unit; [onValue] gets whole numbers in [min]..[max].
 */
@Composable
fun DragValueBox(
  label: String, text: String, start: () -> Float, min: Float, max: Float, dpPerUnit: Float,
  onValue: (Float) -> Unit, onTap: () -> Unit, modifier: Modifier = Modifier, dim: Boolean = false, width: Dp = 76.dp,
) {
  val pxPerUnit = with(LocalDensity.current) { dpPerUnit.dp.toPx() }
  val currentStart by rememberUpdatedState(start)
  val currentValue by rememberUpdatedState(onValue)
  val currentTap by rememberUpdatedState(onTap)
  Column(
    modifier.width(width).height(36.dp).background(VoltColors.raised, RoundedCornerShape(8.dp))
      .pointerInput(pxPerUnit, min, max) {
        awaitEachGesture {
          val down = awaitFirstDown(requireUnconsumed = false)
          down.consume()
          val from = currentStart()
          var dx = 0f
          var moved = false
          var last = from
          while (true) {
            val ev = awaitPointerEvent()
            val c = ev.changes.firstOrNull { it.id == down.id } ?: break
            if (!c.pressed) break
            dx += c.positionChange().x
            c.consume()
            if (abs(dx) > viewConfiguration.touchSlop) moved = true
            if (moved) {
              val v = DrumUi.dragValue(from, dx, pxPerUnit, min, max)
              if (v != last) { last = v; currentValue(v) }
            }
          }
          if (!moved) currentTap()
        }
      },
    horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.Center,
  ) {
    Text(label, fontSize = 8.sp, lineHeight = 10.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.4.sp, color = VoltColors.dim, maxLines = 1)
    Text(text, fontSize = 13.sp, lineHeight = 15.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace, color = if (dim) VoltColors.dim else VoltColors.text, maxLines = 1)
  }
}

/** The tempo readout: drag to change, tap to type. */
@Composable
fun BpmControl(drums: DrumState, onTap: () -> Unit, modifier: Modifier = Modifier) {
  val bpm by drums.bpm.collectAsStateWithLifecycle()
  DragValueBox(
    "BPM", bpm.toInt().toString(), start = { drums.bpm.value }, min = DrumState.MIN_BPM, max = DrumState.MAX_BPM,
    dpPerUnit = 3f, onValue = { drums.setBpm(it) }, onTap = onTap, modifier = modifier, width = 58.dp,
  )
}

/** The play/stop button. */
@Composable
fun PlayButton(drums: DrumState, onStep: () -> Unit, modifier: Modifier = Modifier, height: Dp = 36.dp) {
  val playing by drums.playing.collectAsStateWithLifecycle()
  // One button, two MIDI actions: the one it would do now.
  LearnTarget(Target.Action(if (playing) MidiAction.DRUM_STOP else MidiAction.DRUM_PLAY), modifier) {
    DrumButton(
      if (playing) "■" else "▶", fill = if (playing) VoltColors.accent else VoltColors.raised,
      // Stopped, the ▶ wears the RITMO hue so it never reads as the preset box's "next" arrow beside it.
      color = if (playing) Color.Black else ModuleHues.RITMO, width = 38.dp, height = height,
      onClick = { drums.setPlaying(!playing); onStep() },
    )
  }
}

/**
 * The compact drum transport: play/stop and BPM. [full] false (the synth screens' top bar,
 * where the preset name needs the room) shows only play/stop.
 */
@Composable
fun DrumTransport(drums: DrumState, onStep: () -> Unit, full: Boolean = true) {
  var bpmDialog by remember { mutableStateOf(false) }
  Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
    PlayButton(drums, onStep, height = 34.dp)
    if (full) BpmControl(drums, onTap = { bpmDialog = true })
  }
  if (bpmDialog) BpmDialog(drums, onClose = { bpmDialog = false })
}

/** A knob bound to one parameter of the drum table. */
@Composable
fun DrumKnob(
  drums: DrumState, id: Int, label: String, size: Dp, onStep: () -> Unit, hue: Color,
  bipolar: Boolean = false, minWidth: Dp = 0.dp,
) {
  val p = drums.params.all[id]
  val norm by drums.value(id).collectAsStateWithLifecycle()
  KnobCore(
    norm = norm, label = label, text = DrumUi.format(p, p.toReal(norm)), size = size,
    steps = if (p.curve == Curve.STEP) (p.max - p.min).toInt() else 0,
    startNorm = { drums.norm(id) }, onSet = { drums.set(id, it) }, onStep = onStep,
    minWidth = minWidth, bipolar = bipolar, hue = hue,
    onReset = { drums.set(id, p.toNorm(p.def)) },
  )
}

/** An on/off drum parameter (era, gate, compressor) as a labelled button. */
@Composable
fun DrumToggle(drums: DrumState, id: Int, label: String, hue: Color, onStep: () -> Unit, modifier: Modifier = Modifier) {
  val p = drums.params.all[id]
  val norm by drums.value(id).collectAsStateWithLifecycle()
  val on = p.toReal(norm) >= 0.5f
  Column(modifier.width(64.dp), horizontalAlignment = Alignment.CenterHorizontally) {
    Text(label.uppercase(), fontSize = 9.sp, lineHeight = 11.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.4.sp, color = VoltColors.dim, maxLines = 1)
    Box(
      Modifier.fillMaxWidth().height(30.dp).background(if (on) hue else VoltColors.raised, RoundedCornerShape(8.dp))
        .clickable { drums.set(id, if (on) 0f else 1f); onStep() },
      contentAlignment = Alignment.Center,
    ) { Text(if (on) "LIG." else "DESL.", fontSize = 11.sp, lineHeight = 13.sp, fontWeight = FontWeight.Bold, color = if (on) Color.Black else VoltColors.dim) }
  }
}
