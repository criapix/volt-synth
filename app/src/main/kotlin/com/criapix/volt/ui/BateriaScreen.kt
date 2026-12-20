package com.criapix.volt.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.drums.DrumState
import com.criapix.volt.drums.DrumTracks
import com.criapix.volt.drums.EngineView
import com.criapix.volt.drums.Pattern
import com.criapix.volt.drums.Track
import kotlin.math.min
import kotlin.math.roundToInt

private val EMPTY_CELL = Color(0xFF1F2329)
private val EMPTY_BEAT = Color(0xFF2A2F37)

/** The BATERIA screen: kit and transport on top, the 12-track step grid on the left, the 12 pads on the right. */
@Composable
fun BateriaScreen(drums: DrumState, onStep: () -> Unit) {
  var editor by rememberSaveable { mutableStateOf(-1) }  // track whose piece editor is open
  var kitCard by rememberSaveable { mutableStateOf(false) }
  var picker by remember { mutableStateOf(false) }
  var patterns by remember { mutableStateOf(false) }
  var bpmDialog by remember { mutableStateOf(false) }
  var detail by remember { mutableStateOf<Pair<Int, Int>?>(null) }

  Column(Modifier.fillMaxSize().padding(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
    TopRow(drums, onStep, onKit = { picker = true }, onKitCard = { kitCard = true }, onPatterns = { patterns = true }, onBpm = { bpmDialog = true })
    Row(Modifier.weight(1f).fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
      StepGrid(
        drums, onStep, onDetail = { t, s -> drums.selectTrack(t); detail = t to s },
        onEditor = { drums.selectTrack(it); editor = it }, modifier = Modifier.weight(1f).fillMaxHeight(),
      )
      PadArea(drums, Modifier.width(236.dp).fillMaxHeight())
    }
  }
  if (picker) KitPickerDialog(drums, onClose = { picker = false })
  if (kitCard) KitCardDialog(drums, onStep, onClose = { kitCard = false })
  if (patterns) PatternDialog(drums, onClose = { patterns = false })
  if (bpmDialog) BpmDialog(drums, onClose = { bpmDialog = false })
  if (editor >= 0) PieceEditorDialog(drums, editor, onStep, onClose = { editor = -1 })
  detail?.let { (t, s) -> StepDetailDialog(drums, t, s, onClose = { detail = null }) }
}

@Composable
private fun TopRow(drums: DrumState, onStep: () -> Unit, onKit: () -> Unit, onKitCard: () -> Unit, onPatterns: () -> Unit, onBpm: () -> Unit) {
  val kit by drums.kit.collectAsStateWithLifecycle()
  val dirty by drums.kitDirty.collectAsStateWithLifecycle()
  val pattern by drums.pattern.collectAsStateWithLifecycle()
  val idx by drums.patternIndex.collectAsStateWithLifecycle()
  val rec by drums.rec.collectAsStateWithLifecycle()
  val triplets = pattern.stepsPerBeat == 3
  Row(Modifier.fillMaxWidth().height(40.dp), horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
    Column(
      Modifier.weight(1f).height(38.dp).background(VoltColors.raised, RoundedCornerShape(8.dp)).clickable(onClick = onKit).padding(horizontal = 9.dp),
      verticalArrangement = Arrangement.Center,
    ) {
      Text("KIT", fontSize = 8.sp, lineHeight = 10.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.4.sp, color = VoltColors.dim)
      Row(verticalAlignment = Alignment.CenterVertically) {
        Text(kit?.name ?: "—", fontSize = 14.sp, lineHeight = 17.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
        if (dirty) Text("  •", fontSize = 12.sp, color = VoltColors.accent)
      }
    }
    DrumButton("AJUSTAR KIT", onClick = onKitCard)
    DrumButton("◀", width = 34.dp, onClick = { drums.selectPattern(idx - 1); onStep() })
    DrumButton("PADRÃO ${DrumUi.patternLabel(idx)}", width = 88.dp, onClick = onPatterns)
    DrumButton("▶", width = 34.dp, onClick = { drums.selectPattern(idx + 1); onStep() })
    BpmControl(drums, onTap = onBpm)
    DragValueBox(
      "SWING", "${pattern.swing} %", start = { drums.pattern.value.swing.toFloat() }, min = 50f, max = 75f, dpPerUnit = 6f,
      onValue = { drums.setSwing(it.toInt()) }, onTap = { drums.setSwing(50) }, dim = triplets, width = 62.dp,
    )
    // Bar length; drag for any value 1..64, tap to step through 16, 32 and 64.
    DragValueBox(
      "PASSOS", "${pattern.length}", start = { drums.pattern.value.length.toFloat() }, min = 1f, max = 64f, dpPerUnit = 4f,
      onValue = { drums.setPatternLength(it.roundToInt()) },
      onTap = { val l = drums.pattern.value.length; drums.setPatternLength(if (l < 16) 16 else if (l < 32) 32 else if (l < 64) 64 else 16) },
      width = 58.dp,
    )
    SegmentSwitch(listOf("16", "12"), if (triplets) 1 else 0, listOf(VoltColors.text, VoltColors.text)) { drums.setStepsPerBeat(if (it == 1) 3 else 4); onStep() }
    PlayButton(drums, onStep)
    DrumButton(
      "REC", width = 46.dp, fill = if (rec) VoltColors.danger else VoltColors.raised, color = if (rec) Color.Black else VoltColors.danger,
      onClick = { drums.setRec(!rec); onStep() },
    )
  }
}

/** Track names with M and S on the left, the step grid (one canvas) on the right. */
@Composable
private fun StepGrid(
  drums: DrumState, onStep: () -> Unit, onDetail: (Int, Int) -> Unit, onEditor: (Int) -> Unit, modifier: Modifier,
) {
  val pattern by drums.pattern.collectAsStateWithLifecycle()
  val selected by drums.selectedTrack.collectAsStateWithLifecycle()
  val frame = LocalFrame.current
  val currentPattern by rememberUpdatedState(pattern)
  val currentStep by rememberUpdatedState(onStep)
  val currentDetail by rememberUpdatedState(onDetail)
  val byVoice = remember(pattern) { Array(DrumTracks.COUNT) { v -> pattern.tracks.firstOrNull { it.voice == v } } }

  Row(modifier.background(VoltColors.panel, RoundedCornerShape(10.dp)).padding(4.dp), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
    Column(Modifier.width(92.dp).fillMaxHeight()) {
      for (t in 0 until DrumTracks.COUNT) {
        val tr = byVoice[t]
        val hue = Hues.drum(t)
        Row(Modifier.weight(1f).fillMaxWidth().padding(vertical = 0.75.dp), horizontalArrangement = Arrangement.spacedBy(2.dp), verticalAlignment = Alignment.CenterVertically) {
          Box(
            Modifier.weight(1f).fillMaxHeight().background(if (t == selected) Hues.mix(VoltColors.panel, hue, 0.25f) else Color.Transparent, RoundedCornerShape(4.dp))
              .pointerInput(t) { detectTapGestures(onTap = { drums.selectTrack(t) }, onLongPress = { onEditor(t) }) },
            contentAlignment = Alignment.CenterStart,
          ) { Text(DrumTracks.SHORT[t], fontSize = 10.sp, lineHeight = 12.sp, fontWeight = FontWeight.Bold, color = hue, modifier = Modifier.padding(start = 3.dp), maxLines = 1) }
          MiniToggle("M", tr?.mute == true, VoltColors.danger) { drums.setMute(t, !(tr?.mute ?: false)); onStep() }
          MiniToggle("S", tr?.solo == true, VoltColors.accent2) { drums.setSolo(t, !(tr?.solo ?: false)); onStep() }
        }
      }
    }
    Canvas(
      Modifier.weight(1f).fillMaxHeight().pointerInput(Unit) {
        awaitEachGesture {
          val down = awaitFirstDown(requireUnconsumed = false)
          val pat = currentPattern
          val cellW = size.width.toFloat() / pat.length
          val rowH = size.height.toFloat() / DrumTracks.COUNT
          fun cellAt(x: Float, y: Float): Pair<Int, Int>? {
            val r = DrumUi.rowAt(y, rowH) ?: return null
            val len = min(currentPattern.tracks.firstOrNull { it.voice == r }?.length ?: 0, currentPattern.length)
            val s = DrumUi.stepAt(x, cellW, len) ?: return null
            return r to s
          }
          val first = cellAt(down.position.x, down.position.y) ?: return@awaitEachGesture
          down.consume()
          // Still: long press opens the step detail. Moving: paints. Lifting early: toggles.
          var outcome = 0  // 1 up, 2 moved
          val held = withTimeoutOrNull(viewConfiguration.longPressTimeoutMillis) {
            while (true) {
              val ev = awaitPointerEvent()
              val c = ev.changes.firstOrNull { it.id == down.id } ?: return@withTimeoutOrNull
              if (!c.pressed) { outcome = 1; return@withTimeoutOrNull }
              if ((c.position - down.position).getDistance() > viewConfiguration.touchSlop) { outcome = 2; return@withTimeoutOrNull }
            }
          }
          if (held == null && outcome == 0) {  // timed out: long press
            currentDetail(first.first, first.second)
            while (true) {
              val ev = awaitPointerEvent()
              val c = ev.changes.firstOrNull { it.id == down.id } ?: break
              c.consume()
              if (!c.pressed) break
            }
            return@awaitEachGesture
          }
          if (outcome == 1) { drums.toggleStep(first.first, first.second); currentStep(); return@awaitEachGesture }
          // Painting: every cell the finger crosses takes the opposite of what the first cell was.
          val on = !(currentPattern.tracks.firstOrNull { it.voice == first.first }?.steps?.getOrNull(first.second)?.on ?: false)
          var last = first
          drums.setStepOn(first.first, first.second, on)
          while (true) {
            val ev = awaitPointerEvent()
            val c = ev.changes.firstOrNull { it.id == down.id } ?: break
            if (!c.pressed) break
            c.consume()
            val cell = cellAt(c.position.x, c.position.y)
            if (cell != null && cell != last) { last = cell; drums.setStepOn(cell.first, cell.second, on) }
          }
          currentStep()
        }
      },
    ) {
      frame?.value  // repaints every frame: the current step moves with the engine
      drawGrid(pattern, drums.view.value, selected, byVoice)
    }
  }
}

@Composable
private fun MiniToggle(text: String, on: Boolean, hue: Color, onClick: () -> Unit) {
  Box(
    Modifier.width(22.dp).fillMaxHeight().padding(vertical = 1.dp).background(if (on) hue else VoltColors.raised, RoundedCornerShape(4.dp)).clickable(onClick = onClick),
    contentAlignment = Alignment.Center,
  ) { Text(text, fontSize = 10.sp, lineHeight = 12.sp, fontWeight = FontWeight.Bold, color = if (on) Color.Black else VoltColors.dim) }
}

private fun DrawScope.drawGrid(pattern: Pattern, view: EngineView, selected: Int, byVoice: Array<Track?>) {
  val cols = pattern.length
  val cellW = size.width / cols
  val rowH = size.height / DrumTracks.COUNT
  val gap = 1.5.dp.toPx()
  val corner = CornerRadius(3.dp.toPx())
  val anySolo = pattern.tracks.any { it.solo }
  for (r in 0 until DrumTracks.COUNT) {
    val t = byVoice[r] ?: continue
    val hue = Hues.drum(r)
    val silent = t.mute || (anySolo && !t.solo)
    val len = min(t.length, cols)
    val current = view.steps[r]
    val y = r * rowH + gap / 2
    val ch = rowH - gap
    for (s in 0 until cols) {
      val x = s * cellW + gap / 2
      val cw = cellW - gap
      if (s >= len) { drawRoundRect(EMPTY_CELL.copy(alpha = 0.35f), Offset(x, y), Size(cw, ch), corner); continue }
      drawRoundRect(if (s % pattern.stepsPerBeat == 0) EMPTY_BEAT else EMPTY_CELL, Offset(x, y), Size(cw, ch), corner)
      val st = t.steps[s]
      if (st.on) {
        val dx = DrumUi.microShift(st.micro, cellW)
        var a = DrumUi.stepAlpha(st.velocity)
        if (st.accent) a = min(1f, a + 0.25f)
        if (silent) a *= 0.35f
        val body = if (st.accent) Hues.mix(hue, Color.White, 0.3f) else hue
        drawRoundRect(body.copy(alpha = a), Offset(x + dx, y), Size(cw, ch), corner)
        if (st.accent) drawRect(Color.White.copy(alpha = 0.9f), Offset(x + dx + 2f, y), Size(cw - 4f, 2.dp.toPx()))
        for (k in 1 until st.ratchet) {
          val rx = x + dx + cw * k / st.ratchet
          drawLine(Color.Black.copy(alpha = 0.55f), Offset(rx, y + 2f), Offset(rx, y + ch - 2f), 1.5f)
        }
        if (st.flam) drawCircle(Color.White, 2.dp.toPx(), Offset(x + dx + 4.dp.toPx(), y + ch / 2))
        if (st.probability < 100) drawRect(Color.White.copy(alpha = 0.85f), Offset(x + dx, y + ch - 2.dp.toPx()), Size(cw * st.probability / 100f, 2.dp.toPx()))
      }
      if (s == current) {
        if (st.on && !silent) drawRoundRect(Color.White.copy(alpha = 0.35f * (1f - view.phase)), Offset(x, y), Size(cw, ch), corner)
        drawRoundRect(Color.White, Offset(x, y), Size(cw, ch), corner, style = Stroke(1.5.dp.toPx()))
      }
    }
  }
}

/** The 12 pads (2 rows of 6): the height of the touch sets the velocity; each glows with its voice and flashes on every hit. */
@Composable
private fun PadArea(drums: DrumState, modifier: Modifier) {
  val frame = LocalFrame.current
  val selected by drums.selectedTrack.collectAsStateWithLifecycle()
  val flash = remember { FloatArray(DrumTracks.COUNT) }
  val seen = remember { IntArray(DrumTracks.COUNT) { Int.MIN_VALUE } }
  var pressed by remember { mutableStateOf(emptySet<Int>()) }
  Box(modifier.background(VoltColors.panel, RoundedCornerShape(10.dp)).padding(3.dp)) {
    Canvas(
      Modifier.fillMaxSize().pointerInput(Unit) {
        val down = HashMap<PointerId, Int>()
        try {
          awaitPointerEventScope {
            while (true) {
              val ev = awaitPointerEvent()
              for (c in ev.changes) {
                if (c.pressed && c.id !in down) {
                  val w = size.width.toFloat(); val h = size.height.toFloat()
                  val t = DrumUi.padAt(c.position.x, c.position.y, w, h)
                  if (t != null) {
                    down[c.id] = t
                    val padH = h / DrumUi.PAD_ROWS
                    drums.selectTrack(t)
                    drums.pad(t, DrumUi.padVelocity(c.position.y - (t / DrumUi.PAD_COLS) * padH, padH))
                  }
                } else if (!c.pressed) down.remove(c.id)
                c.consume()
              }
              pressed = down.values.toSet()
            }
          }
        } finally { pressed = emptySet() }
      },
    ) {
      frame?.value
      val v = drums.view.value
      val pw = size.width / DrumUi.PAD_COLS
      val ph = size.height / DrumUi.PAD_ROWS
      val gap = 2.dp.toPx()
      for (t in 0 until DrumTracks.COUNT) {
        flash[t] = DrumUi.flashNext(flash[t], seen[t] != Int.MIN_VALUE && v.hits[t] != seen[t])
        seen[t] = v.hits[t]
        val hue = Hues.drum(t)
        val glow = (v.levels[t] * 1.5f).coerceIn(0f, 1f)
        val lit = if (t in pressed) 1f else maxOf(flash[t], glow * 0.7f)
        val x = (t % DrumUi.PAD_COLS) * pw + gap
        val y = (t / DrumUi.PAD_COLS) * ph + gap
        val sz = Size(pw - 2 * gap, ph - 2 * gap)
        val corner = CornerRadius(8.dp.toPx())
        drawRoundRect(Hues.mix(Hues.mix(VoltColors.raised, hue, 0.12f), hue, lit * 0.85f), Offset(x, y), sz, corner)
        if (t == selected) drawRoundRect(hue, Offset(x, y), sz, corner, style = Stroke(2.dp.toPx()))
      }
    }
    // Names sit over the canvas as plain text, so they do not repaint with the frame.
    Column(Modifier.fillMaxSize()) {
      for (row in 0 until DrumUi.PAD_ROWS) {
        Row(Modifier.weight(1f).fillMaxWidth()) {
          for (col in 0 until DrumUi.PAD_COLS) {
            val t = row * DrumUi.PAD_COLS + col
            Box(Modifier.weight(1f).fillMaxHeight(), contentAlignment = Alignment.BottomCenter) {
              Text(
                DrumTracks.SHORT[t], fontSize = 8.sp, lineHeight = 10.sp, fontWeight = FontWeight.Bold, textAlign = TextAlign.Center,
                color = VoltColors.text, maxLines = 1, softWrap = false, modifier = Modifier.padding(bottom = 4.dp),
              )
            }
          }
        }
      }
    }
  }
}
