package dev.hatak.carplayprobe

import java.util.Locale

internal object BtIdentity {
    fun normalize(input: String?): String? {
        val hex = input?.uppercase(Locale.ROOT)
            ?.filterNot { it == ':' || it == '-' || it.isWhitespace() } ?: return null
        if (hex.length != 12 || hex.any { it !in "0123456789ABCDEF" }) return null
        val mac = hex.chunked(2).joinToString(":")
        return mac.takeUnless {
            it == "02:00:00:00:00:00" || it == "00:00:00:00:00:00" || it == "FF:FF:FF:FF:FF:FF"
        }
    }

    fun resolve(detected: String?, manual: String?, preferManual: Boolean): String? {
        val saved = normalize(manual)
        return if (preferManual) saved else normalize(detected) ?: saved
    }
}
