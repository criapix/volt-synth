package com.criapix.volt.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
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
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.drums.DrumKitRef
import com.criapix.volt.drums.DrumModels
import com.criapix.volt.drums.DrumParam
import com.criapix.volt.drums.DrumState
import com.criapix.volt.drums.DrumTracks
import com.criapix.volt.drums.Step
import kotlin.math.roundToInt

/** A chip in the style of the settings dialogs. */
@Composable
private fun Chip(text: String, on: Boolean, hue: Color = VoltColors.accent, onClick: () -> Unit) {
  Text(
    text, fontSize = 13.sp, color = if (on) Color.Black else VoltColors.text,
    modifier = Modifier.background(if (on) hue else VoltColors.raised, RoundedCornerShape(14.dp)).clickable(onClick = onClick).padding(horizontal = 12.dp, vertical = 6.dp),
  )
}

@Composable
private fun TitleBar(title: String, hue: Color, onClose: () -> Unit, trailing: @Composable () -> Unit = {}) {
  Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
    Text(title, fontSize = 18.sp, fontWeight = FontWeight.Bold, color = hue, modifier = Modifier.weight(1f))
    trailing()
    TextButton(onClick = onClose) { Text("Fechar") }
  }
}

// ---- kits ----

@Composable
fun KitPickerDialog(drums: DrumState, onClose: () -> Unit) {
  val current by drums.kit.collectAsStateWithLifecycle()
  val dirty by drums.kitDirty.collectAsStateWithLifecycle()
  var kits by remember { mutableStateOf(drums.kits()) }
  var saveAs by remember { mutableStateOf(false) }
  var deleting by remember { mutableStateOf<DrumKitRef?>(null) }
  // Factory kits by category in file order, then the user's.
  val groups = remember(kits) {
    val factory = kits.filter { !it.isUser }.groupBy { it.category.ifEmpty { "Outros" } }
    factory.entries.map { it.key to it.value } + listOf("Meus kits" to kits.filter { it.isUser })
  }
  AlertDialog(
    onDismissRequest = onClose,
    title = { Text("Kits de bateria") },
    text = {
      LazyColumn(Modifier.fillMaxWidth().height(230.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        for ((title, list) in groups) {
          item(key = "h-$title") { Text(title.uppercase(), fontSize = 10.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.5.sp, color = VoltColors.dim, modifier = Modifier.padding(top = 6.dp)) }
          if (list.isEmpty()) item(key = "e-$title") { Text("nenhum ainda — use Salvar como…", fontSize = 12.sp, color = VoltColors.dim) }
          items(list, key = { it.id }) { k ->
            val on = k.id == current?.id
            Row(
              Modifier.fillMaxWidth().background(if (on) VoltColors.accent else VoltColors.raised, RoundedCornerShape(8.dp))
                .clickable { if (drums.selectKit(k.id)) onClose() }.padding(horizontal = 12.dp, vertical = 9.dp),
              verticalAlignment = Alignment.CenterVertically,
            ) {
              Text(k.name, fontSize = 14.sp, color = if (on) Color.Black else VoltColors.text, modifier = Modifier.weight(1f))
              if (on && dirty) Text("editado", fontSize = 11.sp, color = Color.Black)
              if (k.isUser) Text("  ✕", fontSize = 14.sp, color = if (on) Color.Black else VoltColors.danger, modifier = Modifier.clickable { deleting = k }.padding(start = 8.dp))
            }
          }
        }
      }
    },
    confirmButton = {
      Row {
        if (current?.isUser == true && dirty) TextButton(onClick = { drums.saveKit(); onClose() }) { Text("Salvar") }
        TextButton(onClick = { saveAs = true }) { Text("Salvar como…") }
        TextButton(onClick = onClose) { Text("Fechar") }
      }
    },
  )
  if (saveAs) SaveKitDialog(drums, onClose = { saveAs = false; onClose() })
  deleting?.let { k ->
    AlertDialog(
      onDismissRequest = { deleting = null },
      title = { Text("Excluir kit?") },
      text = { Text("“${k.name}” será apagado.") },
      confirmButton = { TextButton(onClick = { drums.deleteKit(k.id); kits = drums.kits(); deleting = null }) { Text("Excluir", color = VoltColors.danger) } },
      dismissButton = { TextButton(onClick = { deleting = null }) { Text("Cancelar") } },
    )
  }
}

@Composable
private fun SaveKitDialog(drums: DrumState, onClose: () -> Unit) {
  var name by remember { mutableStateOf(drums.kit.value?.name?.let { if (drums.kit.value?.isUser == true) it else "$it (meu)" } ?: "Meu kit") }
  val focus = LocalFocusManager.current
  AlertDialog(
    onDismissRequest = onClose,
    title = { Text("Salvar kit como…") },
    text = {
      OutlinedTextField(
        name, { name = it }, label = { Text("Nome") }, singleLine = true,
        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done), keyboardActions = KeyboardActions(onDone = { focus.clearFocus() }),
      )
    },
    confirmButton = { TextButton(onClick = { if (name.isNotBlank()) { drums.saveKitAs(name.trim()); onClose() } }) { Text("Salvar") } },
    dismissButton = { TextButton(onClick = onClose) { Text("Cancelar") } },
  )
}

/** The kit-wide parameters: era, room, bus drive, compressor, volume. */
@Composable
fun KitCardDialog(drums: DrumState, onStep: () -> Unit, onClose: () -> Unit) {
  fun id(name: String) = drums.params[name]!!.id
  Dialog(onDismissRequest = onClose, properties = DialogProperties(usePlatformDefaultWidth = false)) {
    Surface(Modifier.fillMaxWidth(0.97f).fillMaxHeight(0.92f), color = VoltColors.background, shape = RoundedCornerShape(12.dp)) {
      Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        TitleBar("Ajustes do kit", VoltColors.text, onClose)
        Row(Modifier.weight(1f).horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
          KitSection("ERA DIGITAL", Hues.drumPerc) {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
              DrumKnob(drums, id("era.rate"), "Taxa", 48.dp, onStep, Hues.drumPerc, minWidth = 64.dp)
              DrumKnob(drums, id("era.bits"), "Bits", 48.dp, onStep, Hues.drumPerc, minWidth = 64.dp)
            }
            DrumToggle(drums, id("era.law"), "Companding", Hues.drumPerc, onStep, Modifier.width(110.dp))
          }
          KitSection("SALA", Hues.reverb) {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
              DrumKnob(drums, id("room.size"), "Tamanho", 44.dp, onStep, Hues.reverb, minWidth = 60.dp)
              DrumKnob(drums, id("room.decay"), "Decay", 44.dp, onStep, Hues.reverb, minWidth = 60.dp)
              DrumKnob(drums, id("room.damp"), "Abafar", 44.dp, onStep, Hues.reverb, minWidth = 60.dp)
              DrumKnob(drums, id("room.predelay"), "Pré-delay", 44.dp, onStep, Hues.reverb, minWidth = 60.dp)
            }
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
              DrumToggle(drums, id("room.gate"), "Gate", Hues.reverb, onStep)
              DrumKnob(drums, id("room.gatetime"), "Tempo gate", 44.dp, onStep, Hues.reverb, minWidth = 60.dp)
              DrumKnob(drums, id("room.level"), "Nível", 44.dp, onStep, Hues.reverb, minWidth = 60.dp)
            }
          }
          KitSection("SATURAÇÃO", Hues.dist) { DrumKnob(drums, id("bus.drive"), "Drive", 48.dp, onStep, Hues.dist, minWidth = 64.dp) }
          KitSection("COMPRESSOR", Hues.filter) {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
              DrumToggle(drums, id("comp.on"), "Ligado", Hues.filter, onStep)
              DrumKnob(drums, id("comp.threshold"), "Limiar", 44.dp, onStep, Hues.filter, minWidth = 60.dp)
              DrumKnob(drums, id("comp.ratio"), "Razão", 44.dp, onStep, Hues.filter, minWidth = 60.dp)
            }
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
              DrumKnob(drums, id("comp.attack"), "Ataque", 44.dp, onStep, Hues.filter, minWidth = 60.dp)
              DrumKnob(drums, id("comp.release"), "Soltura", 44.dp, onStep, Hues.filter, minWidth = 60.dp)
              DrumKnob(drums, id("comp.makeup"), "Ganho", 44.dp, onStep, Hues.filter, minWidth = 60.dp)
            }
          }
          KitSection("BATERIA", Hues.mixer) { DrumKnob(drums, id("drum.volume"), "Volume", 52.dp, onStep, Hues.mixer, minWidth = 64.dp) }
        }
      }
    }
  }
}

@Composable
private fun KitSection(title: String, hue: Color, content: @Composable () -> Unit) {
  Column(
    Modifier.fillMaxHeight().background(Hues.cardFill(hue), RoundedCornerShape(10.dp)).padding(10.dp),
    verticalArrangement = Arrangement.spacedBy(8.dp),
  ) {
    Text(title, fontSize = 11.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.8.sp, color = hue)
    content()
  }
}

// ---- patterns and tempo ----

@Composable
fun PatternDialog(drums: DrumState, onClose: () -> Unit) {
  val bank by drums.bank.collectAsStateWithLifecycle()
  val idx by drums.patternIndex.collectAsStateWithLifecycle()
  var confirmClear by remember { mutableStateOf(false) }
  AlertDialog(
    onDismissRequest = onClose,
    // Eight 44 dp buttons per row do not fit the platform's default dialog width.
    modifier = Modifier.widthIn(max = 520.dp),
    properties = androidx.compose.ui.window.DialogProperties(usePlatformDefaultWidth = false),
    title = { Text("Padrão") },
    text = {
      Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        for (row in 0 until 2) {
          Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            for (col in 0 until 8) {
              val i = row * 8 + col
              val on = i == idx
              val has = DrumUi.hasContent(bank[i])
              Box(
                Modifier.width(44.dp).height(44.dp).background(if (on) VoltColors.accent else VoltColors.raised, RoundedCornerShape(8.dp))
                  .clickable { drums.selectPattern(i); onClose() },
                contentAlignment = Alignment.Center,
              ) {
                Text(DrumUi.patternLabel(i), fontSize = 14.sp, fontWeight = FontWeight.Bold, color = if (on) Color.Black else VoltColors.text)
                if (has) Box(Modifier.align(Alignment.TopEnd).padding(5.dp).width(6.dp).height(6.dp).background(if (on) Color.Black else VoltColors.accent2, RoundedCornerShape(3.dp)))
              }
            }
          }
        }
        Text("O ponto marca padrões com notas. A troca acontece no fim do compasso.", fontSize = 11.sp, color = VoltColors.dim)
      }
    },
    confirmButton = { TextButton(onClick = onClose) { Text("Fechar") } },
    dismissButton = { TextButton(onClick = { confirmClear = true }) { Text("Limpar este padrão", color = VoltColors.danger) } },
  )
  if (confirmClear) {
    AlertDialog(
      onDismissRequest = { confirmClear = false },
      title = { Text("Limpar padrão ${DrumUi.patternLabel(idx)}?") },
      text = { Text("Todos os passos serão apagados.") },
      confirmButton = { TextButton(onClick = { drums.clearPattern(); confirmClear = false; onClose() }) { Text("Limpar", color = VoltColors.danger) } },
      dismissButton = { TextButton(onClick = { confirmClear = false }) { Text("Cancelar") } },
    )
  }
}

@Composable
fun BpmDialog(drums: DrumState, onClose: () -> Unit) {
  var text by remember { mutableStateOf(drums.bpm.value.roundToInt().toString()) }
  val value = text.toFloatOrNull()
  val focus = LocalFocusManager.current
  AlertDialog(
    onDismissRequest = onClose,
    title = { Text("Andamento (BPM)") },
    text = {
      OutlinedTextField(
        text, { text = it.filter { c -> c.isDigit() || c == '.' }.take(5) }, singleLine = true, label = { Text("40 a 240") },
        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number, imeAction = ImeAction.Done),
        keyboardActions = KeyboardActions(onDone = { focus.clearFocus() }),
      )
    },
    confirmButton = { TextButton(enabled = value != null, onClick = { value?.let { drums.setBpm(it) }; onClose() }) { Text("OK") } },
    dismissButton = { TextButton(onClick = onClose) { Text("Cancelar") } },
  )
}

// ---- step detail ----

@Composable
fun StepDetailDialog(drums: DrumState, track: Int, step: Int, onClose: () -> Unit) {
  val pattern by drums.pattern.collectAsStateWithLifecycle()
  val s = pattern.tracks.firstOrNull { it.voice == track }?.steps?.getOrNull(step) ?: Step()
  val hue = Hues.drum(track)
  fun put(n: Step) = drums.setStep(track, step, n)
  AlertDialog(
    onDismissRequest = onClose,
    modifier = Modifier.widthIn(max = 620.dp),
    properties = androidx.compose.ui.window.DialogProperties(usePlatformDefaultWidth = false),
    title = { Text("${DrumTracks.LABELS[track]} · passo ${step + 1}", color = hue) },
    text = {
      Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
          Chip(if (s.on) "ATIVO" else "VAZIO", s.on, hue) { put(s.copy(on = !s.on)) }
          Chip("ACENTO", s.accent, hue) { put(s.copy(accent = !s.accent)) }
          Chip("FLAM", s.flam, hue) { put(s.copy(flam = !s.flam)) }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
          Text("Ratchet", fontSize = 13.sp, modifier = Modifier.width(110.dp))
          for (r in 1..4) Chip("${r}x", s.ratchet == r, hue) { put(s.copy(ratchet = r)) }
        }
        DetailSlider("Velocity", "${s.velocity}", s.velocity.toFloat(), 1f, 127f, hue) { put(s.copy(velocity = it.roundToInt())) }
        DetailSlider("Probabilidade", "${s.probability} %", s.probability.toFloat(), 0f, 100f, hue) { put(s.copy(probability = it.roundToInt())) }
        DetailSlider("Microtiming", (if (s.micro > 0) "+" else "") + "${s.micro} %", s.micro.toFloat(), -50f, 50f, hue) { put(s.copy(micro = it.roundToInt())) }
      }
    },
    confirmButton = { TextButton(onClick = onClose) { Text("Fechar") } },
    dismissButton = { TextButton(onClick = { put(Step()); }) { Text("Limpar passo") } },
  )
}

@Composable
private fun DetailSlider(label: String, text: String, value: Float, min: Float, max: Float, hue: Color, onValue: (Float) -> Unit) {
  Row(verticalAlignment = Alignment.CenterVertically) {
    Text(label, fontSize = 13.sp, modifier = Modifier.width(110.dp))
    Slider(
      value = value.coerceIn(min, max), onValueChange = onValue, valueRange = min..max, modifier = Modifier.weight(1f),
      colors = androidx.compose.material3.SliderDefaults.colors(thumbColor = hue, activeTrackColor = hue, inactiveTrackColor = VoltColors.raised),
    )
    Text(text, fontSize = 13.sp, fontFamily = FontFamily.Monospace, modifier = Modifier.padding(start = 10.dp).width(72.dp), color = hue)
  }
}

// ---- piece editor ----

@Composable
fun PieceEditorDialog(drums: DrumState, track: Int, onStep: () -> Unit, onClose: () -> Unit) {
  val hue = Hues.drum(track)
  val modelId = DrumParam.id(track, DrumParam.MODEL)
  val modelParam = drums.params.all[modelId]
  val modelNorm by drums.value(modelId).collectAsStateWithLifecycle()
  val model = DrumModels.of(modelParam.toReal(modelNorm).roundToInt())
  var menu by remember { mutableStateOf(false) }
  fun id(k: Int) = DrumParam.id(track, k)
  val pattern by drums.pattern.collectAsStateWithLifecycle()
  val trackLength = pattern.tracks.firstOrNull { it.voice == track }?.length ?: pattern.length

  Dialog(onDismissRequest = onClose, properties = DialogProperties(usePlatformDefaultWidth = false)) {
    Surface(Modifier.fillMaxWidth(0.97f).fillMaxHeight(0.94f), color = VoltColors.background, shape = RoundedCornerShape(12.dp)) {
      Row(Modifier.padding(12.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Column(Modifier.weight(1f).fillMaxHeight().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
          TitleBar(DrumTracks.LABELS[track], hue, onClose)
          Box {
            Row(
              Modifier.background(VoltColors.raised, RoundedCornerShape(8.dp)).clickable { menu = true }.padding(horizontal = 12.dp, vertical = 8.dp),
              verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
              Text("MODELO", fontSize = 9.sp, color = VoltColors.dim, letterSpacing = 0.4.sp)
              Text(model.name, fontSize = 15.sp, fontWeight = FontWeight.Bold)
              Text("▾", fontSize = 13.sp, color = VoltColors.dim)
            }
            DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
              for (m in DrumModels.ALL) DropdownMenuItem(
                text = { Text(m.name, color = if (m.index == model.index) VoltColors.accent else VoltColors.text) },
                onClick = { drums.set(modelId, modelParam.toNorm(m.index.toFloat())); onStep(); menu = false },
              )
            }
          }
          Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.Top) {
            DrumKnob(drums, id(DrumParam.LEVEL), "Nível", 46.dp, onStep, hue, minWidth = 62.dp)
            DrumKnob(drums, id(DrumParam.PAN), "Pan", 46.dp, onStep, hue, bipolar = true, minWidth = 62.dp)
            DrumKnob(drums, id(DrumParam.TUNE), "Afinação", 46.dp, onStep, hue, bipolar = true, minWidth = 62.dp)
            DrumKnob(drums, id(DrumParam.DECAY), "Decay", 46.dp, onStep, hue, minWidth = 62.dp)
            DrumKnob(drums, id(DrumParam.SEND), "Envio", 46.dp, onStep, hue, minWidth = 62.dp)
            DrumToggle(drums, id(DrumParam.ERA), "Era", hue, onStep, Modifier.padding(top = 4.dp))
            // This track's own length (polyrhythm); a tap puts it back on the bar length.
            DragValueBox(
              "PASSOS", "$trackLength", start = { trackLength.toFloat() }, min = 1f, max = 64f, dpPerUnit = 4f,
              onValue = { drums.setTrackLength(track, it.roundToInt()) }, onTap = { drums.setTrackLength(track, pattern.length) },
              modifier = Modifier.padding(start = 6.dp, top = 4.dp), width = 62.dp,
            )
          }
          Text("PARÂMETROS DO MODELO", fontSize = 10.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.5.sp, color = VoltColors.dim)
          for (row in model.labels.withIndex().chunked(4)) {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
              for ((i, label) in row) DrumKnob(drums, id(DrumParam.P1 + i), label, 46.dp, onStep, hue, minWidth = 78.dp)
            }
          }
        }
        Column(Modifier.width(190.dp).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
          Text("ÚLTIMA BATIDA", fontSize = 10.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.5.sp, color = VoltColors.dim)
          HitScope(drums, hue, Modifier.fillMaxWidth().height(110.dp))
          DrumButton("TOCAR", Modifier.fillMaxWidth(), fill = hue, color = Color.Black, height = 44.dp, onClick = { drums.pad(track, 0.85f) })
        }
      }
    }
  }
}

/** The last hit of the selected track, drawn as a min/max envelope of the engine's 512-point capture. */
@Composable
private fun HitScope(drums: DrumState, hue: Color, modifier: Modifier) {
  val frame = LocalFrame.current
  val buf = remember { FloatArray(512) }
  Canvas(modifier.background(VoltColors.panel, RoundedCornerShape(8.dp))) {
    frame?.value
    val n = drums.scope(buf).coerceIn(0, buf.size)
    val mid = size.height / 2f
    drawLine(VoltColors.track, Offset(0f, mid), Offset(size.width, mid), 1f)
    if (n < 2) return@Canvas
    var peak = 0.1f
    for (i in 0 until n) peak = maxOf(peak, kotlin.math.abs(buf[i]))
    val path = Path()
    for (i in 0 until n) {
      val x = size.width * i / (n - 1)
      val y = mid - (buf[i] / peak) * (mid - 4.dp.toPx())
      if (i == 0) path.moveTo(x, y) else path.lineTo(x, y)
    }
    drawPath(path, hue, style = Stroke(1.5.dp.toPx()))
  }
}
