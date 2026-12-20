package com.criapix.volt.drums

import com.criapix.volt.Params
import java.io.File
import java.util.Locale
import java.util.UUID
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/** A drum kit file (the .json files in assets/drumkits, user kits): real values by parameter name of the drum table. */
@Serializable
data class DrumKitFile(
  val format: String = DrumKitCodec.FORMAT,
  val version: Int = 1,
  val name: String,
  val category: String = "",
  val values: Map<String, Float> = emptyMap(),
)

class DrumKitError(message: String) : Exception(message)

object DrumKitCodec {
  const val FORMAT = "volt-drumkit"
  private val json = Json { ignoreUnknownKeys = true; prettyPrint = true; encodeDefaults = true }

  fun decode(text: String): DrumKitFile {
    val f = try { json.decodeFromString(DrumKitFile.serializer(), text.removePrefix("﻿")) }
    catch (e: Exception) { throw DrumKitError("Kit inválido") }
    if (f.format != FORMAT) throw DrumKitError("Não é um kit de bateria")
    return f
  }

  fun encode(f: DrumKitFile): String = json.encodeToString(DrumKitFile.serializer(), f)

  /** Normalized values by parameter id: defaults for what is missing, clamped; unknown names are ignored (logged). */
  fun toValues(f: DrumKitFile, params: Params, log: (String) -> Unit = {}): FloatArray {
    for (k in f.values.keys) if (params[k] == null) log("KIT parâmetro desconhecido ignorado: $k")
    return FloatArray(params.all.size) { i ->
      val p = params.all[i]
      val v = f.values[p.name]
      if (v == null || !v.isFinite()) p.toNorm(p.def) else p.toNorm(v)
    }
  }

  /** A complete file (every parameter, in table order) from normalized values. */
  fun fromValues(name: String, category: String, values: FloatArray, params: Params): DrumKitFile =
    DrumKitFile(FORMAT, 1, name, category, params.all.associate { it.name to round5(it.toReal(values[it.id])) })

  private fun round5(v: Float): Float = String.format(Locale.ROOT, "%.5g", v).toFloat()
}

data class DrumKitRef(val id: String, val name: String, val category: String) {
  val isUser: Boolean get() = id.startsWith(DrumKitLibrary.USER)
}

/** Factory kits shipped with the app: (file stem, JSON text), in order. */
fun interface DrumKitSource { fun list(): List<Pair<String, String>> }

/**
 * Factory kits (read-only, in file order; ids `factory:<stem>`) followed by the user's kits (one JSON file
 * each in [userDir]; ids `user:<uuid>`). Not thread-safe: call from the UI thread.
 */
class DrumKitLibrary(factory: DrumKitSource, private val userDir: File) {
  companion object {
    const val FACTORY = "factory:"
    const val USER = "user:"
  }

  private val factoryKits: List<Pair<DrumKitRef, DrumKitFile>> = factory.list().mapNotNull { (stem, text) ->
    runCatching { DrumKitCodec.decode(text) }.getOrNull()?.let { DrumKitRef(FACTORY + stem.removePrefix(FACTORY), it.name, it.category) to it }
  }
  private var cache: List<DrumKitRef>? = null

  fun all(): List<DrumKitRef> = cache ?: (factoryKits.map { it.first } + userRefs()).also { cache = it }

  fun read(id: String): DrumKitFile = when {
    id.startsWith(FACTORY) -> factoryKits.firstOrNull { it.first.id == id }?.second
    id.startsWith(USER) -> fileOf(id).takeIf { it.exists() }?.let { DrumKitCodec.decode(it.readText()) }
    else -> null
  } ?: throw DrumKitError("Kit não encontrado")

  fun create(f: DrumKitFile): DrumKitRef {
    val stem = UUID.randomUUID().toString()
    write(File(userDir, "$stem.json"), f)
    return DrumKitRef(USER + stem, f.name, f.category)
  }

  fun overwrite(id: String, f: DrumKitFile) {
    require(id.startsWith(USER)) { "factory kits are read-only" }
    write(fileOf(id), f)
  }

  fun delete(id: String) {
    require(id.startsWith(USER)) { "factory kits are read-only" }
    fileOf(id).delete()
    cache = null
  }

  private fun userRefs(): List<DrumKitRef> = userDir.listFiles { f -> f.name.endsWith(".json") }.orEmpty()
    .mapNotNull { f ->
      runCatching { DrumKitCodec.decode(f.readText()) }.getOrNull()
        ?.let { DrumKitRef(USER + f.name.removeSuffix(".json"), it.name, it.category) }
    }
    .sortedWith(compareBy(String.CASE_INSENSITIVE_ORDER) { it.name })

  private fun write(f: File, kit: DrumKitFile) {
    userDir.mkdirs()
    val tmp = File(userDir, f.name + ".tmp")
    tmp.writeText(DrumKitCodec.encode(kit))
    if (!tmp.renameTo(f)) { f.delete(); tmp.renameTo(f) }
    cache = null
  }

  private fun fileOf(id: String) = File(userDir, id.removePrefix(USER) + ".json")
}
