package com.criapix.volt.ui

import androidx.compose.foundation.layout.Box
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import com.criapix.volt.accomp.AccompState
import com.criapix.volt.drums.DrumState
import com.criapix.volt.mix.MixState

/** What a live card shows, already decided (pure, so it is tested). */
data class CardText(val title: String, val value: String, val dim: Boolean = false, val warn: String? = null)

/**
 * The live cards column (ui-reorg design 3.3): SOM, RITMO, ACOMP and MIX, each with its state, a level bar and the
 * gestures of [CardGesture] (tap opens [open], vertical drag sets the bus volume, long press mutes it).
 * [narrow] is true while a module is open on a phone: the cards show only the title and the value.
 * Contract owned by the spine; front F-CARDS fills the body and `LiveCardsUi`.
 */
@Composable
fun LiveCards(
  open: Module, onOpen: (Module) -> Unit,
  presetName: String, presetDirty: Boolean, fm: Boolean,
  drums: DrumState, accomp: AccompState?, mix: MixState?,
  voices: Int, voiceLimit: Int, narrow: Boolean, tablet: Boolean,
  onStep: () -> Unit, modifier: Modifier = Modifier,
) {
  Box(modifier)
}
