package com.criapix.volt.drums

import java.io.File
import java.util.UUID
import kotlinx.serialization.json.Json

class RitmoError(message: String) : Exception(message)

/** Factory rhythms shipped with the app: (stem like "brasil/samba", text), in order. */
fun interface RitmoSource { fun list(): List<Pair<String, String>> }

/**
 * Factory rhythms (read-only; ids `factory:<folder>/<file>`) followed by the user's (one JSON file each in
 * [userDir]; ids `user:<uuid>`). Not thread-safe: call from the UI thread.
 */
class RitmoLibrary(factory: RitmoSource, private val userDir: File, private val log: (String) -> Unit = {}) {
  companion object {
    const val FACTORY = "factory:"
    const val USER = "user:"
    private val json = Json { ignoreUnknownKeys = true; encodeDefaults = false }
    /** A file-safe id for a factory rhythm ("brasil-samba"). */
    fun fileSafe(id: String) = id.removePrefix(FACTORY).replace('/', '-')
  }

  private class Entry(val ref: RitmoRef, val ritmo: Ritmo)

  private val factoryEntries: List<Entry> = factory.list().mapNotNull { (stem, text) ->
    try {
      val r = RitmoText.parse(text)
      Entry(RitmoRef(FACTORY + stem.removePrefix(FACTORY), r.name, r.category, r.bpm, r.meter, false), r)
    } catch (e: Exception) { log("RITMO $stem ilegível: ${e.message}"); null }
  }.sortedWith(compareBy({ RitmoCategories.ALL.indexOf(it.ref.category).let { i -> if (i < 0) 99 else i } }, { it.ref.id }))
  private var cache: List<RitmoRef>? = null

  /** Every rhythm: factory by category, then the user's by name. */
  fun all(): List<RitmoRef> = cache ?: (factoryEntries.map { it.ref } + userRefs()).also { cache = it }

  fun factoryRitmos(): List<Pair<RitmoRef, Ritmo>> = factoryEntries.map { it.ref to it.ritmo }

  fun read(id: String): Ritmo = when {
    id.startsWith(FACTORY) -> factoryEntries.firstOrNull { it.ref.id == id }?.ritmo
    id.startsWith(USER) -> fileOf(id).takeIf { it.exists() }?.let { json.decodeFromString(Ritmo.serializer(), it.readText()).normalized() }
    else -> null
  } ?: throw RitmoError("Ritmo não encontrado")

  fun ref(id: String): RitmoRef? = all().firstOrNull { it.id == id }

  /** A user name that does not clash: [name], else "[name] 2", "[name] 3"... */
  fun uniqueName(name: String): String = numbered(name, " ")

  /** "Nome (meu)", "Nome (meu 2)"... for the copy of a factory rhythm. */
  fun copyName(base: String): String {
    val taken = userNames()
    if ("$base (meu)" !in taken) return "$base (meu)"
    var i = 2
    while ("$base (meu $i)" in taken) i++
    return "$base (meu $i)"
  }

  private fun numbered(name: String, sep: String): String {
    val taken = userNames()
    if (name !in taken) return name
    var i = 2
    while ("$name$sep$i" in taken) i++
    return "$name$sep$i"
  }

  private fun userNames(): Set<String> = all().filter { it.isUser }.map { it.name }.toSet()

  /** Saves [r] as a new user rhythm (the name is made unique). */
  fun create(r: Ritmo): RitmoRef {
    val named = r.copy(name = uniqueName(r.name.ifBlank { "Ritmo" }))
    val stem = UUID.randomUUID().toString()
    write(File(userDir, "$stem.json"), named)
    return RitmoRef(USER + stem, named.name, RitmoCategories.MINE, named.bpm, named.meter, true)
  }

  fun overwrite(id: String, r: Ritmo) {
    require(id.startsWith(USER)) { "factory rhythms are read-only" }
    write(fileOf(id), r)
  }

  fun rename(id: String, name: String): RitmoRef? {
    if (!id.startsWith(USER) || name.isBlank()) return null
    val f = fileOf(id)
    if (!f.exists()) return null
    val old = read(id)
    val clean = name.trim()
    val final = if (clean == old.name) clean else uniqueName(clean)
    write(f, old.copy(name = final))
    return ref(id)
  }

  fun delete(id: String) {
    require(id.startsWith(USER)) { "factory rhythms are read-only" }
    fileOf(id).delete()
    cache = null
  }

  /** Adds a user rhythm from the text notation. Throws [RitmoParseException]. */
  fun importText(text: String): RitmoRef = create(RitmoText.parse(text))

  fun exportText(id: String): String = RitmoText.format(read(id))

  private fun userRefs(): List<RitmoRef> = userDir.listFiles { f -> f.name.endsWith(".json") }.orEmpty()
    .mapNotNull { f ->
      runCatching { json.decodeFromString(Ritmo.serializer(), f.readText()) }.getOrNull()
        ?.let { RitmoRef(USER + f.name.removeSuffix(".json"), it.name, RitmoCategories.MINE, it.bpm, it.meter, true) }
    }
    .sortedWith(compareBy(String.CASE_INSENSITIVE_ORDER) { it.name })

  private fun write(f: File, r: Ritmo) {
    userDir.mkdirs()
    val tmp = File(userDir, f.name + ".tmp")
    tmp.writeText(json.encodeToString(Ritmo.serializer(), r))
    if (!tmp.renameTo(f)) { f.delete(); tmp.renameTo(f) }
    cache = null
  }

  private fun fileOf(id: String) = File(userDir, id.removePrefix(USER) + ".json")
}

/** Pads the parts, perc, tonal tracks and preset lists of a rhythm read from disk to their full sizes (old files lack the tonal fields). */
internal fun Ritmo.normalized(): Ritmo = copy(
  perc = List(6) { perc.getOrNull(it) },
  parts = List(Parts.COUNT) { parts.getOrNull(it)?.clamped() },
  harmony = List(Parts.COUNT) { harmony.getOrNull(it) },
  presets = List(3) { presets.getOrNull(it) },
)
