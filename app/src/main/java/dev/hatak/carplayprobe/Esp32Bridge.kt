package dev.hatak.carplayprobe

import android.content.Context
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL

/**
 * Reads the BimmerBridge ESP32 helper's status page. While the phone is joined to the ESP32's
 * "BimmerBridge" Wi-Fi, GET http://192.168.4.1/status returns the handshake state and, once the
 * car has handed them over, the CarPlay SSID/passphrase and the ESP32's transport id.
 *
 * On success this stores the transport id into [ProbeService.PREFS_ESP32] and the car Wi-Fi into
 * [ProbeService.PREFS_CAR_WIFI], so the phone can then rejoin the car's Wi-Fi and run the session.
 */
object Esp32Bridge {
    const val STATUS_URL = "http://192.168.4.1/status"

    data class Status(
        val linkUp: Boolean, val identified: Boolean, val carplay: Boolean,
        val auth: Boolean, val gotWifi: Boolean,
        val ssid: String, val pass: String, val transportId: String, val carModel: String,
    )

    /** Blocking HTTP read — call off the main thread. Returns null if the ESP32 isn't reachable. */
    fun fetch(): Status? = try {
        val c = (URL(STATUS_URL).openConnection() as HttpURLConnection).apply {
            connectTimeout = 2500; readTimeout = 2500
        }
        c.inputStream.bufferedReader().use { it.readText() }.let { body ->
            val j = JSONObject(body)
            Status(
                linkUp = j.optBoolean("link_up"), identified = j.optBoolean("identified"),
                carplay = j.optString("profile") == "carplay", auth = j.optBoolean("auth"),
                gotWifi = j.optBoolean("got_wifi"),
                ssid = j.optString("ssid"), pass = j.optString("pass"),
                transportId = j.optString("transport_id"), carModel = j.optString("car_model"),
            )
        }
    } catch (_: Exception) { null }

    /** Fetch and persist what the ESP32 learned. Returns a short human summary for the log. */
    fun syncInto(ctx: Context): String {
        val s = fetch() ?: return "ESP32 not reachable — join its 'BimmerBridge' Wi-Fi first"
        if (s.transportId.isNotBlank()) ProbeService.setEsp32TransportId(ctx, s.transportId)
        if (s.gotWifi && s.ssid.isNotBlank()) {
            ctx.getSharedPreferences(ProbeService.PREFS_CAR_WIFI, Context.MODE_PRIVATE)
                .edit().putString("ssid", s.ssid).putString("pass", s.pass).apply()
        }
        return buildString {
            append("ESP32: profile=${if (s.carplay) "CarPlay ✅" else "BMW Apps"} ")
            append("auth=${s.auth} ")
            if (s.transportId.isNotBlank()) append("id=${s.transportId} ")
            if (s.gotWifi) append("wifi='${s.ssid}' ✅") else append("(no Wi-Fi yet)")
        }
    }
}
