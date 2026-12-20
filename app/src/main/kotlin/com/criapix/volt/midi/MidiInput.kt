package com.criapix.volt.midi

import android.content.Context
import android.media.midi.MidiDevice
import android.media.midi.MidiDeviceInfo
import android.media.midi.MidiDeviceStatus
import android.media.midi.MidiManager
import android.media.midi.MidiOutputPort
import android.media.midi.MidiReceiver
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import com.criapix.volt.AppLog
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import java.util.concurrent.atomic.AtomicLong

/** Every MIDI device that sends (USB and paired BLE keyboards) feeds [sink] (the MidiRouter). */
class MidiInput(
  context: Context,
  private val onDisconnect: () -> Unit = {},  // a device went away: release every note
  private val sink: (ByteArray, Int, Int) -> Unit,
) {
  private val manager = context.getSystemService(Context.MIDI_SERVICE) as? MidiManager
  private val handler = Handler(Looper.getMainLooper())
  private val open = HashMap<Int, Pair<MidiDevice, List<MidiOutputPort>>>()
  private val pending = HashSet<Int>()  // ids being opened (openDevice is async)
  private var generation = 0  // bumped by start()/stop(); main thread only
  private val _count = MutableStateFlow(0)
  val count: StateFlow<Int> = _count

  // raw-byte diagnostics: written on the MIDI thread, read on main
  private val bytes = AtomicLong(0)
  private val lastRxMs = AtomicLong(0)
  private val lastErrMs = AtomicLong(0)
  val bytesReceived: Long get() = bytes.get()
  private var lastTickBytes = 0L
  private var silentLogged = false

  private val tick = object : Runnable {
    override fun run() {
      val cur = bytes.get()
      if (cur != lastTickBytes) {
        AppLog.log("MIDI bytes recebidos: $cur (+${cur - lastTickBytes} nos últimos 10 s)")
        lastTickBytes = cur
        silentLogged = false
      } else if (cur > 0 && !silentLogged) {
        AppLog.log("MIDI sem bytes há ${(SystemClock.elapsedRealtime() - lastRxMs.get()) / 1000} s (total $cur; ${open.size} dispositivo(s))")
        silentLogged = true
      }
      handler.postDelayed(this, TICK_MS)
    }
  }

  private val callback = object : MidiManager.DeviceCallback() {
    override fun onDeviceAdded(device: MidiDeviceInfo) = connect(device)
    override fun onDeviceRemoved(device: MidiDeviceInfo) = disconnect(device.id)
    override fun onDeviceStatusChanged(status: MidiDeviceStatus) {
      val info = status.deviceInfo
      val counts = (0 until info.outputPortCount).map { status.getOutputPortOpenCount(it) }
      AppLog.log("MIDI status: id ${info.id}, saídas abertas $counts")
    }
  }

  private val receiver = object : MidiReceiver() {
    override fun onSend(msg: ByteArray, offset: Int, count: Int, timestamp: Long) {
      bytes.addAndGet(count.toLong())
      lastRxMs.set(SystemClock.elapsedRealtime())
      try {
        sink(msg, offset, count)
      } catch (t: Throwable) {  // never let it escape into the framework's port thread
        val now = SystemClock.elapsedRealtime()
        if (now - lastErrMs.get() > 2000) { lastErrMs.set(now); AppLog.log("MIDI erro no sink: $t") }
      }
    }
  }

  fun start() {
    val m = manager ?: return
    generation++
    pending.clear()
    lastTickBytes = bytes.get()
    silentLogged = false
    m.registerDeviceCallback(callback, handler)
    handler.removeCallbacks(tick)
    handler.postDelayed(tick, TICK_MS)
    m.devices.forEach(::connect)
  }

  fun stop() {
    generation++
    pending.clear()
    handler.removeCallbacks(tick)
    manager?.unregisterDeviceCallback(callback)
    open.keys.toList().forEach(::disconnect)
  }

  /** Manual recovery: tear everything down and open all devices again. Main thread. */
  fun reconnect() {
    AppLog.log("MIDI reconectar (manual)")
    stop()
    start()
  }

  private fun connect(info: MidiDeviceInfo) {
    val id = info.id
    if (info.outputPortCount == 0 || open.containsKey(id) || id in pending) return
    val gen = generation
    pending.add(id)
    manager?.openDevice(info, { dev ->
      pending.remove(id)
      if (dev == null) { AppLog.log("MIDI falha ao abrir o dispositivo id $id"); return@openDevice }
      if (gen != generation || open.containsKey(id)) {
        runCatching { dev.close() }
        AppLog.log("MIDI abertura descartada (id $id): ${if (gen != generation) "stop/start durante a abertura" else "já aberto"}")
        return@openDevice
      }
      val ports = (0 until info.outputPortCount).mapNotNull { dev.openOutputPort(it) }
      if (ports.isEmpty()) {
        AppLog.log("MIDI nenhuma porta de saída abriu: id $id (${info.outputPortCount} declarada(s))")
        runCatching { dev.close() }
        return@openDevice
      }
      ports.forEach { it.connect(receiver) }
      open[id] = dev to ports
      _count.value = open.size
      AppLog.log("MIDI conectado: ${info.properties.getString(MidiDeviceInfo.PROPERTY_NAME)} (id $id, ${ports.size}/${info.outputPortCount} saída(s) abertas); total ${open.size}")
    }, handler)
  }

  private fun disconnect(id: Int) {
    open.remove(id)?.let { (dev, ports) ->
      ports.forEach { runCatching { it.disconnect(receiver); it.close() } }
      runCatching { dev.close() }
      AppLog.log("MIDI desconectado: dispositivo id $id; restam ${open.size}")
      onDisconnect()
    }
    _count.value = open.size
  }

  private companion object { const val TICK_MS = 10_000L }
}
