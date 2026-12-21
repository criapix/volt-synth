package com.criapix.volt.ui

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.criapix.volt.accomp.AccompState
import com.criapix.volt.drums.DrumState
import com.criapix.volt.state.SynthState

/**
 * The deck under every screen (ui-reorg design 3.4): the grip, the arranger row (rhythm, arranger buttons, accompaniment
 * mode and chord, play) and, by [height], the performance buttons, bend, modulation and the keyboard.
 * [layout] gives the sizes; on a tablet the height is always CHEIO and there is no grip.
 * Contract owned by the spine; front F-DECK fills the body.
 */
@Composable
fun Deck(
  height: DeckHeight, layout: ShellLayout, onHeight: (DeckHeight) -> Unit,
  state: SynthState, drums: DrumState, accomp: AccompState?,
  base: Int, onBase: (Int) -> Unit, sustain: Boolean, onSustain: (Boolean) -> Unit,
  onStep: () -> Unit, modifier: Modifier = Modifier,
) {
  Box(modifier.fillMaxWidth().height(layout.deckDp(layout.effective(height)).dp))
}
