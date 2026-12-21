package dev.hatak.carplayprobe

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class CarStatusTest {
    @Test fun missingIdentityIsVisibleBeforeServiceStarts() {
        val view = CarStatus.view("Save this phone's Bluetooth address in the app before starting.", false)
        assertTrue(view.needsYou)
        assertEquals("Phone Bluetooth address needed", view.title)
    }

    @Test fun discoveryTimeoutDoesNotClaimPlayingOrManufacturerRejection() {
        val view = CarStatus.view("Car Wi-Fi joined; no CarPlay service resolved yet. Save the log.", true)
        assertEquals(CarStatus.Stage.CARPLAY, view.stage)
        assertEquals(2, view.step)
        assertFalse(view.hint.contains("Apple"))
    }

    @Test fun wifiLossAndHandshakeFailureShowProblems() {
        assertTrue(CarStatus.view("Car Wi-Fi lost. Stop and start again to reconnect.", true).problem)
        assertTrue(CarStatus.view("CarPlay handshake failed (code -2). Save the log.", true).problem)
    }

    @Test fun existingActiveAndStoppedStatesArePreserved() {
        assertEquals(CarStatus.Stage.ACTIVE, CarStatus.view("CarPlay active - streaming", true).stage)
        assertEquals(CarStatus.Stage.STOPPED, CarStatus.view("Stopped", false).stage)
    }
}
