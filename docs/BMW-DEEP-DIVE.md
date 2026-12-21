# BimmerBridge – Deep Dive (BMW F44, wireless CarPlay → Android)

Fork of `hatak30/cp-bridge` (GPL-3.0). Goal: show your Android phone (or Android Auto) on a BMW
that only offers wireless CarPlay – **no hardware, no root, no change to the car**.

## 1. How it works – the big picture

```
            BLUETOOTH (setup only)                         WI-FI (the session)
 BMW ──RFCOMM iAP2 (UUID 00000000-deca-fade-deca-deafdecacafe)──► Phone (pretends to be an iPhone)
   1. car sends iAP2 detect + link SYN        ─►  app answers SYN+ACK      (Iap2LinkEngine.kt)
   2. identification + auth + Wi-Fi info      ─►  app gets SSID + password
   3. phone joins the car's hotspot           ─►  WifiNetworkSpecifier, no root (WifiJoin.kt)
   4. Bonjour: app advertises _carplay-ctrl._tcp ─► car finds the "iPhone"  (NsdCarplayAdvertiser.kt)
   5. AirPlay RTSP: /info → pair-setup (SRP-6a) → pair-verify (X25519/Ed25519) → SETUP → RECORD
                                                   (native engine: oss32/carplay/cp_session.c, cp_pair.c)
   6. encrypted streams (ChaCha20-Poly1305):
        phone → car : H.264 screen video, AAC/PCM audio   (ScreenEncoder.kt, cp_screen.c, cp_audio.c)
        car → phone : HID touch/knob reports, microphone   (CarTouch.kt, CarMic.kt)
```

Key point: in CarPlay the **car is the accessory**. The phone side needs **no Apple key** – the
car proves itself to the phone (MFi), not the other way round. That is why an Android phone can
play "iPhone".

## 2. Two content modes

| Mode | Source of the picture | Needs |
|---|---|---|
| **Mirror** | Your phone screen (MediaProjection) – Google Maps, Waze, Spotify… | Nothing extra. Touch via Accessibility service (MirrorTouchService.kt) |
| **Android Auto** | Google's Android Auto, via its developer *head unit server* on 127.0.0.1:5277. The app is the head unit (aa/AapHeadUnit.kt) | A **Google-signed head-unit certificate** (aa/AapTls.kt). Android Auto rejects self-signed ones |

⚠️ Android Auto certificate: the original repo publishes a shared "universal token" that carries such
a certificate. Its origin is not documented, so this fork **does not include it**. Only import a
certificate you are entitled to use. **Mirror mode works without it.**

## 3. What this fork changed

| Change | Why |
|---|---|
| `applicationId = dev.amine.bimmerbridge` | Installs next to the original app, no conflict |
| Updater → `Aminost/bimmer-bridge` | Updates come **only from your own builds**, never from a stranger |
| Build workflow: `workflow_dispatch` + every push | "Run workflow" button on GitHub → APK without a local Android SDK |
| README: shared token removed | See section 2 |

## 4. Security audit (quick, by reading the source)

- ✅ No prebuilt binaries: the CarPlay engine is compiled from C sources in `app/src/main/oss32`
  (third-party: libtommath, monocypher, FDK-AAC).
- ✅ Internet use found only in `Updater.kt` (GitHub releases API). Native sockets only connect to the car's peer address.
- ⚠️ Broad permissions: call log, contacts, answer calls (show calls on the car), install packages
  (self-update), mock location (car GPS → phone), WRITE_SECURE_SETTINGS (optional, granted via adb only).
  Deny what you don't need – the app degrades gracefully per its own code comments.
- ❗ Not a full audit: ~9.6k lines Kotlin + ~3.8k lines native C were spot-checked, not reviewed line by line.

## 5. Build it yourself

See [BUILD.md](BUILD.md) – GitHub Actions → **Build** → **Run workflow** → download the APK artifact.

## 6. First test in the F44 (step by step)

1. Phone: Android 12+, Bluetooth + Wi-Fi on. Disable battery optimisation for the app.
2. App: choose **Mirror phone** → **Start** (makes the phone discoverable).
3. Car (iDrive): Mobile devices → **new device** → **Apple CarPlay** → pick the phone → confirm the same passkey on both.
4. Phone: tap **Connect** on the Wi-Fi dialog (≈25 s window).
5. Header in the app: **Bluetooth → Car Wi-Fi → CarPlay → Playing**.
6. If it stops: open **Logs** in the app and save them – they show exactly which step failed.

## 7. Known risks for the F44 (iDrive 7 / EntryNav2)

- Only BMW i8 iDrive 6 (NBT Evo) is confirmed by upstream. iDrive 7 may use a different
  iAP2 identification or AirPlay version → expect debugging via the logs.
- Phone calls stay on the phone; pair the phone separately as Bluetooth hands-free for call audio.
- Do not fiddle with the phone while driving; upstream calls the software early.

## Sources
- Upstream: https://github.com/hatak30/cp-bridge (GPL-3.0)
- Protocol references: MHI2Q_WiFi_CarPlay, AllPlay, AARE wiki, Oligo "Pwn My Ride" (iAP2 over BT → Wi-Fi handoff)

## 8. F44 Entry Evo (Alpine, TT-002.134.001) – findings from car logs

| Test | Version | Result |
|---|---|---|
| Car → phone iAP2, identification + MFi auth | all | ✅ works |
| Identification = **BMW profile A** (14 sent msgs, EA `com.bmw.a4a…a4a15` + `com.bmw.carplay`, no 0x5702/0x5703) | all | ⚠️ the BMW-Apps profile, not wireless CarPlay |
| 0x5702 Wi-Fi request | ≤0.3.4 | acked, never answered, car hangs up ~15 s later |
| Phone as client to car UUID `…decacaff` (+ detect first) | 0.3.1 | car accepts, stays silent |
| EA session `com.bmw.carplay` | 0.3.4 | acked, silent |
| DeviceUUIDUpdate 0x4E0C, no 0x5702 | 0.3.5 | pending |
| Full real-iPhone greeting burst after 0xAA05 (4E0C/4E0A/4E0B/4E09/4E0D=1/4E0E MAC) then 0x5702 | 0.3.6 | pending |

Background (cardeck project, docs/PROTOCOL-NOTES.md §9j): BMW head units alternate between
**profile A** (BMW Apps) and **profile B** (wireless CarPlay: lists 0x5703/0xAA06, EA `com.bmw.carplay`,
extra "<car> Wifi" identity). Only B hands over Wi-Fi. A real iPhone sends its device notifications
immediately after 0xAA05; capability lists prove presence, not absence (unlisted 0x4E0D/0x4E0E are acked).

If the car never switches to profile B: capture a real iPhone pairing (Bluetooth logging profile + sysdiagnose)
to see what the iPhone does differently.
