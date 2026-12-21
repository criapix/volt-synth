package com.criapix.volt.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.accomp.AccompState
import com.criapix.volt.drums.DrumState
import com.criapix.volt.state.SynthState

private val NO_MODE = kotlinx.coroutines.flow.MutableStateFlow(0)

/** The pure rules of the deck (ui-reorg design 3.4), tested in DeckUiTest. */
object DeckUi {
  /** One notch of height per this many dp of drag on the grip. */
  const val NOTCH_DP = 40f

  /** Notches covered by a drag of [dyDp] (down positive): up gives negative, which grows the deck. Truncates toward zero. */
  fun notches(dyDp: Float): Int = (dyDp / NOTCH_DP).toInt()

  /** The text of the rhythm button: the loaded rhythm or the invitation to pick one. */
  fun rhythmLabel(name: String?): String = if (name.isNullOrEmpty()) "escolha um ritmo" else name

  /** What the arranger row shows at [h]: the rhythm button, the arranger and accompaniment buttons, the ⌨ shortcut. */
  data class RowShows(val name: Boolean, val buttons: Boolean, val keysShortcut: Boolean)

  fun rowShows(h: DeckHeight, hasRitmo: Boolean): RowShows {
    val min = h == DeckHeight.MINIMO
    // Without a rhythm only the invitation is left, and in MÍNIMO not even that (just the way back to the keys).
    return RowShows(name = !min, buttons = hasRitmo, keysShortcut = min)
  }

  /** The velocity of a key touch: [fixed] when the keyboard is too short to read the touch height, else from [y] of [h]. */
  fun velocity(fixed: Float?, y: Float, h: Float): Float = fixed ?: KeyboardLayout.velocity(y, h)
}

private val DECK_BG = Color(0xFF13141B)
private val DECK_BORDER = Color(0xFF262833)

/**
 * The deck under every screen (ui-reorg design 3.4): the grip, the arranger row (rhythm, arranger buttons, accompaniment
 * mode and chord) and, by [height], the performance buttons, bend, modulation and the keyboard.
 * [layout] gives the sizes; on a tablet the height is always CHEIO and there is no grip. The play button lives in the top bar.
 */
@Composable
fun Deck(
  height: DeckHeight, layout: ShellLayout, onHeight: (DeckHeight) -> Unit,
  state: SynthState, drums: DrumState, accomp: AccompState?,
  base: Int, onBase: (Int) -> Unit, sustain: Boolean, onSustain: (Boolean) -> Unit,
  onStep: () -> Unit, modifier: Modifier = Modifier,
) {
  val h = layout.effective(height)
  val ritmo by drums.ritmo.collectAsStateWithLifecycle()
  val accMode by (accomp?.mode ?: NO_MODE).collectAsStateWithLifecycle()
  val accSplit by (accomp?.split ?: NO_MODE).collectAsStateWithLifecycle()
  var picker by remember { mutableStateOf(false) }
  Column(
    modifier.fillMaxWidth().height(layout.deckDp(h).dp).background(DECK_BG)
      .drawBehind { drawRect(DECK_BORDER, Offset.Zero, Size(size.width, 1.dp.toPx())) },
  ) {
    if (!layout.tablet) DeckGrip(height, onHeight)
    Column(Modifier.fillMaxWidth().padding(start = 8.dp, end = 8.dp, top = 5.dp, bottom = 5.dp)) {
      ArrangerRow(h, layout, ritmo?.name, hasRitmo = ritmo != null, drums, accomp, onPicker = { picker = true }, onKeys = { onHeight(DeckHeight.CHEIO) }, onStep)
      when (h) {
        DeckHeight.CHEIO -> Row(Modifier.padding(top = 4.dp).fillMaxWidth().height(layout.keysFullDp.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
          PerfBlock(state, base, onBase, sustain, onSustain, onStep, layout.tablet)
          Row(Modifier.fillMaxHeight(), horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            val w = if (layout.tablet) 34.dp else 28.dp
            WheelStrip(true, state, Modifier.width(w).fillMaxHeight())
            WheelStrip(false, state, Modifier.width(w).fillMaxHeight())
          }
          PerformanceKeyboard(
            state, base, dark = true, modifier = Modifier.weight(1f).fillMaxHeight().clip(RoundedCornerShape(10.dp)),
            split = AccompUi.keyboardSplit(accMode, accSplit),
          )
        }
        DeckHeight.COMPACTO -> Row(Modifier.padding(top = 4.dp).fillMaxWidth().height(layout.keysCompactDp.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
          Row(Modifier.width(104.dp).fillMaxHeight(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            PerfButton("OIT −", false, Hues.mixer, Modifier.weight(1f).fillMaxHeight()) { if (base > 24) onBase(base - 12); onStep() }
            PerfButton("OIT +", false, Hues.mixer, Modifier.weight(1f).fillMaxHeight()) { if (base < 84) onBase(base + 12); onStep() }
          }
          PerformanceKeyboard(
            state, base, dark = true, modifier = Modifier.weight(1f).fillMaxHeight().clip(RoundedCornerShape(8.dp)),
            split = AccompUi.keyboardSplit(accMode, accSplit), fixedVelocity = 0.8f,
          )
        }
        DeckHeight.MINIMO -> Unit
      }
    }
  }
  if (picker) RitmoPickerDialog(drums, onClose = { picker = false })
}

/** The 12 dp strip on top of the deck (phone only): a tap goes to the next height, a vertical drag moves by notches. */
@Composable
private fun DeckGrip(height: DeckHeight, onHeight: (DeckHeight) -> Unit) {
  val cur by rememberUpdatedState(height)
  val set by rememberUpdatedState(onHeight)
  Box(
    Modifier.fillMaxWidth().height(ShellLayout.GRIP_DP.dp)
      .pointerInput(Unit) { detectTapGestures { set(cur.next()) } }
      .pointerInput(Unit) {
        var total = 0f
        detectVerticalDragGestures(
          onDragStart = { total = 0f },
          onDragEnd = { val n = DeckUi.notches(total / density); if (n != 0) set(cur.dragged(n)) },
          onDragCancel = { total = 0f },
        ) { _, dy -> total += dy }
      },
    contentAlignment = Alignment.Center,
  ) {
    Box(Modifier.width(44.dp).height(4.dp).background(DECK_BORDER, RoundedCornerShape(2.dp)))
  }
}

/** The arranger row: rhythm ▾, the arranger buttons and the accompaniment bar; in MÍNIMO a ⌨ button at the end. */
@Composable
private fun ArrangerRow(
  h: DeckHeight, layout: ShellLayout, ritmoName: String?, hasRitmo: Boolean, drums: DrumState, accomp: AccompState?,
  onPicker: () -> Unit, onKeys: () -> Unit, onStep: () -> Unit,
) {
  val shows = DeckUi.rowShows(h, hasRitmo)
  val rowH = layout.rowDp.dp
  Row(Modifier.fillMaxWidth().height(rowH), horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
    if (shows.name) {
      Box(
        Modifier.then(if (shows.buttons) Modifier.width(if (accomp != null) 96.dp else 132.dp) else Modifier.weight(1f))
          .fillMaxHeight().background(VoltColors.raised, RoundedCornerShape(8.dp)).clickable(onClick = onPicker).padding(horizontal = 8.dp),
        contentAlignment = Alignment.CenterStart,
      ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
          Text(
            DeckUi.rhythmLabel(ritmoName), fontSize = 12.sp, lineHeight = 15.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis,
            color = if (hasRitmo) VoltColors.text else VoltColors.dim, modifier = Modifier.weight(1f, fill = false),
          )
          Text(" ▾", fontSize = 11.sp, color = VoltColors.dim)
        }
      }
    }
    if (shows.buttons) {
      ArrangerBar(drums, onStep, Modifier.weight(1f), height = rowH, compact = true)
      if (accomp != null) AccompBar(accomp, onStep, height = rowH, compact = true)
    } else if (!shows.name) Box(Modifier.weight(1f))
    if (shows.keysShortcut) {
      Box(
        Modifier.width(40.dp).fillMaxHeight().background(VoltColors.raised, RoundedCornerShape(8.dp)).clickable { onKeys(); onStep() },
        contentAlignment = Alignment.Center,
      ) { Text("⌨", fontSize = 15.sp, lineHeight = 18.sp, color = VoltColors.text) }
    }
  }
}

/** ARP / SEGURAR / OITAVA − / OITAVA +, as the old PALCO had them; wider on a tablet. */
@Composable
private fun PerfBlock(state: SynthState, base: Int, onBase: (Int) -> Unit, sustain: Boolean, onSustain: (Boolean) -> Unit, onStep: () -> Unit, tablet: Boolean) {
  val arpNorm by state.value(state.params["arp.on"]!!.id).collectAsStateWithLifecycle()
  Column(Modifier.width(if (tablet) 140.dp else 124.dp).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(6.dp)) {
    Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
      PerfButton("ARP", arpNorm >= 0.5f, Hues.arp, Modifier.weight(1f).fillMaxHeight(), led = { it.arpPulse }) {
        val p = state.params["arp.on"]!!; state.set(p.id, if (arpNorm >= 0.5f) 0f else 1f); onStep()
      }
      PerfButton("SEGURAR", sustain, Color(0xFFFFC66D), Modifier.weight(1f).fillMaxHeight()) { onSustain(!sustain); onStep() }
    }
    Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
      PerfButton("OITAVA −", false, Hues.mixer, Modifier.weight(1f).fillMaxHeight()) { if (base > 24) onBase(base - 12); onStep() }
      PerfButton("OITAVA +", false, Hues.mixer, Modifier.weight(1f).fillMaxHeight()) { if (base < 84) onBase(base + 12); onStep() }
    }
  }
}
