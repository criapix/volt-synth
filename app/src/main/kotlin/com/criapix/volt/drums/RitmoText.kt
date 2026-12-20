package com.criapix.volt.drums

import java.util.Locale

/** A rhythm text that cannot be read. [message] is in Portuguese, with the line number when there is one. */
class RitmoParseException(val line: Int, detail: String) : Exception(if (line > 0) "linha $line: $detail" else detail)

/**
 * The rhythm text notation (arranger design 7.1) as a [Ritmo], and back. The rules are those of
 * tools/check-ritmos.py: keep the two in step.
 */
object RitmoText {
  private val HEADER_KEYS = setOf(
    "nome", "categoria", "bpm", "compasso", "passos", "batida", "swing", "kit", "P1", "P2", "P3", "P4", "P5", "P6",
    "BAIXO", "ACORDE", "PAD", "troca", "setima",
  )
  /** Header keys of the three layers' suggested presets, in [com.criapix.volt.accomp.Layers] order. */
  private val PRESET_KEYS = listOf("BAIXO", "ACORDE", "PAD")
  /** Track names of the tonal layers in a part (acomp design 3), in layer order. */
  private val TONAL_KEYS = listOf("BAI", "ACO", "PAD")
  private val REQUIRED = listOf("nome", "categoria", "bpm", "compasso", "passos", "kit")
  private const val SYMBOLS = ".xXgf234mMsStT"
  private val FILLS = setOf("AA", "AB", "BA", "BB")
  private val PERC_KEYS = setOf("P1", "P2", "P3", "P4", "P5", "P6")

  /**
   * Reads [text]. [knownKits] (stems like "06-rock"), when given, is checked against the `kit` key; [percNames]
   * is the set of valid percussion names (default [Percussion.NAMES]); [knownPresets] (factory stems like
   * "011-baixo-redondo"), when given, is checked against BAIXO, ACORDE and PAD. Throws [RitmoParseException].
   */
  fun parse(
    text: String,
    knownKits: Set<String>? = null,
    percNames: Set<String> = Percussion.NAMES,
    knownPresets: Set<String>? = null,
  ): Ritmo {
    val head = HashMap<String, String>()
    val headLine = HashMap<String, Int>()
    val parts = LinkedHashMap<String, LinkedHashMap<String, String>>()
    val partLine = HashMap<String, Int>()
    val trackLine = HashMap<String, Int>()
    var cur: String? = null
    var n = 0
    for (raw in text.removePrefix("﻿").lines()) {
      n++
      val line = raw.substringBefore('#').trim()
      if (line.isEmpty()) continue
      if (line.startsWith("[") && line.endsWith("]")) {
        val key = line.substring(1, line.length - 1).trim()
        if (key !in Parts.KEYS) throw RitmoParseException(n, "parte desconhecida [$key]")
        if (key in parts) throw RitmoParseException(n, "parte [$key] repetida")
        parts[key] = LinkedHashMap(); partLine[key] = n; cur = key
        continue
      }
      if (cur == null && '=' in line) {
        val k = line.substringBefore('=').trim()
        val v = line.substringAfter('=').trim()
        if (k !in HEADER_KEYS) throw RitmoParseException(n, "chave desconhecida '$k'")
        head[k] = v; headLine[k] = n
        continue
      }
      if (cur == null) throw RitmoParseException(n, "linha fora de uma parte: '$raw'")
      val key = line.substringBefore(' ').substringBefore('\t')
      val steps = line.substring(key.length).filter { !it.isWhitespace() && it != '|' }
      val tonal = TONAL_KEYS.indexOf(key)
      if (key !in DrumTracks.SHORT && tonal < 0) throw RitmoParseException(n, "trilha desconhecida '$key'")
      val tracks = parts.getValue(cur)
      if (key in tracks) throw RitmoParseException(n, "trilha $key repetida em [$cur]")
      val allowed = if (tonal >= 0) TonalSymbols.ALLOWED[tonal] else SYMBOLS
      val bad = steps.filter { it !in allowed }.toSet()
      if (bad.isNotEmpty()) throw RitmoParseException(n, "símbolos inválidos '${bad.sorted().joinToString("")}'")
      if (steps.isEmpty()) throw RitmoParseException(n, "trilha $key sem passos")
      tracks[key] = steps; trackLine["$cur/$key"] = n
    }

    for (k in REQUIRED) if (k !in head) throw RitmoParseException(0, "falta '$k = ...' no cabeçalho")
    val bar = head["passos"]!!.toIntOrNull()?.takeIf { it in 1..Pattern.MAX_STEPS }
      ?: throw RitmoParseException(headLine["passos"] ?: 0, "passos deve ser um inteiro de 1 a 64")
    val bpm = head["bpm"]!!.toFloatOrNull()?.takeIf { it in DrumState.MIN_BPM..DrumState.MAX_BPM }
      ?: throw RitmoParseException(headLine["bpm"] ?: 0, "bpm deve ficar entre 40 e 240")
    val batida = (head["batida"] ?: "4").let { if (it == "3" || it == "4") it.toInt() else throw RitmoParseException(headLine["batida"] ?: 0, "batida deve ser 3 ou 4") }
    val swing = (head["swing"] ?: "50").toIntOrNull()?.takeIf { it in 50..75 }
      ?: throw RitmoParseException(headLine["swing"] ?: 0, "swing deve ficar entre 50 e 75")
    val kit = head["kit"]!!
    if (knownKits != null && kit !in knownKits) throw RitmoParseException(headLine["kit"] ?: 0, "kit '$kit' não existe")
    val perc = List(6) { i ->
      val name = head["P${i + 1}"]
      if (name != null && name !in percNames) throw RitmoParseException(headLine["P${i + 1}"] ?: 0, "P${i + 1} = '$name' não é um som de percussão conhecido")
      name
    }

    val presets = List(3) { i ->
      val v = head[PRESET_KEYS[i]]
      if (v != null && (v.isEmpty() || v.any { it.isWhitespace() })) throw RitmoParseException(headLine[PRESET_KEYS[i]] ?: 0, "${PRESET_KEYS[i]} deve ser o nome de um preset")
      if (v != null && knownPresets != null && v !in knownPresets) throw RitmoParseException(headLine[PRESET_KEYS[i]] ?: 0, "${PRESET_KEYS[i]} = '$v': preset não existe")
      v
    }
    val beats = maxOf(1, bar / batida)
    val changeBeats = head["troca"]?.let { v ->
      val at = headLine["troca"] ?: 0
      val list = v.split(',').map { it.trim().toIntOrNull() ?: throw RitmoParseException(at, "troca deve ser uma lista de tempos, como 1,3") }
      for (b in list) if (b !in 1..beats) throw RitmoParseException(at, "troca = $b: o compasso tem $beats tempos")
      if (list.toSet().size != list.size) throw RitmoParseException(at, "troca repete um tempo")
      list.sorted()
    } ?: emptyList()
    val sevenths = when (head["setima"]?.lowercase()) {
      null, "não", "nao" -> false
      "sim" -> true
      else -> throw RitmoParseException(headLine["setima"] ?: 0, "setima deve ser 'sim' ou 'não'")
    }

    if ("A" !in parts) throw RitmoParseException(0, "falta a parte [A]")
    if (parts.keys.none { it in FILLS }) throw RitmoParseException(0, "falta pelo menos uma virada ([AA], [AB], [BA] ou [BB])")

    val patterns = ArrayList<Pattern?>(List(Parts.COUNT) { null })
    val harmony = ArrayList<Harmony?>(List(Parts.COUNT) { null })
    for ((name, tracks) in parts) {
      val at = partLine.getValue(name)
      if (tracks.isEmpty()) throw RitmoParseException(at, "[$name] vazia")
      val sizes = tracks.values.map { it.length }.toSortedSet()
      if (sizes.size != 1) throw RitmoParseException(at, "[$name]: trilhas com tamanhos diferentes $sizes")
      val size = sizes.first()
      if (size > Pattern.MAX_STEPS) throw RitmoParseException(at, "[$name]: $size passos (máximo 64)")
      if (size % bar != 0) throw RitmoParseException(at, "[$name]: $size passos não é múltiplo de passos = $bar")
      if (name in FILLS && size != bar) throw RitmoParseException(at, "[$name]: uma virada tem exatamente 1 compasso ($bar passos), tem $size")
      // "nenhum passo ligado" is about the drums: tonal lines alone do not make a part.
      if (tracks.filterKeys { it !in TONAL_KEYS }.values.none { s -> s.any { it != '.' } }) throw RitmoParseException(at, "[$name]: nenhum passo ligado")
      for ((key, s) in tracks) {
        // Only P1..P6 are percussion tracks; PLM (palmas) is a drum track and needs no declaration.
        if (key in PERC_KEYS && head[key] == null && s.any { it != '.' })
          throw RitmoParseException(trackLine["$name/$key"] ?: at, "[$name]: $key toca mas não tem som declarado ('$key = ...')")
      }
      val built = Pattern(length = size, stepsPerBeat = batida, swing = swing, tracks = List(DrumTracks.COUNT) { voice ->
        val s = tracks[DrumTracks.SHORT[voice]]
        Track(voice = voice, length = size, steps = List(Pattern.MAX_STEPS) { i -> if (s != null && i < s.length) stepOf(s[i]) else Step() })
      })
      patterns[Parts.KEYS.indexOf(name)] = built
      val h = Harmony(
        bass = tonalTrack(0, tracks["BAI"]), chord = tonalTrack(1, tracks["ACO"]), pad = tonalTrack(2, tracks["PAD"]),
      )
      if (!h.isEmpty()) harmony[Parts.KEYS.indexOf(name)] = h
    }
    return Ritmo(
      name = head["nome"]!!, category = head["categoria"]!!, bpm = bpm, meter = head["compasso"]!!,
      barSteps = bar, stepsPerBeat = batida, swing = swing, kitId = kit, perc = perc, parts = patterns,
      harmony = harmony, presets = presets, changeBeats = changeBeats, sevenths = sevenths,
    )
  }

  /** A tonal line as a track; a line with no step on is the same as no line (a silent layer, length 0). */
  private fun tonalTrack(layer: Int, line: String?): TonalTrack {
    if (line == null) return TonalTrack()
    val steps = line.map { TonalSymbols.step(layer, it) ?: TStep() }
    if (steps.all { it.kind == TStep.REST }) return TonalTrack()
    return TonalTrack(length = line.length, steps = List(Pattern.MAX_STEPS) { i -> steps.getOrNull(i) ?: TStep() })
  }

  /** The symbol table of design 7.1. */
  private fun stepOf(c: Char): Step = when (c) {
    'x' -> Step(on = true, velocity = 100)
    'X' -> Step(on = true, velocity = 124, accent = true)
    'g' -> Step(on = true, velocity = 45)
    'f' -> Step(on = true, velocity = 100, flam = true)
    '2', '3', '4' -> Step(on = true, velocity = 96, ratchet = c - '0')
    'm' -> Step(on = true, velocity = 100, artic = 1)
    's' -> Step(on = true, velocity = 100, artic = 2)
    't' -> Step(on = true, velocity = 100, artic = 3)
    'M' -> Step(on = true, velocity = 124, accent = true, artic = 1)
    'S' -> Step(on = true, velocity = 124, accent = true, artic = 2)
    'T' -> Step(on = true, velocity = 124, accent = true, artic = 3)
    else -> Step()
  }

  /** The symbol closest to [s] (the notation cannot say everything a [Step] can: probability and micro-timing are dropped). */
  private fun symbolOf(s: Step): Char = when {
    !s.on -> '.'
    s.artic in 1..3 -> (if (s.accent) "MST" else "mst")[s.artic - 1]
    s.ratchet in 2..4 -> '0' + s.ratchet
    s.flam -> 'f'
    s.accent -> 'X'
    s.velocity <= 60 -> 'g'
    else -> 'x'
  }

  /** The rhythm in the text notation (re-readable by [parse]); tracks with no step on are left out of a part. */
  fun format(r: Ritmo): String {
    val sb = StringBuilder()
    sb.append("nome = ").append(r.name).append('\n')
    sb.append("categoria = ").append(r.category).append('\n')
    sb.append("bpm = ").append(fmtNum(r.bpm)).append('\n')
    sb.append("compasso = ").append(r.meter).append('\n')
    sb.append("passos = ").append(r.barSteps).append('\n')
    sb.append("batida = ").append(r.stepsPerBeat).append('\n')
    sb.append("swing = ").append(r.swing).append('\n')
    sb.append("kit = ").append((r.kitId ?: "06-rock").removePrefix(DrumKitLibrary.FACTORY)).append('\n')
    for (i in 0 until 6) r.perc.getOrNull(i)?.let { sb.append("P").append(i + 1).append(" = ").append(it).append('\n') }
    for (i in 0 until 3) r.presets.getOrNull(i)?.let { sb.append(PRESET_KEYS[i]).append(" = ").append(it).append('\n') }
    if (r.changeBeats.isNotEmpty()) sb.append("troca = ").append(r.changeBeats.joinToString(",")).append('\n')
    if (r.sevenths) sb.append("setima = sim\n")
    for (p in 0 until Parts.COUNT) {
      val pat = r.part(p) ?: continue
      sb.append('\n').append('[').append(Parts.KEYS[p]).append("]\n")
      val len = pat.length.coerceIn(1, Pattern.MAX_STEPS)
      for (t in pat.tracks.sortedBy { it.voice }) {
        val tl = t.length.coerceIn(1, Pattern.MAX_STEPS)
        if (t.steps.take(tl).none { it.on }) continue
        sb.append(DrumTracks.SHORT[t.voice].padEnd(4))
        for (i in 0 until len) {
          if (i > 0 && i % r.barSteps == 0) sb.append('|')
          sb.append(symbolOf(t.steps[i % tl]))
        }
        sb.append('\n')
      }
      val h = r.harmony.getOrNull(p) ?: continue
      for (layer in 0 until 3) {
        val t = h.layer(layer)
        if (t.isEmpty()) continue
        val tl = t.length.coerceIn(1, Pattern.MAX_STEPS)
        sb.append(TONAL_KEYS[layer].padEnd(4))
        for (i in 0 until len) {
          if (i > 0 && i % r.barSteps == 0) sb.append('|')
          sb.append(TonalSymbols.symbol(layer, t.steps.getOrNull(i % tl) ?: TStep()))
        }
        sb.append('\n')
      }
    }
    return sb.toString()
  }

  private fun fmtNum(v: Float): String = if (v == v.toInt().toFloat()) v.toInt().toString() else String.format(Locale.ROOT, "%.1f", v)
}
