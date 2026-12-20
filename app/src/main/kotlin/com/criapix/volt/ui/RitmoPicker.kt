package com.criapix.volt.ui

import android.content.Context
import android.content.ContextWrapper
import android.content.Intent
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.waitForUpOrCancellation
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.rememberScrollState
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.drums.DrumState
import com.criapix.volt.drums.RitmoCategories
import com.criapix.volt.drums.RitmoRef

/** What a tap or a press on a card does; pure so it is tested: a press longer than the long-press time previews. */
object RitmoPickerUi {
  /** The rhythms of one tab, in the order [DrumState.ritmos] gave them. */
  fun inCategory(all: List<RitmoRef>, category: String): List<RitmoRef> =
    if (category == RitmoCategories.MINE) all.filter { it.isUser } else all.filter { !it.isUser && it.category == category }

  /** The tab to open first: the loaded rhythm's, else the first with rhythms, else the first. */
  fun firstTab(all: List<RitmoRef>, current: RitmoRef?): Int {
    val cats = RitmoCategories.ALL
    val cur = current?.let { c -> cats.indexOf(if (c.isUser) RitmoCategories.MINE else c.category) } ?: -1
    if (cur >= 0) return cur
    return cats.indexOfFirst { inCategory(all, it).isNotEmpty() }.coerceAtLeast(0)
  }

  /** "92 BPM · 4/4". */
  fun subtitle(r: RitmoRef): String = "${r.bpm.toInt()} BPM · ${r.meter}"
}

/**
 * The rhythm picker: a tab per category and a card per rhythm. Tap selects; holding a card plays part A as a preview
 * (it stops when the finger lifts). "Meus ritmos" renames, deletes, exports (share intent) and imports (pasted text).
 */
@Composable
fun RitmoPickerDialog(drums: DrumState, onClose: () -> Unit) {
  val current by drums.ritmoRef.collectAsStateWithLifecycle()
  var tick by remember { mutableIntStateOf(0) }
  val all = remember(current, tick) { drums.ritmos() }
  var tab by remember { mutableIntStateOf(RitmoPickerUi.firstTab(drums.ritmos(), drums.ritmoRef.value)) }
  var renaming by remember { mutableStateOf<RitmoRef?>(null) }
  var deleting by remember { mutableStateOf<RitmoRef?>(null) }
  var importing by remember { mutableStateOf(false) }
  val context = LocalContext.current
  // Closing in the middle of a preview must not leave the preview playing.
  DisposableEffect(Unit) { onDispose { drums.stopPreview() } }

  val category = RitmoCategories.ALL[tab]
  val list = RitmoPickerUi.inCategory(all, category)
  val mine = category == RitmoCategories.MINE

  Dialog(onDismissRequest = onClose, properties = DialogProperties(usePlatformDefaultWidth = false)) {
    Surface(Modifier.fillMaxWidth(0.97f).fillMaxHeight(0.92f), color = VoltColors.background, shape = RoundedCornerShape(12.dp)) {
      Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
          Text("Ritmos", fontSize = 18.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
          if (mine) TextButton(onClick = { importing = true }) { Text("Importar…") }
          TextButton(onClick = onClose) { Text("Fechar") }
        }
        Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
          RitmoCategories.ALL.forEachIndexed { i, c ->
            val on = i == tab
            Text(
              c, fontSize = 13.sp, color = if (on) Color.Black else VoltColors.text, maxLines = 1,
              modifier = Modifier.background(if (on) VoltColors.accent else VoltColors.raised, RoundedCornerShape(14.dp)).clickable { tab = i }.padding(horizontal = 12.dp, vertical = 6.dp),
            )
          }
        }
        if (list.isEmpty()) {
          Text(
            if (mine) "Nenhum ritmo seu ainda. Edite um ritmo da fábrica (a cópia nasce aqui) ou use Importar…" else "Nenhum ritmo nesta categoria.",
            fontSize = 13.sp, color = VoltColors.dim, modifier = Modifier.padding(top = 8.dp),
          )
        }
        LazyVerticalGrid(
          columns = GridCells.Adaptive(if (mine) 230.dp else 150.dp), modifier = Modifier.weight(1f).fillMaxWidth(),
          contentPadding = PaddingValues(bottom = 6.dp), horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp),
        ) {
          items(list, key = { it.id }) { r ->
            RitmoCard(
              r, on = r.id == current?.id,
              onTap = { if (drums.selectRitmo(r.id)) onClose() },
              onPreview = { drums.previewRitmo(r.id) }, onPreviewEnd = { drums.stopPreview() },
              onRename = { renaming = r }, onDelete = { deleting = r }, onExport = { share(context, r.name, drums.exportRitmo(r.id)) },
            )
          }
        }
        Text("Segure um card para ouvir a parte A. Ao tocar, o ritmo novo entra no próximo compasso.", fontSize = 11.sp, color = VoltColors.dim)
      }
    }
  }
  renaming?.let { r -> RenameRitmoDialog(r, onClose = { renaming = null }) { name -> drums.renameRitmo(r.id, name); tick++; renaming = null } }
  deleting?.let { r ->
    AlertDialog(
      onDismissRequest = { deleting = null },
      title = { Text("Apagar ritmo?") },
      text = { Text("“${r.name}” será apagado.") },
      confirmButton = { TextButton(onClick = { drums.deleteRitmo(r.id); tick++; deleting = null }) { Text("Apagar", color = VoltColors.danger) } },
      dismissButton = { TextButton(onClick = { deleting = null }) { Text("Cancelar") } },
    )
  }
  if (importing) ImportRitmoDialog(drums, onClose = { importing = false }) { tick++; tab = RitmoCategories.ALL.indexOf(RitmoCategories.MINE); importing = false }
}

@Composable
private fun RitmoCard(
  r: RitmoRef, on: Boolean, onTap: () -> Unit, onPreview: () -> Unit, onPreviewEnd: () -> Unit,
  onRename: () -> Unit, onDelete: () -> Unit, onExport: () -> Unit,
) {
  val tap by rememberUpdatedState(onTap)
  val preview by rememberUpdatedState(onPreview)
  val previewEnd by rememberUpdatedState(onPreviewEnd)
  val shape = RoundedCornerShape(10.dp)
  Column(
    Modifier.fillMaxWidth().background(if (on) Hues.mix(VoltColors.raised, VoltColors.accent, 0.3f) else VoltColors.raised, shape)
      .let { if (on) it.border(1.5.dp, VoltColors.accent, shape) else it }
      .pointerInput(r.id) {
        awaitEachGesture {
          awaitFirstDown(requireUnconsumed = false)
          var cancelled = false
          // Released inside the long-press time: a tap. Still down after it: a preview until the finger lifts.
          val quick = withTimeoutOrNull(viewConfiguration.longPressTimeoutMillis) {
            cancelled = waitForUpOrCancellation() == null
          }
          if (quick != null) { if (!cancelled) tap(); return@awaitEachGesture }
          preview()
          try { waitForUpOrCancellation() } finally { previewEnd() }
        }
      }
      .padding(horizontal = 10.dp, vertical = 8.dp),
    verticalArrangement = Arrangement.spacedBy(2.dp),
  ) {
    Text(r.name, fontSize = 14.sp, lineHeight = 17.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
    Text(RitmoPickerUi.subtitle(r), fontSize = 11.sp, lineHeight = 13.sp, color = VoltColors.dim, maxLines = 1)
    if (r.isUser) Row(Modifier.padding(top = 4.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
      CardAction("RENOMEAR", VoltColors.text, onRename)
      CardAction("EXPORTAR", VoltColors.accent2, onExport)
      CardAction("APAGAR", VoltColors.danger, onDelete)
    }
  }
}

@Composable
private fun CardAction(text: String, color: Color, onClick: () -> Unit) {
  Text(
    text, fontSize = 9.sp, lineHeight = 11.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.3.sp, color = color, maxLines = 1,
    modifier = Modifier.background(VoltColors.panel, RoundedCornerShape(6.dp)).clickable(onClick = onClick).padding(horizontal = 6.dp, vertical = 5.dp),
  )
}

@Composable
private fun RenameRitmoDialog(r: RitmoRef, onClose: () -> Unit, onName: (String) -> Unit) {
  var name by remember { mutableStateOf(r.name) }
  AlertDialog(
    onDismissRequest = onClose,
    title = { Text("Renomear ritmo") },
    text = { OutlinedTextField(name, { name = it.take(48) }, label = { Text("Nome") }, singleLine = true) },
    confirmButton = { TextButton(enabled = name.isNotBlank(), onClick = { onName(name.trim()) }) { Text("Salvar") } },
    dismissButton = { TextButton(onClick = onClose) { Text("Cancelar") } },
  )
}

/** Paste a rhythm in the text notation; the failure message (Portuguese, with the line) is shown in place. */
@Composable
private fun ImportRitmoDialog(drums: DrumState, onClose: () -> Unit, onDone: () -> Unit) {
  var text by remember { mutableStateOf("") }
  var error by remember { mutableStateOf<String?>(null) }
  AlertDialog(
    onDismissRequest = onClose,
    modifier = Modifier.fillMaxWidth(0.9f),
    properties = DialogProperties(usePlatformDefaultWidth = false),
    title = { Text("Importar ritmo") },
    text = {
      Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Text("Cole o texto do ritmo (o mesmo que Exportar gera).", fontSize = 12.sp, color = VoltColors.dim)
        OutlinedTextField(text, { text = it; error = null }, modifier = Modifier.fillMaxWidth().height(150.dp), label = { Text("Ritmo") })
        error?.let { Text(it, fontSize = 12.sp, color = VoltColors.danger) }
      }
    },
    confirmButton = {
      TextButton(enabled = text.isNotBlank(), onClick = {
        val r = drums.importRitmo(text)
        if (r.isSuccess) onDone() else error = r.exceptionOrNull()?.message ?: "Não foi possível importar."
      }) { Text("Importar") }
    },
    dismissButton = { TextButton(onClick = onClose) { Text("Cancelar") } },
  )
}

/** Shares [text] through the Android share sheet. */
private fun share(context: Context, title: String, text: String) {
  if (text.isBlank()) return
  val send = Intent(Intent.ACTION_SEND).apply {
    type = "text/plain"
    putExtra(Intent.EXTRA_SUBJECT, title)
    putExtra(Intent.EXTRA_TEXT, text)
  }
  val chooser = Intent.createChooser(send, "Exportar ritmo")
  if (context.activity() == null) chooser.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
  runCatching { context.startActivity(chooser) }
}

private fun Context.activity(): android.app.Activity? {
  var c: Context? = this
  while (c is ContextWrapper) { if (c is android.app.Activity) return c; c = c.baseContext }
  return null
}
