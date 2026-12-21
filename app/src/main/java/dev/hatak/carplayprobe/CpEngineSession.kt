package dev.hatak.carplayprobe

import android.content.Context
import android.net.Network
import android.net.nsd.NsdManager
import android.net.nsd.NsdServiceInfo
import android.os.Build
import android.os.Handler
import android.os.Looper
import java.net.Inet4Address
import java.util.concurrent.Executors
import kotlin.concurrent.thread

/**
 * Drives the from-scratch CarPlay source engine ([NativeEngine], libcarplay_engine.so) for a Wi-Fi
 * session, as the open-source replacement for the box's Shark libraries. The app's existing Bluetooth
 * iAP2 + Wi-Fi join get the phone onto the car's AP; this then advertises the phone, finds the car, and
 * hands off to the engine, feeding it the [ScreenEncoder] H.264.
 *
 * Uses the joined car Network explicitly for discovery on Android 13 and later.
 */
object CpEngineSession {
    @Volatile private var handle = 0L
    /** The CarPlay screen size the car reported in GET /info (during connect), or null. */
    @Volatile var carDisplay: Pair<Int, Int>? = null
    @Volatile private var started = false
    private lateinit var log: (String) -> Unit
    // Held so stop() can release them: a dropped session must leave nothing behind, or the car's reconnect
    // meets the old engine ("already running") and the picture never comes back.
    private var advertiser: NsdCarplayAdvertiser? = null
    private var nsd: NsdManager? = null
    private var discovery: NsdManager.DiscoveryListener? = null
    private var generation = 0L
    private var connecting = false
    private val mainHandler = Handler(Looper.getMainLooper())
    private var discoveryTimeout: Runnable? = null

    /** Called once the phone is on the car's Wi-Fi (process bound to that network). */
    @Synchronized
    fun start(ctx: Context, deviceId: String, network: Network, logFn: (String) -> Unit) {
        if (started) { logFn("cpengine: already running"); return }
        started = true
        val session = ++generation
        log = logFn
        log("cpengine: starting on car network=$network with Bluetooth identity=$deviceId")
        CarStatus.set("On the car's Wi-Fi - discovering CarPlay")
        if (!prepare(ctx, deviceId)) {
            CarStatus.set("CarPlay startup failed. Save the log, then stop and retry.")
            stop()
            return
        }

        // Advertise the phone's _carplay-ctrl so the car connects to our :49431 listener during pairing.
        runCatching { NsdCarplayAdvertiser(ctx, log, network).also { it.register(49431, deviceId); advertiser = it } }
            .onFailure { log("cpengine: advertise failed: $it") }

        // Browse for the car's _airplay._tcp (port 7000) and connect the engine to the first one found.
        val mgr = ctx.getSystemService(Context.NSD_SERVICE) as? NsdManager
        if (mgr == null) { log("cpengine: NsdManager unavailable"); stop(); return }
        val app = ctx.applicationContext
        val listener = object : NsdManager.DiscoveryListener {
            override fun onDiscoveryStarted(t: String) { log("cpengine: browsing $t") }
            override fun onServiceFound(info: NsdServiceInfo) {
                synchronized(this@CpEngineSession) {
                    if (!started || session != generation) return
                    log("cpengine: found '${info.serviceName}' ${info.serviceType}")
                    resolve(mgr, info, app, deviceId, session)
                }
            }
            override fun onServiceLost(info: NsdServiceInfo) {}
            override fun onDiscoveryStopped(t: String) {}
            override fun onStartDiscoveryFailed(t: String, e: Int) { log("cpengine: browse failed $e") }
            override fun onStopDiscoveryFailed(t: String, e: Int) {}
        }
        nsd = mgr; discovery = listener
        runCatching {
            if (Build.VERSION.SDK_INT >= 33) {
                mgr.discoverServices("_airplay._tcp", NsdManager.PROTOCOL_DNS_SD, network, ctx.mainExecutor, listener)
            } else {
                log("cpengine: Android 12 uses unscoped NSD; process binding alone does not scope system discovery")
                mgr.discoverServices("_airplay._tcp", NsdManager.PROTOCOL_DNS_SD, listener)
            }
        }
            .onFailure { log("cpengine: discoverServices threw $it") }
        discoveryTimeout = Runnable {
            synchronized(this@CpEngineSession) {
                if (started && session == generation && !connecting) {
                    log("cpengine: no resolved car service after 30s; this is NOT proof of an Apple-vendor gate. Check identity, network discovery and Bluetooth negotiation.")
                    CarStatus.set("Car Wi-Fi joined; no CarPlay service resolved yet. Save the log.")
                }
            }
        }.also { mainHandler.postDelayed(it, 30_000) }
    }

    @Volatile private var resolving = false
    private fun resolve(mgr: NsdManager, info: NsdServiceInfo, ctx: Context, deviceId: String, session: Long) {
        if (connecting || resolving) return
        resolving = true
        val l = object : NsdManager.ResolveListener {
            override fun onResolveFailed(i: NsdServiceInfo, e: Int) {
                synchronized(this@CpEngineSession) {
                    if (session != generation) return
                    resolving = false
                    log("cpengine: resolve failed $e")
                }
            }
            override fun onServiceResolved(r: NsdServiceInfo) {
                synchronized(this@CpEngineSession) {
                    if (!started || session != generation) return
                    resolving = false
                    @Suppress("DEPRECATION")
                    val address = if (Build.VERSION.SDK_INT >= 34) {
                        r.hostAddresses.firstOrNull { it is Inet4Address }
                    } else {
                        r.host?.takeIf { it is Inet4Address }
                    }
                    val host = address?.hostAddress
                    if (host == null || r.port !in 1..65535) {
                        log("cpengine: resolved service has no usable IPv4 address/port (native engine requires IPv4)")
                        return
                    }
                    if (connecting) return
                    log("cpengine: car resolved -> $host:${r.port}")
                    connect(ctx, deviceId, host, r.port)
                }
            }
        }
        runCatching { mgr.resolveService(info, l) }.onFailure { resolving = false; log("cpengine: resolveService threw $it") }
    }

    /** Desk test: connect straight to a known host[:port] (e.g. the Mac fake car), skipping discovery. */
    @Synchronized
    fun connectDirect(ctx: Context, deviceId: String, hostPort: String, logFn: (String) -> Unit) {
        if (started) { logFn("cpengine: already running; stop before a direct connection"); return }
        log = logFn
        started = true
        ++generation
        val host = hostPort.substringBefore(':')
        val port = hostPort.substringAfter(':', "7000").toIntOrNull() ?: 7000
        log("cpengine: direct connect to $host:$port (desk test)")
        connect(ctx.applicationContext, deviceId, host, port)
    }

    private fun prepare(ctx: Context, deviceId: String): Boolean {
        handle = try { NativeEngine.create(deviceId, "iPhone9,4") } catch (e: LinkageError) {
            log("cpengine: native engine unavailable: $e"); 0L
        }
        if (handle == 0L) { log("cpengine: engine create failed"); return false }
        if (NativeEngine.listen(handle) != 0) {
            log("cpengine: control listener failed; not advertising a closed port")
            return false
        }
        carDisplay = null
        ScreenEncoder.appContext = ctx
        appCtx = ctx.applicationContext
        return true
    }

    private fun connect(ctx: Context, deviceId: String, host: String, port: Int = 7000) {
        if (connecting) return
        if (handle == 0L && !prepare(ctx, deviceId)) { stop(); return }
        connecting = true
        val h = handle
        val session = generation
        discoveryTimeout?.let { mainHandler.removeCallbacks(it) }; discoveryTimeout = null
        thread(name = "cpengine-connect") {
            val rc = runCatching { NativeEngine.connect(h, host, port) }
                .onFailure { log("cpengine: connect threw $it") }.getOrDefault(-99)
            synchronized(this@CpEngineSession) {
                if (!started || session != generation || h != handle) return@thread
                log("cpengine: connect($host:$port) rc=$rc")
                if (rc == 0) {
                    ScreenEncoder.engineHandle = h
                    AudioCapture.engineHandle = h
                    val (width, height) = encodeSize(carDisplay)
                    log("cpengine: car screen ${carDisplay?.let { "${it.first}x${it.second}" } ?: "not reported"} -> encoding ${width}x$height")
                    ScreenEncoder.width = width; ScreenEncoder.height = height
                    runCatching { ScreenEncoder.start(width, height) }.onFailure { log("cpengine: encoder start failed $it") }
                    runCatching { ProbeService.instance?.keepScreenOn(true) }
                    log("cpengine: session up — streaming screen, audio + touch routed to the engine")
                } else {
                    CarStatus.set("CarPlay handshake failed (code $rc). Save the log, then stop and retry.")
                    stop()
                }
            }
        }
    }

    /**
     * The encoder size for the car's reported screen, even; else the i8's. A screen bigger than 1920x1080 (the
     * largest Android Auto renders) is scaled down to fit it with its shape kept; the car scales it back up.
     */
    internal fun encodeSize(d: Pair<Int, Int>?): Pair<Int, Int> {
        val (w0, h0) = d ?: return 1280 to 480
        if (w0 !in 320..4096 || h0 !in 240..2160) return 1280 to 480
        val k = minOf(1.0, 1920.0 / w0, 1080.0 / h0)
        return ((w0 * k).toInt() and 1.inv()) to ((h0 * k).toInt() and 1.inv())
    }

    // ---- iAP2 over the Wi-Fi session -------------------------------------------------------------
    // After RECORD the BMW moves iAP2 onto the session: it sends the detect, then (once echoed) a link SYN,
    // and expects the full device side — SYN+ACK, IDPS, identification, auth — exactly as the box does over
    // Wi-Fi (box real-car log 2026-10-16 14:28:35: "WIFI-iAP2 iAP2 link: established (answered car SYN)"),
    // and the box session then ran 15 minutes. Without it the car drops the session 10 s after it starts
    // (car test 2026-10-17 21:14: five drops at 10.0-10.4 s). The fake car never pushes that SYN, which is why
    // a box capture taken against it showed only the 6-byte echo and misled 8166ff2 into removing this.
    // The box's iAP2-over-Wi-Fi engine and settings; replies go out through NativeEngine.sendIap on the
    // engine's control link. The native engine already echoes the detect, so this one does not again.
    private val iapExec = Executors.newSingleThreadExecutor { r -> Thread(r, "cpengine-iap2") }
    private val iapDetector = Iap2Stream()
    @Volatile private var iap2: Iap2LinkEngine? = null
    @Volatile private var appCtx: Context? = null
    @Volatile private var carFeatures: CarFeatures? = null

    /** Called by NativeEngine.onCommand with one iAPSendMessage payload the car sent on the session. */
    fun onCarIap(data: ByteArray) {
        val h = handle
        if (h == 0L) return
        iapExec.execute {
            try {
                if (iapDetector.countDetects(data, data.size) > 0) {
                    // A detect starts (or restarts) the link on this transport: fresh engine.
                    iap2?.stop()
                    carFeatures?.stop()
                    val features = appCtx?.let { c -> CarFeatures(c, send = { b -> iapExec.execute { iap2?.sendUpdate(b) } }, log = log) }
                    carFeatures = features
                    iap2 = Iap2LinkEngine(
                        mode = Iap2LinkEngine.Mode.DRIVE,
                        send = { d, _ -> NativeEngine.sendIap(h, d) },
                        log = { log("WIFI-iAP2 $it") },
                        logLines = { it.forEach { l -> log("WIFI-iAP2 $l") } },
                        onWifiConfig = null,
                        synAckHandshake = true,
                        requestWifiAfterAuth = false,
                        onNowPlaying = { req -> onCarNowPlaying(req) },
                        onReady = { iapExec.execute { features?.onAuthenticated(iap2?.carAccepts ?: emptySet()) } },
                        onCarMessage = { msg -> features?.onCarMessage(msg) },
                    )
                    log("cpengine: iAP2 detect over the session — echoed; driving the Wi-Fi iAP2 link like the box")
                }
                iap2?.onReceived(data, data.size)
            } catch (t: Throwable) { log("cpengine: iap2 handling failed: $t") }
        }
    }

    /** The car started (or, null, stopped) now-playing updates: feed it the phone's track info. */
    private fun onCarNowPlaying(req: Iap2Control.NowPlayingRequest?) {
        val c = appCtx
        if (req == null || c == null) { NowPlaying.stop(); return }
        var wasPlaying = false
        NowPlaying.start(c) { t ->
            // Only a change to playing (not every update while playing) asks the car for main audio back.
            val playing = t?.status == Iap2Control.NP_PLAYING
            if (playing && !wasPlaying) CarTouch.onPhonePlaying()
            wasPlaying = playing
            val body = Iap2Control.nowPlayingUpdate(req, t)
            iapExec.execute { iap2?.sendNowPlaying(body) }
        }
    }

    /** Tear the session down completely (engine, Bonjour advert, browse) so the next start() is clean. */
    @Synchronized
    fun stop() {
        ++generation
        connecting = false
        discoveryTimeout?.let { mainHandler.removeCallbacks(it) }; discoveryTimeout = null
        val wasRunning = started
        val h = handle; handle = 0L; ScreenEncoder.engineHandle = 0L; AudioCapture.engineHandle = 0L
        // First make every engine call return (sends blocked on a dying link, the iAP2 link's own sends), so the
        // iAP2 stop below doesn't wait on them; destroy then frees it once no thread is inside.
        if (h != 0L) runCatching { NativeEngine.shutdown(h) }
        started = false; resolving = false
        discovery?.let { l -> nsd?.let { m -> runCatching { m.stopServiceDiscovery(l) } } }
        discovery = null; nsd = null
        advertiser?.let { runCatching { it.unregister() } }; advertiser = null
        iap2?.stop(); iap2 = null
        NowPlaying.stop()
        carFeatures?.stop(); carFeatures = null
        if (h != 0L) runCatching { NativeEngine.destroy(h) }
        if (wasRunning && ::log.isInitialized) log("cpengine: stopped (engine destroyed, advert + browse released)")
    }
}
