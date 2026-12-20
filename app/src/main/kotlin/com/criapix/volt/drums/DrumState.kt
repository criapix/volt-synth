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
  val bank: List<Pattern> = emptyList(),
  val patternIndex: Int = 0,
  val bpm: Float = DrumState.DEFAULT_BPM,
)

/**
 * The drum machine's state: kit parameters (normalized 0..1, as the engine plays them), the 16-pattern bank,
 * transport, REC and the engine's live state. Every change goes through here, so the screen shows what is heard.
 *
 * Threading: everything runs on the UI thread, except [drumHit] (MIDI thread, no state touched).
 * Engine calls that fail because the engine queue is full (kit, pattern) are retried by the next [poll].
 */
class DrumState(
  val params: Params,
  private val out: DrumOut,
  private val library: DrumKitLibrary,
  private val sessionFile: File,
  private val log: (String) -> Unit = {},
  private val clock: () -> Long = System::nanoTime,
) : DrumSink {
  companion object {
    const val DEFAULT_BPM = 100f
    const val MIN_BPM = 40f
    const val MAX_BPM = 240f
    const val BANK_SIZE = DefaultBank.SIZE
    private val sessionJson = Json { ignoreUnknownKeys = true }
  }

  init {
    require(params.all.size >= DrumParam.TRACK_PARAMS_TOTAL) { "drum table has only ${params.all.size} parameters" }
  }

  private val flows = params.all.map { MutableStateFlow(it.toNorm(it.def)) }
  private val _kit = MutableStateFlow<DrumKitRef?>(null)
  private val _kitDirty = MutableStateFlow(false)
  private val _bank = MutableStateFlow(DefaultBank.patterns())
  private val _patternIndex = MutableStateFlow(0)
  private val _pattern = MutableStateFlow(_bank.value[0])
  private val _bpm = MutableStateFlow(DEFAULT_BPM)
  private val _playing = MutableStateFlow(false)
  private val _rec = MutableStateFlow(false)
  private val _selected = MutableStateFlow(0)
  private val _view = MutableStateFlow(EngineView.STOPPED)

  private val stateBuf = IntArray(EngineView.STATE_INTS)
  private var lastView = EngineView.STOPPED
  private var kitPending = false
  private var patternPending: Boolean? = null  // atBarEnd of the pattern send that must be retried
  // A pattern was selected while playing and the engine has not switched to it yet (it switches at the bar
  // line). Until it does, edits of the selected pattern go as bar-end sends too, so they update the queued
  // pattern instead of replacing the one still playing (and a later bar-end message cannot undo them).
  private var switchQueued = false
  private var lastPollNanos = 0L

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
  // SPINE CONTRACT: the UI codes against these signatures; the Kotlin core front implements them
  // (the bodies below are placeholders). Keep the names and meanings; add members if needed.

  private val _ritmo = MutableStateFlow<Ritmo?>(null)
  private val _ritmoRef = MutableStateFlow<RitmoRef?>(null)
  private val _editPart = MutableStateFlow(Parts.A)
  private val _follow = MutableStateFlow(true)
  private val _kitLock = MutableStateFlow(false)
  private val _showPerc = MutableStateFlow(false)

  /** The loaded rhythm, with the user's edits (null: none loaded yet). */
  val ritmo: StateFlow<Ritmo?> = _ritmo
  /** The picker entry of the loaded rhythm (a copy-on-edit moves it to the user's copy). */
  val ritmoRef: StateFlow<RitmoRef?> = _ritmoRef
  /** Every rhythm: factory (by category, in [RitmoCategories] order) then the user's ([RitmoCategories.MINE]). */
  fun ritmos(): List<RitmoRef> = emptyList()
  /** Loads a rhythm: its parts into the engine (at the next bar line while playing), its BPM, its kit (unless
   *  [kitLock]) and its percussion P1..P6. False when it cannot be read. */
  fun selectRitmo(id: String): Boolean = false
  /** Long-press preview in the picker: plays part A of [id] (its kit and percussion) without selecting it. */
  fun previewRitmo(id: String) {}
  /** Ends the preview and restores the selected rhythm, kit and transport. */
  fun stopPreview() {}
  /** User rhythms only. */
  fun renameRitmo(id: String, name: String): RitmoRef? = null
  fun deleteRitmo(id: String) {}
  /** The rhythm in the text notation (arranger design 7.1), for sharing. */
  fun exportRitmo(id: String): String = ""
  /** Adds a user rhythm from the text notation; the failure message is in Portuguese, for the screen. */
  fun importRitmo(text: String): Result<RitmoRef> = Result.failure(IllegalStateException("não implementado"))

  /** The part the grid edits ([Parts]); [pattern] is that part (an empty bar when the part is empty). */
  val editPart: StateFlow<Int> = _editPart
  fun setEditPart(p: Int) { _editPart.value = p.coerceIn(0, Parts.COUNT - 1) }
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

  // ---- patterns ----

  /** The 16 patterns of the bank. */
  val bank: StateFlow<List<Pattern>> = _bank
  /** The selected pattern's slot, 0..15. */
  val patternIndex: StateFlow<Int> = _patternIndex
  /** The selected pattern (always equal to `bank[patternIndex]`). */
  val pattern: StateFlow<Pattern> = _pattern

  /** Selects slot [i]; the engine switches at the end of the bar (at once when stopped). */
  fun selectPattern(i: Int) {
    val idx = i.coerceIn(0, BANK_SIZE - 1)
    _patternIndex.value = idx
    _pattern.value = _bank.value[idx]
    if (_playing.value) switchQueued = true
    sendPattern(atBarEnd = true)
  }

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

  /** Sets the bar length, 1..64. Tracks that followed the old bar length follow the new one; shorter or longer tracks keep theirs. */
  fun setPatternLength(length: Int) = edit { p ->
    val n = length.coerceIn(1, Pattern.MAX_STEPS)
    p.copy(length = n, tracks = p.tracks.map { if (it.length == p.length) it.copy(length = n) else it })
  }

  /** 4 (sixteenths) or 3 (triplets). */
  fun setStepsPerBeat(n: Int) = edit { it.copy(stepsPerBeat = n) }

  /** 50..75 %; only heard with 4 steps per beat. */
  fun setSwing(percent: Int) = edit { it.copy(swing = percent) }

  /** Turns every step of the pattern off (lengths, swing, mute and solo stay). */
  fun clearPattern() = edit { p -> p.copy(tracks = p.tracks.map { it.copy(steps = List(Pattern.MAX_STEPS) { Step() }) }) }

  private fun editStep(track: Int, step: Int, fn: (Step) -> Step) {
    if (step !in 0 until Pattern.MAX_STEPS) return
    editTrack(track) { t -> t.copy(steps = t.steps.mapIndexed { i, s -> if (i == step) fn(s) else s }) }
  }

  private fun editTrack(track: Int, fn: (Track) -> Track) = edit { p ->
    p.copy(tracks = p.tracks.map { if (it.voice == track) fn(it) else it })
  }

  private fun edit(fn: (Pattern) -> Pattern) {
    val cur = _pattern.value
    val next = fn(cur).clamped()
    if (next == cur) return
    _pattern.value = next
    _bank.value = _bank.value.toMutableList().also { it[_patternIndex.value] = next }
    sendPattern(atBarEnd = switchQueued)
  }

  private fun sendPattern(atBarEnd: Boolean) {
    // A queued bar-end switch that could not be sent yet must stay one, even when an edit follows it.
    val bar = atBarEnd || patternPending == true
    patternPending = if (out.pattern(_pattern.value.toInts(), bar)) null else bar
  }

  // ---- transport ----

  /** 40..240. */
  val bpm: StateFlow<Float> = _bpm
  fun setBpm(v: Float) {
    val n = v.coerceIn(MIN_BPM, MAX_BPM)
    _bpm.value = n
    out.bpm(n)
  }

  val playing: StateFlow<Boolean> = _playing
  fun setPlaying(on: Boolean) {
    _playing.value = on
    if (!on) switchQueued = false  // the engine applies a queued switch when it stops
    out.play(on)
  }

  /** REC armed: pads played while the sequencer runs are written into the pattern. */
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
   * the nearest step ([quantize]) with the touch velocity ([velocity] 0..1 becomes 1..127).
   */
  fun pad(track: Int, velocity: Float) {
    if (track !in 0 until DrumTracks.COUNT) return
    val v = velocity.coerceIn(0f, 1f)
    out.trigger(track, v)
    if (!_rec.value || !_playing.value || switchQueued) return  // a queued switch: the position belongs to the old pattern
    val view = lastView
    if (!view.playing || view.globalStep < 0) return
    val t = _pattern.value.tracks.firstOrNull { it.voice == track } ?: return
    // The view is up to a frame old: move it forward by the time since the poll, in steps.
    val stepNanos = 60e9 / _bpm.value / _pattern.value.stepsPerBeat
    val ahead = ((clock() - lastPollNanos) / stepNanos).coerceIn(0.0, 1.0)
    val pos = view.phase + ahead
    val step = quantize(view.globalStep + pos.toInt(), (pos - pos.toInt()).toFloat(), t.length)
    val vel = (v * 127f).roundToInt().coerceIn(1, 127)
    editStep(track, step) { it.copy(on = true, velocity = vel) }
  }

  /** A MIDI note on the drum channel: only plays the track. Safe from any thread. */
  override fun drumHit(track: Int, velocity: Float, artic: Int) {
    if (track !in 0 until DrumTracks.COUNT) return
    out.trigger(track, velocity.coerceIn(0f, 1f), artic.coerceIn(0, 3))
  }

  /** Reads the engine state (call once per frame), retries a kit or pattern the engine queue refused, and publishes [view]. */
  fun poll(): EngineView {
    if (kitPending) kitPending = !out.loadKit(snapshot())
    patternPending?.let { sendPattern(it) }
    out.state(stateBuf)
    val v = EngineView.of(stateBuf)
    // The engine restarts its step count when it switches pattern (or stops): the queued switch happened.
    if (switchQueued && (!v.playing || v.globalStep < lastView.globalStep)) switchQueued = false
    lastView = v
    lastPollNanos = clock()
    _view.value = v
    return v
  }

  /** The last hit of the selected track, for the editor's drawing; returns the points written. */
  fun scope(buf: FloatArray): Int = out.scope(buf)
  fun peak(): Float = out.peak()

  // ---- session ----

  /** Loads the saved session into the screen and the engine; without one, the first factory kit and the default bank. */
  fun restore() {
    val s = if (sessionFile.exists()) runCatching { sessionJson.decodeFromString(DrumSessionFile.serializer(), sessionFile.readText()) }
      .onFailure { log("BATERIA sessão ilegível: ${it.message}") }.getOrNull() else null
    if (s != null) {
      applyKit(DrumKitCodec.toValues(s.kit, params, log))
      _kit.value = s.kitId?.let { id -> library.all().firstOrNull { it.id == id } }
      _kitDirty.value = s.kitDirty
      val bank = (s.bank.map { it.clamped() } + List(BANK_SIZE) { Pattern.empty() }).take(BANK_SIZE)
      _bank.value = bank
      _patternIndex.value = s.patternIndex.coerceIn(0, BANK_SIZE - 1)
      _pattern.value = bank[_patternIndex.value]
      _bpm.value = s.bpm.coerceIn(MIN_BPM, MAX_BPM)
    } else {
      library.all().firstOrNull { !it.isUser }?.let { selectKit(it.id) }
    }
    out.bpm(_bpm.value)
    sendPattern(atBarEnd = false)
  }

  /** Writes drums-session.json (kit values, bank, selected pattern, BPM). */
  fun persist() {
    runCatching {
      val k = _kit.value
      val kitFile = DrumKitCodec.fromValues(k?.name ?: "Kit", k?.category ?: "", snapshot(), params)
      val text = sessionJson.encodeToString(
        DrumSessionFile.serializer(),
        DrumSessionFile(k?.id, _kitDirty.value, kitFile, _bank.value, _patternIndex.value, _bpm.value),
      )
      sessionFile.parentFile?.mkdirs()
      val tmp = File(sessionFile.parentFile, sessionFile.name + ".tmp")
      tmp.writeText(text)
      if (!tmp.renameTo(sessionFile)) { sessionFile.delete(); tmp.renameTo(sessionFile) }
    }.onFailure { log("BATERIA não salvou a sessão: ${it.message}") }
  }
}
