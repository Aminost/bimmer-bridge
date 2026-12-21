# BimmerBridge

**Show your Android phone on a BMW that only has wireless Apple CarPlay.**
No extra hardware, no root, no change to the car.

BimmerBridge is a fork of [hatak30/cp-bridge](https://github.com/hatak30/cp-bridge) (GPL-3.0),
tuned for a **BMW 2 Series Gran Coupé F44 (218i, Live Cockpit Plus / iDrive 7)**.

```
 Android phone (BimmerBridge = "iPhone")  ──Bluetooth: setup──►  BMW iDrive
                                           ◄─Wi-Fi: CarPlay────►  (unchanged)
        screen video + audio  ─────────────►   touch, knob, mic ◄──
```

> ⚠️ Early software. Upstream reports success on a BMW i8 (iDrive 6). **This F44 connection is not yet confirmed working.**
> Set it up while parked. Don't operate the phone while driving.
>
> [Current investigation and experimental fixes](docs/CARPLAY-EVIDENCE.md):
> phone identity, network-scoped discovery and control-listener startup.
> An Apple Bluetooth vendor-ID gate has not been proven. ESP8266 boards cannot
> provide a Bluetooth bridge.

---

## ✨ Features

| | Mirror mode | Android Auto mode |
|---|---|---|
| Picture on car screen | Your phone screen (Maps, Waze, Spotify…) | Google Android Auto |
| Car touch / iDrive knob | ✅ (Accessibility service) | ✅ |
| Audio through the car | ✅ | ✅ |
| Voice button + car microphone | | ✅ |
| Extra requirement | none | Google-signed head-unit certificate (see below) |
| Phone calls | stay on the phone; pair the phone as normal Bluetooth hands-free for call audio | same |

## 📲 Install

1. Open **[Releases](https://github.com/Aminost/bimmer-bridge/releases)** and download the `BimmerBridge-<version>-experimental.apk` asset directly on your phone. For untagged builds, use **Actions → Build → Artifacts → `BimmerBridge-debug`** and extract the APK from the ZIP.
2. On the phone: allow installs from this source, install the APK.
3. Requirements: **Android 12+**, Bluetooth and Wi-Fi on, battery optimisation **off** for the app.

Build it yourself: see [docs/BUILD.md](docs/BUILD.md).

Experimental releases use a CI-generated debug signing key, not a stable production
key. An older or locally built APK may require uninstalling first; preserve your
settings because uninstalling deletes app data. Prereleases are installed manually,
not through the app's stable-release updater.

## 🚗 First connection (F44)

1. App: check/save **Phone's Bluetooth address** (your actual phone's address, not Wi-Fi or a sample), then pick **Mirror phone** → **Start**.
2. iDrive: *Mobile devices* → *Connect new device* → **Apple CarPlay** → select the phone.
3. Confirm the **same passkey** on car and phone.
4. Phone: tap **Connect** on the Wi-Fi dialog (≈25 s window).
5. App header shows **Bluetooth → Car Wi-Fi → CarPlay → Playing**. ✅
6. Mirror touch: enable the app in *Settings → Accessibility* once.

Something fails? → [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)

## 🤖 Android Auto mode

1. Android Auto app → *Settings* → tap **Version** 10× → developer mode.
2. Overflow menu → **Start head unit server** (again after each reboot / AA update).
3. Import a **head-unit certificate you are entitled to use** in the app's *Android Auto certificate* card.

This fork ships **no certificate and no shared token**. Android Auto only accepts head units with a
Google-issued certificate; without one, use Mirror mode.

## 🧠 How it works

Full protocol walkthrough (iAP2, Wi-Fi handoff, AirPlay pairing, streams) and a source map:
**[docs/BMW-DEEP-DIVE.md](docs/BMW-DEEP-DIVE.md)**.

## 🔧 Changes from upstream

- `applicationId` → `dev.amine.bimmerbridge` (installs next to the original).
- In-app updater reads releases from **Aminost/bimmer-bridge** only.
- Build workflow: manual **Run workflow** button, builds on every push.
- Shared Android Auto token removed from the docs.
- New docs: deep dive, build guide, troubleshooting.

Upstream README: [docs/UPSTREAM-README.md](docs/UPSTREAM-README.md).

## 📄 License

GPL-3.0-or-later, same as upstream — see [LICENSE](LICENSE). Original work © hatak30 and contributors.
CarPlay is a trademark of Apple Inc., Android Auto of Google LLC, BMW and iDrive of BMW AG.
This project is not affiliated with any of them.
