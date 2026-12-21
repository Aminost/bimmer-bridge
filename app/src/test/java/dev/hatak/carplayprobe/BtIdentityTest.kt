package dev.hatak.carplayprobe

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class BtIdentityTest {
    private val detected = "10:20:30:40:50:60"
    private val manual = "A0:B0:C0:D0:E0:F0"

    @Test fun acceptsDocumentedFormats() {
        listOf("a0:b0:c0:d0:e0:f0", "a0-b0-c0-d0-e0-f0", "A0B0C0D0E0F0", " a0 b0 c0 d0 e0 f0 ")
            .forEach { assertEquals(manual, BtIdentity.normalize(it)) }
    }

    @Test fun rejectsRedactedEmptyAndMalformedAddresses() {
        listOf(null, "", "02:00:00:00:00:00", "00:00:00:00:00:00", "FF:FF:FF:FF:FF:FF",
            "A0:B0:C0:D0:E0", "A0:B0:C0:D0:E0:GG", "A0:B0:C0:D0:E0:F0!", "not an address")
            .forEach { assertNull(BtIdentity.normalize(it)) }
    }

    @Test fun hiddenAddressHasNoFabricatedFallback() {
        assertNull(BtIdentity.resolve(null, null, false))
        assertNull(BtIdentity.resolve("02:00:00:00:00:00", null, false))
    }

    @Test fun detectedIdentityWinsUnlessExplicitlyOverridden() {
        assertEquals(detected, BtIdentity.resolve(detected, manual, false))
        assertEquals(manual, BtIdentity.resolve(detected, manual, true))
    }

    @Test fun savedAddressIsUsedWhenAndroidHidesIdentity() {
        assertEquals(manual, BtIdentity.resolve(null, manual, false))
        assertEquals(manual, BtIdentity.resolve("02:00:00:00:00:00", manual, false))
    }

    @Test fun manualModeRequiresValidSavedAddress() {
        assertNull(BtIdentity.resolve(detected, null, true))
        assertNull(BtIdentity.resolve(detected, "invalid", true))
    }
}
