package com.criapix.volt.drums

import com.criapix.volt.Params
import java.io.File
import kotlin.math.roundToInt
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/**
 * What the engine reported at the last [DrumState.poll] (layout: engine drums/drum_machine.h, arranger design 5.1).
 * [globalStep] is the step inside the playing part; [steps] is the current step of each of the 16 tracks (-1 stopped);
 * [hits] counts every hit of each track (a pad glows when its counter changes); [levels] is each voice's level, 0..1.
 * Arranger: [part] playing ([Parts], -1 stopped), [pending] part (-1 none), [bar] inside the part, [variation]
 * ([Parts.A] or [Parts.B]), [armed] bits (1 intro, 2 sync), [fillTarget] (-1 none), [serial] of the style playing.
 */
class EngineView(
  val playing: Boolean,
  val globalStep: Int,
  val phase: Float,
  val steps: IntArray,
  val hits: IntArray,
  val levels: FloatArray,
  val part: Int = -1,
  val pending: Int = -1,
  val bar: Int = 0,
  val variation: Int = Parts.A,
  val armed: Int = 0,
  val fillTarget: Int = -1,
  val serial: Int = 0,
) {
  val introArmed: Boolean get() = armed and 1 != 0
  val syncArmed: Boolean get() = armed and 2 != 0

  companion object {
    const val STATE_INTS = 64
    const val STEPS = 4
    const val HITS = 20
    const val LEVELS = 36
    const val PART = 52
    const val PENDING = 53
    const val BAR = 54
    const val VARIATION = 55
    const val ARMED = 56
    const val FILL_TARGET = 57
    const val SERIAL = 58

    val STOPPED = EngineView(false, -1, 0f, IntArray(DrumTracks.COUNT) { -1 }, IntArray(DrumTracks.COUNT), FloatArray(DrumTracks.COUNT))

    /** Decodes the engine's state ints ([STATE_INTS] of them). */
    fun of(s: IntArray) = EngineView(
      playing = s[0] != 0,
      globalStep = s[1],
      phase = s[2] / 1000f,
      steps = IntArray(DrumTracks.COUNT) { s[STEPS + it] },
      hits = IntArray(DrumTracks.COUNT) { s[HITS + it] },
      levels = FloatArray(DrumTracks.COUNT) { s[LEVELS + it] / 1000f },
      part = s[PART],
      pending = s[PENDING],
      bar = s[BAR],
      variation = s[VARIATION],
      armed = s[ARMED],
      fillTarget = s[FILL_TARGET],
      serial = s[SERIAL],
    )
  }
}

/** The step of a track a hit lands on when played live: the nearest one (a phase of 0.5 or more rounds up), wrapping at [trackLength]. */
fun quantize(globalStep: Int, phase: Float, trackLength: Int): Int {
  val len = maxOf(1, trackLength)
  val s = Math.floorMod(globalStep, len)
  return if (phase >= 0.5f) (s + 1) % len else s
}

@Serializable
private data class DrumSessionFile(
  val kitId: String? = null,
  val kitDirty: Boolean = false,
  val kit: DrumKitFile,
  /** 1.2.0 only: the old pattern bank. Read once for the migration; never written again. */
  val bank: List<Pattern> = emptyList(),
  val patternIndex: Int = 0,
  val bpm: Float = DrumState.DEFAULT_BPM,
  // 1.3.0
  val ritmoId: String? = null,
  val ritmo: Ritmo? = null,
  val variation: Int = Parts.A,
  val kitLock: Boolean = false,
  val editPart: Int = Parts.A,
  val follow: Boolean = true,
  val showPerc: Boolean = false,
  val migrated: Boolean = false,
)

/**
 * The drum machine's state: kit parameters (normalized 0..1, as the engine plays them), the loaded rhythm and
 * its arranger, transport, REC and the engine's live state. Every change goes through here, so the screen shows
 * what is heard.
 *
 * Threading: everything runs on the UI thread, except [drumHit] (MIDI thread, no state touched).
 * Engine calls that fail because the engine queue is full (kit, style) are retried by the next [poll].
 */
class DrumState(
  val params: Params,
  private val out: DrumOut,
  private val library: DrumKitLibrary,
  private val sessionFile: File,
  private val log: (String) -> Unit = {},
  private val clock: () -> Long = System::nanoTime,
  private val ritmoLibrary: RitmoLibrary = RitmoLibrary({ emptyList() }, File(sessionFile.absoluteFile.parentFile, "ritmos/user"), log),
  private val percussion: Percussion = Percussion.EMPTY,
) : DrumSink {
  companion object {
    const val DEFAULT_BPM = 100f
    const val MIN_BPM = 40f
    const val MAX_BPM = 240f
    const val BANK_SIZE = DefaultBank.SIZE
    /** The factory rhythm loaded when there is no session. */
    const val DEFAULT_RITMO = "factory:rock-pop/rock"
    private const val TRANSPORT_GRACE_NANOS = 400_000_000L
    private val sessionJson = Json { ignoreUnknownKeys = true }  // defaults stay out of the file: a rhythm is mostly empty steps
  }

  init {
    require(params.all.size >= DrumParam.TRACK_PARAMS_TOTAL) { "drum table has only ${params.all.size} parameters" }
  }

  private val flows = params.all.map { MutableStateFlow(it.toNorm(it.def)) }
  private val _kit = MutableStateFlow<DrumKitRef?>(null)
  private val _kitDirty = MutableStateFlow(false)
  private val _pattern = MutableStateFlow(DefaultBank.patterns()[0])
  private val _harmony = MutableStateFlow(Harmony())
  private val _bpm = MutableStateFlow(DEFAULT_BPM)
  private val _playing = MutableStateFlow(false)
  private val _rec = MutableStateFlow(false)
  private val _selected = MutableStateFlow(0)
  private val _view = MutableStateFlow(EngineView.STOPPED)

  private val _ritmo = MutableStateFlow<Ritmo?>(null)
  private val _ritmoRef = MutableStateFlow<RitmoRef?>(null)
  private val _editPart = MutableStateFlow(Parts.A)
  private val _follow = MutableStateFlow(true)
  private val _kitLock = MutableStateFlow(false)
  private val _showPerc = MutableStateFlow(false)

  private val stateBuf = IntArray(EngineView.STATE_INTS)
  private var lastView = EngineView.STOPPED
  private var kitPending = false
  private var stylePending: Boolean? = null  // atBarEnd of the style send that must be retried
  private var serialCounter = 0
  // A rhythm switch was posted for the bar line (serial of the latest bar-end post). Until the engine reports that
  // serial, edits go as bar-end posts too, so they update the queued style instead of replacing the playing one
  // (and a later bar-end message cannot undo them).
  private var queuedSerial: Int? = null
  private var ritmoDirty = false  // the loaded user rhythm has edits not yet in its file
  private var variationSeen = Parts.A
  private var transportWanted: Boolean? = null  // ▶/■ asked, the engine has not confirmed yet
  private var transportDeadline = 0L
  private var lastPollNanos = 0L

  private class Saved(val values: FloatArray, val kit: DrumKitRef?, val kitDirty: Boolean, val bpm: Float, val playing: Boolean)
  private var saved: Saved? = null  // what a preview must restore

  // ---- kit parameters ----

  /** Normalized value of drum parameter [id] (index in [params]). */
  fun value(id: Int): StateFlow<Float> = flows[id]
  fun norm(id: Int): Float = flows[id].value
  /** The parameter's real value (Hz, semitones, ...). */
  fun real(id: Int): Float = params.all[id].toReal(norm(id))

  /** Sets parameter [id] from the screen (normalized; clamped, steps snapped) and marks the kit as edited. */
  fun set(id: Int, normalized: Float) {
    if (id !in flows.indices) return
    val p = params.all[id]
    val n = p.toNorm(p.toReal(normalized))
    out.setParam(id, n)
    if (flows[id].value == n) return
    flows[id].value = n
    _kitDirty.value = true
  }

  /** The kit last loaded or saved, or null (a restored session whose kit is gone, or none yet). */
  val kit: StateFlow<DrumKitRef?> = _kit
  /** True once a parameter differs from the loaded kit. */
  val kitDirty: StateFlow<Boolean> = _kitDirty

  /** Every kit: factory first, then the user's. */
  fun kits(): List<DrumKitRef> = library.all()

  /** Loads a kit into the engine and the screen. False when it cannot be read. */
  fun selectKit(id: String): Boolean {
    val file = try { library.read(id) } catch (e: Exception) { log("KIT não carregou $id: ${e.message}"); return false }
    applyKit(DrumKitCodec.toValues(file, params, log))
    _kit.value = library.all().firstOrNull { it.id == id } ?: DrumKitRef(id, file.name, file.category)
    _kitDirty.value = false
    return true
  }

  /** Saves the current sound as a new user kit and makes it the current one. */
  fun saveKitAs(name: String): DrumKitRef {
    val category = _kit.value?.category?.ifEmpty { null } ?: "Usuário"
    val ref = library.create(DrumKitCodec.fromValues(name, category, snapshot(), params))
    _kit.value = ref
    _kitDirty.value = false
    return ref
  }

  /** Saves over the current kit when it is a user kit. False for factory kits (use [saveKitAs]). */
  fun saveKit(): Boolean {
    val k = _kit.value ?: return false
    if (!k.isUser) return false
    library.overwrite(k.id, DrumKitCodec.fromValues(k.name, k.category, snapshot(), params))
    _kitDirty.value = false
    return true
  }

  /** Deletes a user kit. */
  fun deleteKit(id: String) {
    library.delete(id)
    if (_kit.value?.id == id) _kit.value = null
  }

  fun snapshot(): FloatArray = FloatArray(flows.size) { flows[it].value }

  private fun applyKit(values: FloatArray) {
    for (i in flows.indices) flows[i].value = values[i]
    kitPending = !out.loadKit(values)
  }

  // ---- rhythms and the arranger (arranger design 5, 8, 9) ----

  /** The loaded rhythm, with the user's edits (null: none loaded yet). */
  val ritmo: StateFlow<Ritmo?> = _ritmo
  /** The picker entry of the loaded rhythm (a copy-on-edit moves it to the user's copy); null for an unsaved one. */
  val ritmoRef: StateFlow<RitmoRef?> = _ritmoRef
  /** Every rhythm: factory (by category, in [RitmoCategories] order) then the user's ([RitmoCategories.MINE]). */
  fun ritmos(): List<RitmoRef> = ritmoLibrary.all()

  /** The articulation labels of the percussion sound on P[slot+1] of the loaded rhythm, if known. */
  fun articLabels(track: Int): List<String>? {
    val name = _ritmo.value?.perc?.getOrNull(track - DrumTracks.PERC_FIRST) ?: return null
    return percussion.articLabels(name)
  }

  /** Loads a rhythm: its parts into the engine (at the next bar line while playing), its BPM, its kit (unless
   *  [kitLock]) and its percussion P1..P6. False when it cannot be read. */
  fun selectRitmo(id: String): Boolean {
    stopPreview()
    val r = try { ritmoLibrary.read(id) } catch (e: Exception) { log("RITMO não carregou $id: ${e.message}"); return false }
    flushRitmo()
    loadRitmo(r, ritmoLibrary.ref(id), loadKit = true, applyBpm = true)
    return true
  }

  /** Long-press preview in the picker: plays part A of [id] (its kit and percussion) without selecting it. */
  fun previewRitmo(id: String) {
    val r = try { ritmoLibrary.read(id) } catch (e: Exception) { log("RITMO prévia falhou $id: ${e.message}"); return }
    if (saved == null) saved = Saved(snapshot(), _kit.value, _kitDirty.value, _bpm.value, _playing.value)
    applySound(r, loadKit = true)
    out.bpm(r.bpm)
    out.play(false)
    out.style(r.toStyleInts(++serialCounter), false)
    out.arranger(ArrCmd.A)
    out.play(true)
    expectTransport(true)
  }

  /** Ends the preview and restores the selected rhythm, kit and transport. */
  fun stopPreview() {
    val s = saved ?: return
    saved = null
    out.play(false)
    applyKit(s.values)
    _kit.value = s.kit
    _kitDirty.value = s.kitDirty
    out.bpm(s.bpm)
    sendStyle(atBarEnd = false)
    if (s.playing) out.play(true)
    expectTransport(s.playing)
  }

  /** User rhythms only. */
  fun renameRitmo(id: String, name: String): RitmoRef? {
    if (!id.startsWith(RitmoLibrary.USER)) return null
    if (id == _ritmoRef.value?.id) flushRitmo()
    val ref = ritmoLibrary.rename(id, name) ?: return null
    if (id == _ritmoRef.value?.id) {
      _ritmoRef.value = ref
      _ritmo.value = _ritmo.value?.copy(name = ref.name)
    }
    return ref
  }

  fun deleteRitmo(id: String) {
    if (!id.startsWith(RitmoLibrary.USER)) return
    ritmoLibrary.delete(id)
    if (id == _ritmoRef.value?.id) { _ritmoRef.value = null; ritmoDirty = false }  // stays loaded, unsaved
  }

  /** The rhythm in the text notation (arranger design 7.1), for sharing. */
  fun exportRitmo(id: String): String {
    if (id == _ritmoRef.value?.id) _ritmo.value?.let { return RitmoText.format(it) }
    return try { ritmoLibrary.exportText(id) } catch (e: Exception) { log("RITMO não exportou $id: ${e.message}"); "" }
  }

  /** Adds a user rhythm from the text notation; the failure message is in Portuguese, for the screen. */
  fun importRitmo(text: String): Result<RitmoRef> = try {
    Result.success(ritmoLibrary.importText(text))
  } catch (e: RitmoParseException) {
    Result.failure(e)
  } catch (e: Exception) {
    Result.failure(IllegalStateException("Não foi possível importar o ritmo: ${e.message}"))
  }

  /** The part the grid edits ([Parts]); [pattern] is that part (an empty bar when the part is empty). */
  val editPart: StateFlow<Int> = _editPart
  fun setEditPart(p: Int) {
    _editPart.value = p.coerceIn(0, Parts.COUNT - 1)
    syncPattern()
  }
  /** "seguir": while playing, [editPart] follows the part that sounds. */
  val follow: StateFlow<Boolean> = _follow
  fun setFollow(on: Boolean) { _follow.value = on }

  /** An arranger button ([ArrCmd]); ▶/■ stay [setPlaying]. */
  fun command(cmd: Int) { out.arranger(cmd) }

  /** Kit lock: when on, choosing a rhythm changes only P1..P6. */
  val kitLock: StateFlow<Boolean> = _kitLock
  fun setKitLock(on: Boolean) { _kitLock.value = on }

  /** The grid and pads show the percussion (P1..P6) instead of the 10 drum tracks. */
  val showPerc: StateFlow<Boolean> = _showPerc
  fun setShowPerc(on: Boolean) { _showPerc.value = on }

  private fun libraryKitId(id: String) = if (id.startsWith(DrumKitLibrary.FACTORY) || id.startsWith(DrumKitLibrary.USER)) id else DrumKitLibrary.FACTORY + id

  /** Applies the sound of [r]: its kit (when [loadKit] and the lock is open) and its percussion, in one engine load. */
  private fun applySound(r: Ritmo, loadKit: Boolean) {
    var values: FloatArray? = null
    var kitRef: DrumKitRef? = null
    if (loadKit && !_kitLock.value && r.kitId != null) {
      val id = libraryKitId(r.kitId)
      try {
        val file = library.read(id)
        values = DrumKitCodec.toValues(file, params, log)
        kitRef = library.all().firstOrNull { it.id == id } ?: DrumKitRef(id, file.name, file.category)
      } catch (e: Exception) { log("KIT do ritmo não carregou ${r.kitId}: ${e.message}") }
    }
    if (r.perc.any { it != null }) {
      val v = values ?: snapshot()
      r.perc.forEachIndexed { i, name -> if (name != null && !percussion.apply(v, i, name, params)) log("PERCUSSÃO som desconhecido: $name") }
      values = v
    }
    if (values != null) applyKit(values)
    if (kitRef != null) { _kit.value = kitRef; _kitDirty.value = false }
  }

  /**
   * Called after a rhythm is loaded (acomp design 9): [chosen] is true when the user picked it (or the first start
   * loaded the default), false when a session restore brought it back (a restored session also calls it, so the
   * accompaniment can fill layers that have no sound yet). The accompaniment applies the rhythm's suggested layer
   * presets on a choice unless its timbre lock is closed.
   */
  var onRitmoLoaded: ((r: Ritmo, chosen: Boolean) -> Unit)? = null

  private fun loadRitmo(r: Ritmo, ref: RitmoRef?, loadKit: Boolean, applyBpm: Boolean) {
    _ritmo.value = r
    _ritmoRef.value = ref
    ritmoDirty = false
    _editPart.value = if (r.has(Parts.A)) Parts.A else (0 until Parts.COUNT).firstOrNull { r.has(it) } ?: Parts.A
    syncPattern()
    applySound(r, loadKit)
    if (applyBpm) setBpm(r.bpm)
    sendStyle(atBarEnd = _playing.value)
    onRitmoLoaded?.invoke(r, applyBpm)
  }

  // ---- patterns: the grid edits the edit part of the loaded rhythm ----

  /** The edit part's pattern (an empty bar when the part is empty). */
  val pattern: StateFlow<Pattern> = _pattern

  /** Flips a step on or off. */
  fun toggleStep(track: Int, step: Int) = editStep(track, step) { it.copy(on = !it.on) }

  /** Turns a step on or off (painting). */
  fun setStepOn(track: Int, step: Int, on: Boolean) = editStep(track, step) { it.copy(on = on) }

  /** Replaces a whole step (the step detail editor); values are clamped. */
  fun setStep(track: Int, step: Int, s: Step) = editStep(track, step) { s }

  /** Sets a track's own length, 1..64 (polyrhythm). */
  fun setTrackLength(track: Int, length: Int) = editTrack(track) { it.copy(length = length) }
  fun setMute(track: Int, on: Boolean) = editTrack(track) { it.copy(mute = on) }
  fun setSolo(track: Int, on: Boolean) = editTrack(track) { it.copy(solo = on) }

  /** Sets the edit part's length, 1..64. Tracks that followed the old length follow the new one; shorter or longer tracks keep theirs. */
  fun setPatternLength(length: Int) = edit { p ->
    val n = length.coerceIn(1, Pattern.MAX_STEPS)
    p.copy(length = n, tracks = p.tracks.map { if (it.length == p.length) it.copy(length = n) else it })
  }

  /** The bar size of the rhythm in steps (1..64): what a "next bar line" and a fill length count in. */
  fun setBarSteps(n: Int) = editRitmo { it.copy(barSteps = n.coerceIn(1, Pattern.MAX_STEPS)) }

  /** 4 (sixteenths) or 3 (triplets), for every part of the rhythm. */
  fun setStepsPerBeat(n: Int) {
    val v = if (n == 3) 3 else 4
    editRitmo { r -> r.copy(stepsPerBeat = v, parts = r.parts.map { it?.copy(stepsPerBeat = v) }) }
  }

  /** 50..75 %, for every part of the rhythm; only heard with 4 steps per beat. */
  fun setSwing(percent: Int) {
    val v = percent.coerceIn(50, 75)
    editRitmo { r -> r.copy(swing = v, parts = r.parts.map { it?.copy(swing = v) }) }
  }

  /** Turns every step of the edit part off (lengths, mute and solo stay). */
  fun clearPattern() = edit { p -> p.copy(tracks = p.tracks.map { it.copy(steps = List(Pattern.MAX_STEPS) { Step() }) }) }

  private fun editStep(track: Int, step: Int, fn: (Step) -> Step) {
    if (step !in 0 until Pattern.MAX_STEPS) return
    editTrack(track) { t -> t.copy(steps = t.steps.mapIndexed { i, s -> if (i == step) fn(s) else s }) }
  }

  private fun editTrack(track: Int, fn: (Track) -> Track) = edit { p ->
    p.copy(tracks = p.tracks.map { if (it.voice == track) fn(it) else it })
  }

  private fun blank(r: Ritmo): Pattern {
    val e = Pattern.empty()
    return e.copy(length = r.barSteps, stepsPerBeat = r.stepsPerBeat, swing = r.swing, tracks = e.tracks.map { it.copy(length = r.barSteps) })
  }

  private fun patternOf(r: Ritmo, part: Int): Pattern = r.parts.getOrNull(part)?.let(::full) ?: blank(r)

  /** The pattern with all 16 tracks (sessions of 1.2.0 have 12). */
  private fun full(p: Pattern): Pattern =
    if (p.tracks.size >= DrumTracks.COUNT && p.tracks.withIndex().all { (i, t) -> t.voice == i }) p
    else p.copy(tracks = List(DrumTracks.COUNT) { v -> p.tracks.firstOrNull { it.voice == v } ?: Track(voice = v, length = p.length) })

  private fun syncPattern() {
    val r = _ritmo.value ?: return
    _pattern.value = patternOf(r, _editPart.value)
    _harmony.value = shownHarmony(r, _editPart.value)
  }

  // ---- harmony: the HARMONIA grid edits the tonal tracks (BAI, ACO, PAD) of the edit part ----

  /**
   * The tonal tracks of the edit part, for the HARMONIA grid: bass, chord and pad ([com.criapix.volt.accomp.Layers]
   * order). A layer with no track yet shows an empty one whose length is the part's length, so every row can be drawn
   * and edited like a drum track.
   */
  val harmony: StateFlow<Harmony> = _harmony

  /**
   * Sets one step of a tonal track of the edit part. [layer] is 0 bass, 1 chord, 2 pad; [step] is 0..63; the values of
   * [s] are clamped (kind 0..5, velocity 1..127, degree 0..9). A layer with no track starts one of the part's length.
   * Like the drum edits it is copy-on-edit for a factory rhythm, and goes to the engine at once (or at the bar line
   * while a rhythm switch is queued).
   */
  fun setTonalStep(layer: Int, step: Int, s: TStep) {
    if (step !in 0 until Pattern.MAX_STEPS) return
    val c = TStep(s.kind.coerceIn(TStep.REST, TStep.APPROACH_DOWN), s.velocity.coerceIn(1, 127), s.degree.coerceIn(0, 9))
    editTonal(layer) { t -> t.copy(steps = t.steps.mapIndexed { i, old -> if (i == step) c else old }) }
  }

  /**
   * A tap on a cell of the HARMONIA grid: moves the step to the next symbol of [TonalSymbols.CYCLE] for [layer]
   * (BAI `. 1 3 5 7 8 ^ -`, ACO `. x X -`, PAD `. w x -`); a symbol outside the cycle becomes a rest.
   */
  fun cycleTonalStep(layer: Int, step: Int) {
    if (layer !in 0 until 3 || step !in 0 until Pattern.MAX_STEPS) return
    val cur = _harmony.value.layer(layer).steps.getOrNull(step) ?: TStep()
    setTonalStep(layer, step, TonalSymbols.next(layer, cur))
  }

  /** Sets the length of a tonal track of the edit part, 1..64 (it wraps like a drum track; steps beyond it are kept). */
  fun setTonalLength(layer: Int, length: Int) = editTonal(layer) { it.copy(length = length.coerceIn(1, Pattern.MAX_STEPS)) }

  /** Empties a tonal track of the edit part: the layer is silent there until a step is set again. */
  fun clearTonal(layer: Int) {
    if (layer !in 0 until 3) return
    editHarmony { h -> h.withLayer(layer, TonalTrack()) }
  }

  private fun editTonal(layer: Int, fn: (TonalTrack) -> TonalTrack) {
    if (layer !in 0 until 3) return
    editHarmony { h ->
      val t = h.layer(layer).let { if (it.length > 0) it else it.copy(length = _pattern.value.length.coerceIn(1, Pattern.MAX_STEPS)) }
      val next = fn(t)
      val shown = _harmony.value.layer(layer)
      if (next == shown) h else h.withLayer(layer, next)
    }
  }

  private fun editHarmony(fn: (Harmony) -> Harmony) {
    if (saved != null) return  // a preview is playing: the loaded rhythm is not what is heard
    val r = _ritmo.value ?: return
    val part = _editPart.value
    val stored = r.harmony.getOrNull(part)
    val next = fn(stored ?: Harmony())
    // A part with no track at all is stored as null, like a part the text notation gave no tonal line.
    val store = next.takeIf { h -> h.layers.any { it.length > 0 } }
    if (store == stored) return
    commit(r.withHarmony(part, store))
  }

  private fun shownHarmony(r: Ritmo, part: Int): Harmony {
    val h = r.harmony.getOrNull(part) ?: Harmony()
    val len = (r.parts.getOrNull(part)?.length ?: r.barSteps).coerceIn(1, Pattern.MAX_STEPS)
    fun shown(t: TonalTrack) = if (t.length > 0) t else t.copy(length = len)
    return Harmony(shown(h.bass), shown(h.chord), shown(h.pad))
  }

  private fun edit(fn: (Pattern) -> Pattern) = editIn(_editPart.value, fn)

  private fun editIn(part: Int, fn: (Pattern) -> Pattern) {
    if (saved != null) return  // a preview is playing: the loaded rhythm is not what is heard
    val r = _ritmo.value ?: return
    val cur = patternOf(r, part)
    val next = fn(cur).clamped()
    if (next == cur) return
    commit(r.withPart(part, next))
  }

  private fun editRitmo(fn: (Ritmo) -> Ritmo) {
    if (saved != null) return
    val r = _ritmo.value ?: return
    val next = fn(r)
    if (next == r) return
    commit(next)
  }

  /** Stores an edited rhythm (copy-on-edit for a factory one), shows it and posts it to the engine. */
  private fun commit(next: Ritmo) {
    var edited = next
    val ref = _ritmoRef.value
    if (ref != null && !ref.isUser) {
      val copy = ritmoLibrary.create(next.copy(name = ritmoLibrary.copyName(next.name)))
      edited = next.copy(name = copy.name)
      _ritmoRef.value = copy
    }
    _ritmo.value = edited
    ritmoDirty = _ritmoRef.value != null
    syncPattern()
    sendStyle(atBarEnd = queuedSerial != null)
  }

  private fun flushRitmo() {
    val ref = _ritmoRef.value
    val r = _ritmo.value
    if (ritmoDirty && ref != null && ref.isUser && r != null) {
      try { ritmoLibrary.overwrite(ref.id, r) } catch (e: Exception) { log("RITMO não salvou ${ref.id}: ${e.message}") }
    }
    ritmoDirty = false
  }

  private fun sendStyle(atBarEnd: Boolean) {
    val r = _ritmo.value ?: return
    // A queued bar-end switch that could not be sent yet must stay one, even when an edit follows it.
    val bar = atBarEnd || stylePending == true
    val serial = ++serialCounter
    val ok = out.style(r.toStyleInts(serial), bar)
    stylePending = if (ok) null else bar
    if (bar) queuedSerial = serial
  }

  // ---- transport ----

  /** 40..240. */
  val bpm: StateFlow<Float> = _bpm
  fun setBpm(v: Float) {
    val n = v.coerceIn(MIN_BPM, MAX_BPM)
    _bpm.value = n
    out.bpm(n)
  }

  /** Follows the engine: it stops itself after FINAL and starts on SYNC. */
  val playing: StateFlow<Boolean> = _playing
  fun setPlaying(on: Boolean) {
    if (!on) queuedSerial = null  // the engine applies a queued switch when it stops
    _playing.value = on
    out.play(on)
    expectTransport(on)
  }

  private fun expectTransport(on: Boolean) {
    _playing.value = on
    transportWanted = on
    transportDeadline = clock() + TRANSPORT_GRACE_NANOS
    if (!on) queuedSerial = null
  }

  /** REC armed: pads played while the sequencer runs are written into the part that sounds. */
  val rec: StateFlow<Boolean> = _rec
  fun setRec(on: Boolean) { _rec.value = on }

  // ---- pads, MIDI and the engine's live state ----

  /** The track whose parameters the editor shows and whose last hit [scope] returns. */
  val selectedTrack: StateFlow<Int> = _selected
  fun selectTrack(t: Int) {
    val n = t.coerceIn(0, DrumTracks.COUNT - 1)
    _selected.value = n
    out.scopeTrack(n)
  }

  /** The latest [poll] result. */
  val view: StateFlow<EngineView> = _view

  /**
   * A pad touch (UI thread): plays the track and, with REC on and the sequencer running, writes the hit into
   * the nearest step ([quantize]) of the part that sounds, with the touch velocity ([velocity] 0..1 becomes 1..127).
   */
  fun pad(track: Int, velocity: Float) {
    if (track !in 0 until DrumTracks.COUNT) return
    val v = velocity.coerceIn(0f, 1f)
    out.trigger(track, v)
    if (!_rec.value || !_playing.value || queuedSerial != null || saved != null) return  // a queued switch: the position belongs to the old rhythm
    val view = lastView
    if (!view.playing || view.globalStep < 0) return
    val r = _ritmo.value ?: return
    val part = if (view.part in 0 until Parts.COUNT) view.part else _editPart.value
    val pat = patternOf(r, part)
    val t = pat.tracks.firstOrNull { it.voice == track } ?: return
    // The view is up to a frame old: move it forward by the time since the poll, in steps.
    val stepNanos = 60e9 / _bpm.value / pat.stepsPerBeat
    val ahead = ((clock() - lastPollNanos) / stepNanos).coerceIn(0.0, 1.0)
    val pos = view.phase + ahead
    val step = quantize(view.globalStep + pos.toInt(), (pos - pos.toInt()).toFloat(), t.length)
    val vel = (v * 127f).roundToInt().coerceIn(1, 127)
    if (step !in 0 until Pattern.MAX_STEPS) return
    editIn(part) { p -> p.copy(tracks = p.tracks.map { tr -> if (tr.voice == track) tr.copy(steps = tr.steps.mapIndexed { i, s -> if (i == step) s.copy(on = true, velocity = vel) else s }) else tr }) }
  }

  /** A MIDI note on the drum channel: only plays the track. Safe from any thread. */
  override fun drumHit(track: Int, velocity: Float, artic: Int) {
    if (track !in 0 until DrumTracks.COUNT) return
    out.trigger(track, velocity.coerceIn(0f, 1f), artic.coerceIn(0, 3))
  }

  /** Reads the engine state (call once per frame), retries a kit or style the engine queue refused, and publishes [view]. */
  fun poll(): EngineView {
    if (kitPending) kitPending = !out.loadKit(snapshot())
    stylePending?.let { sendStyle(it) }
    out.state(stateBuf)
    val v = EngineView.of(stateBuf)
    lastView = v
    lastPollNanos = clock()
    // Transport: the engine decides (FINAL stops it, SYNC starts it); a request is believed until the engine
    // agrees or a short grace has passed.
    val want = transportWanted
    if (want != null && (v.playing == want || lastPollNanos > transportDeadline)) transportWanted = null
    if (transportWanted == null) _playing.value = v.playing
    // The engine applied the queued rhythm (or stopped, which applies it at once).
    queuedSerial?.let { q -> if (v.serial == q || (!v.playing && transportWanted == null)) queuedSerial = null }
    if (v.variation == Parts.A || v.variation == Parts.B) variationSeen = v.variation
    if (_follow.value && v.playing && v.part in 0 until Parts.COUNT && v.part != _editPart.value) setEditPart(v.part)
    _view.value = v
    return v
  }

  /** The last hit of the selected track, for the editor's drawing; returns the points written. */
  fun scope(buf: FloatArray): Int = out.scope(buf)
  fun peak(): Float = out.peak()

  // ---- session ----

  private fun scratch() = Ritmo(
    name = "Sem título", category = RitmoCategories.MINE, parts = List(Parts.COUNT) { if (it == Parts.A) DefaultBank.patterns()[0] else null },
  )

  /**
   * Loads the saved session into the screen and the engine; without one, the "Rock" rhythm (else the first factory
   * rhythm) with its kit. A 1.2.0 session (with a pattern bank) is migrated once: see [migrate].
   */
  fun restore() {
    val s = if (sessionFile.exists()) runCatching { sessionJson.decodeFromString(DrumSessionFile.serializer(), sessionFile.readText()) }
      .onFailure { log("BATERIA sessão ilegível: ${it.message}") }.getOrNull() else null
    if (s != null) restoreSession(s) else restoreDefault()
    out.bpm(_bpm.value)
  }

  private fun restoreDefault() {
    val refs = ritmoLibrary.all().filter { !it.isUser }
    val ref = refs.firstOrNull { it.id == DEFAULT_RITMO } ?: refs.firstOrNull()
    val r = ref?.let { try { ritmoLibrary.read(it.id) } catch (e: Exception) { log("RITMO inicial ilegível: ${e.message}"); null } }
    if (r != null) {
      loadRitmo(r, ref, loadKit = true, applyBpm = true)
      if (_kit.value == null) library.all().firstOrNull { !it.isUser }?.let { selectKit(it.id) }
    } else {
      library.all().firstOrNull { !it.isUser }?.let { selectKit(it.id) }
      loadRitmo(scratch(), null, loadKit = false, applyBpm = false)
    }
  }

  private fun restoreSession(s: DrumSessionFile) {
    applyKit(DrumKitCodec.toValues(s.kit, params, log))
    _kit.value = s.kitId?.let { id -> library.all().firstOrNull { it.id == id } }
    _kitDirty.value = s.kitDirty
    _bpm.value = s.bpm.coerceIn(MIN_BPM, MAX_BPM)
    _kitLock.value = s.kitLock
    _showPerc.value = s.showPerc
    _follow.value = s.follow
    val sr = s.ritmo
    if (sr != null) {
      val ref = s.ritmoId?.let { ritmoLibrary.ref(it) }
      // A 1.3.0 session of a factory rhythm predates the accompaniment: take the harmony from the shipped file.
      val r = sr.normalized().let { r0 ->
        if (ref == null || ref.isUser || (0 until Parts.COUNT).any { r0.harmonyOf(it) != null }) r0
        else try {
          val f = ritmoLibrary.read(ref.id)
          r0.copy(harmony = f.harmony, presets = f.presets, changeBeats = f.changeBeats, sevenths = f.sevenths)
        } catch (e: Exception) { r0 }
      }
      _ritmo.value = r
      _ritmoRef.value = ref
      ritmoDirty = ref?.isUser == true  // the session may hold edits the file lacks
      _editPart.value = s.editPart.coerceIn(0, Parts.COUNT - 1)
      syncPattern()
      sendStyle(atBarEnd = false)
      onRitmoLoaded?.invoke(r, false)
    } else {
      // A 1.2.0 session: the kit and BPM stand; the selected pattern becomes a rhythm when it was the user's.
      val migrated = if (!s.migrated && s.bank.isNotEmpty()) migrate(s) else emptyMap()
      val slot = s.patternIndex.coerceIn(0, BANK_SIZE - 1)
      val ref = migrated[slot] ?: ritmoLibrary.all().firstOrNull { it.id == DEFAULT_RITMO } ?: ritmoLibrary.all().firstOrNull { !it.isUser }
      val r = ref?.let { try { ritmoLibrary.read(it.id) } catch (e: Exception) { null } }
      if (r != null) loadRitmo(r, ref, loadKit = false, applyBpm = false) else loadRitmo(scratch(), null, loadKit = false, applyBpm = false)
      if (migrated.isNotEmpty() || !s.migrated) persist()  // mark the migration done at once, so a crash cannot repeat it
    }
    if (s.variation == Parts.B && _ritmo.value?.has(Parts.B) == true) { out.arranger(ArrCmd.B); variationSeen = Parts.B }
  }

  /**
   * Turns every user-edited pattern of the old bank into a user rhythm "Padrão NN" (1-based slot) with only part A.
   * A pattern is the user's when it has some step on and differs from the factory pattern of its slot.
   * Returns the rhythm created for each slot.
   */
  private fun migrate(s: DrumSessionFile): Map<Int, RitmoRef> {
    val defaults = DefaultBank.patterns()
    val kitId = s.kitId
    val made = HashMap<Int, RitmoRef>()
    s.bank.take(BANK_SIZE).forEachIndexed { i, raw ->
      val p = raw.clamped()
      if (!p.hasSteps() || sameContent(p, defaults[i])) return@forEachIndexed
      val part = full(p)
      val r = Ritmo(
        name = "Padrão %02d".format(i + 1), category = RitmoCategories.MINE, bpm = s.bpm.coerceIn(MIN_BPM, MAX_BPM),
        meter = meterOf(p.length, p.stepsPerBeat), barSteps = p.length, stepsPerBeat = p.stepsPerBeat, swing = p.swing,
        kitId = kitId, perc = List(6) { null }, parts = List(Parts.COUNT) { if (it == Parts.A) part else null },
      )
      made[i] = ritmoLibrary.create(r)
    }
    return made
  }

  private fun meterOf(barSteps: Int, perBeat: Int) = if (barSteps % perBeat == 0) "${barSteps / perBeat}/4" else "$barSteps/16"

  /** Same bar, same steps; a track missing from one side counts as an empty one. */
  private fun sameContent(a: Pattern, b: Pattern): Boolean {
    if (a.length != b.length || a.stepsPerBeat != b.stepsPerBeat || a.swing != b.swing) return false
    return (0 until DrumTracks.COUNT).all { v ->
      val ta = a.tracks.firstOrNull { it.voice == v }
      val tb = b.tracks.firstOrNull { it.voice == v }
      when {
        ta == null && tb == null -> true
        ta == null || tb == null -> (ta ?: tb)!!.steps.none { it.on }
        else -> ta == tb
      }
    }
  }

  /** Writes drums-session.json (kit values, the rhythm with its edits, variation, lock, BPM, edit part). */
  fun persist() {
    flushRitmo()
    runCatching {
      val k = _kit.value
      val kitFile = DrumKitCodec.fromValues(k?.name ?: "Kit", k?.category ?: "", snapshot(), params)
      val text = sessionJson.encodeToString(
        DrumSessionFile.serializer(),
        DrumSessionFile(
          kitId = k?.id, kitDirty = _kitDirty.value, kit = kitFile, bank = emptyList(), patternIndex = 0, bpm = _bpm.value,
          ritmoId = _ritmoRef.value?.id, ritmo = _ritmo.value, variation = variationSeen, kitLock = _kitLock.value,
          editPart = _editPart.value, follow = _follow.value, showPerc = _showPerc.value, migrated = true,
        ),
      )
      sessionFile.parentFile?.mkdirs()
      val tmp = File(sessionFile.parentFile, sessionFile.name + ".tmp")
      tmp.writeText(text)
      if (!tmp.renameTo(sessionFile)) { sessionFile.delete(); tmp.renameTo(sessionFile) }
    }.onFailure { log("BATERIA não salvou a sessão: ${it.message}") }
  }
}
